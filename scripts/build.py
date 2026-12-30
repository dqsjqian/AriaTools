#!/usr/bin/env python3
"""One portable CMake entry point; dependency recipes remain in their existing tools.

Commands (default: build):
  build   configure and build; --test also runs the host regressions
  deps    configure only, preparing the shared dependency SDKs
  run     build, then start the Workbench app (qt, web, or an iOS device)
  probe   build, then run the Workbench self-check `--probe` (qt, web)
  open    generate the Workbench Xcode project and open it (ios)
  clean   delete the planned build tree (Android: also the Gradle outputs)
  env     report the toolchain a build would use; fails when it is missing

Workbench Android builds stage the static libraries for the Gradle project in
build/platforms/android; --apk then assembles the APK for --config. iOS device builds
(--ios-sdk iphoneos) sign with --ios-team / WB_IOS_DEV_TEAM; `run` installs and
launches them through devicectl. On Windows a Ninja + MSVC build discovers
Visual Studio and the Windows SDK itself when no developer shell is active.

Use --dry-run to inspect without fetching, configuring or writing build trees.
"""
from __future__ import annotations

import argparse
import importlib.util
import json
import os
from pathlib import Path
import platform
import re
import shlex
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
IOS_BUNDLE_ID = "com.dqsjqian.workbench"
# Workbench-only actions and the shells they apply to.
ACTIONS = {"run": {"qt", "web", "ios"}, "probe": {"qt", "web"}, "open": {"ios"}}


def project(root):
    if (root / "Workbench/CMakeLists.txt").is_file():
        return "tools"
    if (root / "core/agent").is_dir():
        return "agent"
    if (root / "demos").is_dir():
        return "tutorial"
    if (root / "modules/abi").is_dir():
        return "aria"
    raise ValueError("Unsupported repository layout")


def positive(value):
    number = int(value)
    if not 1 <= number <= 256:
        raise argparse.ArgumentTypeError("--jobs must be between 1 and 256")
    return number


def arguments(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("command", nargs="?", default="build",
                        choices=("build", "deps", "run", "probe", "open", "clean", "env"))
    parser.add_argument("--platform", choices=("native", "qt", "web", "ios", "android"), default="native")
    parser.add_argument("--toolchain", choices=("auto", "msvc", "mingw"), default="auto")
    parser.add_argument("--config", choices=("Release", "Debug", "RelWithDebInfo", "MinSizeRel"), default="Release")
    parser.add_argument("--jobs", type=positive, default=min(os.cpu_count() or 1, 4))
    parser.add_argument("--build-dir", type=Path)
    parser.add_argument("--generator")
    parser.add_argument("--generator-platform", help="Visual Studio target platform, e.g. x64 or ARM64")
    aria_source = parser.add_mutually_exclusive_group()
    aria_source.add_argument("--aria-root", type=Path, help="Explicit local Aria source (consumers only)")
    aria_source.add_argument("--aria-prefix", type=Path, help="Installed Aria SDK prefix at the locked version (Tutorial only)")
    parser.add_argument("--qt-prefix", type=Path, default=os.environ.get("QT_DIR"))
    parser.add_argument("--ndk", type=Path, default=os.environ.get("ANDROID_NDK_ROOT"))
    parser.add_argument("--arch", help="Android ABI or Apple architecture")
    parser.add_argument("--ios-sdk", choices=("iphonesimulator", "iphoneos"), default="iphonesimulator")
    parser.add_argument("--ios-team", default=os.environ.get("WB_IOS_DEV_TEAM"),
                        help="Apple signing team for Workbench device builds (env WB_IOS_DEV_TEAM)")
    parser.add_argument("--ios-device", default=os.environ.get("WB_IOS_DEVICE"),
                        help="devicectl identifier for run; default: the first connected device")
    parser.add_argument("--android-sdk", type=Path,
                        default=os.environ.get("ANDROID_SDK_ROOT") or os.environ.get("ANDROID_HOME"))
    parser.add_argument("--apk", action="store_true", help="Workbench Android: also assemble the APK")
    tests = parser.add_mutually_exclusive_group()
    tests.add_argument("--test", action="store_true", help="Run host CTest and standalone module builds")
    tests.add_argument("--quick-test", action="store_true", help="Run assembled host tests without standalone rebuilds")
    parser.add_argument("--configure-only", action="store_true")
    parser.add_argument("--offline", action="store_true")
    parser.add_argument("--dry-run", action="store_true")
    parser.add_argument("--target", action="append", default=[])
    parser.add_argument("--cmake-arg", action="append", default=[], help="Extra -DNAME[:TYPE]=VALUE; use dedicated options for build identity")
    return parser.parse_args(argv)


def definition(argument):
    match = re.fullmatch(r"-D([A-Za-z_][A-Za-z_0-9]*)(?::[A-Za-z_]+)?=(.*)", argument, re.DOTALL)
    if not match:
        raise ValueError("--cmake-arg accepts only -DNAME[:TYPE]=VALUE; use --build-dir/--generator for CMake structure")
    return match.groups()


def extra_definitions(arguments, flags):
    """Do not let trailing CMake arguments silently change the planned build."""
    identity = {"CMAKE_BUILD_TYPE", "CMAKE_TOOLCHAIN_FILE", "CMAKE_C_COMPILER", "CMAKE_CXX_COMPILER",
                "CMAKE_SYSTEM_NAME", "CMAKE_OSX_SYSROOT", "CMAKE_OSX_ARCHITECTURES", "ANDROID_ABI",
                "ARIA_DIR", "ARIA_ROOT", "ARIA_SDK_PREFIX", "ARIA_DEP_ARIA_VERSION",
                "CMAKE_PREFIX_PATH", "ARIA_DEPENDENCIES_OFFLINE", "FORGEDEPS_PYTHON_EXECUTABLE", "ARIA_TARGET_QT",
                "ARIA_TUTORIAL_QT6", "ARIA_TUTORIAL_HTTP", "WORKBENCH_BUILD_TESTS"}
    generated = dict(definition(flag) for flag in flags)
    for argument in arguments:
        key, value = definition(argument)
        if (key in identity or key.startswith("WORKBENCH_TARGET_")) and key in generated and generated[key] != value:
            raise ValueError(f"--cmake-arg conflicts with planned {key}; use its dedicated option or another --build-dir")
        if key in {"CMAKE_HOME_DIRECTORY", "CMAKE_CACHEFILE_DIR", "CMAKE_GENERATOR", "CMAKE_GENERATOR_PLATFORM", "CMAKE_GENERATOR_TOOLSET"}:
            raise ValueError(f"--cmake-arg cannot set {key}; use the dedicated build options")
    return arguments


def locked_aria_version(root):
    # dependencies.py is in scripts/ci/ alongside build.py's repo
    # Try: 1) root/scripts/ci/, 2) alongside build.py in scripts/ci/, 3) alongside build.py
    candidates = [
        root / "scripts/ci/dependencies.py",
        Path(__file__).resolve().parent / "ci/dependencies.py",
        Path(__file__).resolve().with_name("dependencies.py"),
    ]
    reader = next((p for p in candidates if p.is_file()), candidates[-1])
    spec = importlib.util.spec_from_file_location("build_dependencies", reader)
    dependencies = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(dependencies)
    try:
        return dependencies.read_resolved(root / "dependencies.json", only=["aria"])["dependencies"]["aria"]["version"]
    except ValueError as error:
        raise ValueError(f"--aria-prefix requires a verified resolved Aria version: {error}") from error


def executable_name(name, host=None):
    return name + (".exe" if (host or platform.system()) == "Windows" else "")


def version_key(name):
    return [int(part) for part in re.findall(r"\d+", name)]


def env_get(env, name):
    """Case-insensitive lookup: Windows variable names are not case-sensitive."""
    if name in env:
        return env[name]
    return next((value for key, value in env.items() if key.upper() == name.upper()), None)


def selected_toolchain(args, host):
    return ("msvc" if host == "Windows" else "native") if args.toolchain == "auto" else args.toolchain


def android_sdk(args, host):
    """The Android SDK used by the Workbench Gradle project, if installed."""
    if args.android_sdk:
        return Path(args.android_sdk).expanduser()
    default = {"Darwin": Path.home() / "Library/Android/sdk", "Linux": Path.home() / "Android/Sdk",
               "Windows": Path(os.environ.get("LOCALAPPDATA") or Path.home()) / "Android/Sdk"}.get(host)
    return default if default and default.is_dir() else None


def android_toolchain(root, field):
    """Toolchain version (ndk/cmake) of the reviewed Android profile, or None."""
    script = root / "scripts/ci/android_dependencies.py"
    if not script.is_file():
        return None
    spec = importlib.util.spec_from_file_location("build_android_dependencies", script)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    project = root / "Workbench/platform/android"
    document = module.read_json(project / "android-dependencies.json")
    requested = module.requests(document, None, {}, os.environ)
    return module.selected_toolchain(project, requested, document)[field]


def android_build_tools(root, sdk, host):
    """The profile's SDK CMake and the Ninja beside it, as the Gradle JNI build uses."""
    explicit = os.environ.get("ARIA_ANDROID_CMAKE")
    cmake = Path(explicit) if explicit else None
    if cmake is None and sdk:
        version = android_toolchain(root, "cmake")
        if version:
            cmake = sdk / "cmake" / version / "bin" / executable_name("cmake", host)
    ninja = os.environ.get("ARIA_ANDROID_NINJA")
    if cmake is None or not cmake.is_file():
        return "cmake", ninja
    if not ninja and (cmake.parent / executable_name("ninja", host)).is_file():
        ninja = str(cmake.parent / executable_name("ninja", host))
    return str(cmake), ninja


def gradle_command(project, host):
    explicit = os.environ.get("GRADLE")
    wrapper = project / ("gradlew.bat" if host == "Windows" else "gradlew")
    found = explicit or (str(wrapper) if wrapper.is_file() else shutil.which("gradle"))
    if not found:
        raise ValueError("Gradle not found: keep the project's gradlew, put gradle on PATH or set GRADLE")
    return found


def windows_qt(env, roots=None):
    """Newest Qt 6 MSVC kit in the standard installer folders (QT_DIR is --qt-prefix)."""
    if roots is None:
        drive = env_get(env, "SystemDrive") or "C:"
        roots = [Path(drive + "\\") / "Qt", Path(env_get(env, "USERPROFILE") or Path.home()) / "Qt"]
    for root in roots:
        if not Path(root).is_dir():
            continue
        versions = sorted((path for path in Path(root).glob("6.*") if path.is_dir()),
                          key=lambda path: version_key(path.name), reverse=True)
        for version in versions:
            for kit in ("msvc2022_64", "msvc2019_64"):
                if (version / kit / "lib/cmake/Qt6/Qt6Config.cmake").is_file():
                    return version / kit
    return None


def plan(args, root=ROOT, host=None):
    host = host or platform.system()
    kind = project(root)
    if args.quick_test:
        if kind != "tools" or args.command != "build" or args.configure_only:
            raise ValueError("--quick-test requires a Workbench host build")
        args = argparse.Namespace(**{**vars(args), "test": True})
    target = args.platform
    extra_definitions(args.cmake_arg, [])
    supported = {"aria": {"native", "qt", "web", "ios", "android"},
                 "tools": {"native", "qt", "web", "ios", "android"},
                 "agent": {"native", "qt"}, "tutorial": {"native", "qt", "web"}}
    if target not in supported[kind]:
        raise ValueError(f"{kind}: {target} is not implemented in this repository")
    shell = "qt" if target == "native" else target
    if args.command in ACTIONS:
        if kind != "tools":
            raise ValueError(f"{args.command} is a Workbench action; use build for {kind}")
        if shell not in ACTIONS[args.command]:
            raise ValueError(f"{args.command} supports --platform {', '.join(sorted(ACTIONS[args.command]))}")
    if args.apk and (kind != "tools" or target != "android"):
        raise ValueError("--apk applies only to the Workbench Android build")
    if args.apk and (args.arch or "arm64-v8a") != "arm64-v8a":
        raise ValueError("--apk packages arm64-v8a, the Gradle project's only ABI")
    if args.command == "run" and target == "ios":
        if args.ios_sdk != "iphoneos":
            raise ValueError("run installs on a device: use --ios-sdk iphoneos (simulator: open)")
        if not args.ios_team:
            raise ValueError("Device builds need a signing team: --ios-team or WB_IOS_DEV_TEAM")
    if target == "ios" and host != "Darwin":
        raise ValueError("iOS requires macOS and Xcode")
    if args.test and target in {"ios", "android"}:
        raise ValueError("Mobile execution requires the existing simulator/device runner; do not run host CTest")
    if args.aria_root and kind == "aria":
        raise ValueError("--aria-root applies only to consuming projects")
    if args.aria_prefix and kind != "tutorial":
        raise ValueError("--aria-prefix applies only to AriaTutorial")
    if args.arch and target != "android" and host != "Darwin":
        raise ValueError("--arch is supported only for Apple architectures or Android ABIs")
    if target == "android" and args.arch and args.arch not in {"armeabi-v7a", "arm64-v8a", "x86", "x86_64"}:
        raise ValueError("Unsupported Android ABI; choose armeabi-v7a, arm64-v8a, x86 or x86_64")
    toolchain = selected_toolchain(args, host)
    if host != "Windows" and toolchain != "native":
        raise ValueError("--toolchain msvc/mingw is only valid on Windows")
    generator = args.generator or os.environ.get("CMAKE_GENERATOR")
    generator_platform = args.generator_platform or os.environ.get("CMAKE_GENERATOR_PLATFORM")
    if generator_platform and (host != "Windows" or toolchain != "msvc" or
                               (generator and not generator.startswith("Visual Studio"))):
        raise ValueError("--generator-platform requires a Windows MSVC Visual Studio generator")
    arch = args.arch or ("arm64-v8a" if target == "android" else "arm64" if target == "ios" else platform.machine())
    suffix = f"{target}-{toolchain}-{args.config.lower()}-{arch}"
    if target == "ios":
        suffix += "-" + args.ios_sdk
    if args.aria_prefix:
        suffix += "-sdk"
    if generator_platform:
        suffix += "-" + generator_platform
    # The Gradle project, its JNI CMake and the Android lock tooling read the
    # Workbench native core from this fixed location.
    gradle_native = root / "build/platforms/android"
    tools_android = kind == "tools" and target == "android"
    build = (args.build_dir or (gradle_native if tools_android else root / "build/unified" / suffix)).resolve()
    if args.apk and build != gradle_native.resolve():
        raise ValueError(f"--apk packages the Gradle project's native input {gradle_native}; omit --build-dir")
    source = root / "Workbench" if kind == "tools" else root
    if args.command == "clean":
        paths = [build]
        if tools_android:
            paths += [source / "platform/android/app/build", source / "platform/android/app/.cxx"]
        return [["@clean", *map(str, paths)]]
    if args.command == "env":
        return []
    commands = []
    cmake = "cmake"
    aria = args.aria_root.resolve() if args.aria_root else ""
    if args.command == "deps" and kind == "aria":
        return [[sys.executable, str(root / "scripts/dependencies.py"), "resolve",
                 "--file", str(root / "dependencies.json")] + (["--offline"] if args.offline else [])]
    flags = [f"-DCMAKE_BUILD_TYPE={args.config}", f"-DARIA_DEPENDENCIES_OFFLINE={'ON' if args.offline else 'OFF'}",
             f"-DFORGEDEPS_PYTHON_EXECUTABLE={sys.executable}"]
    if kind == "aria":
        flags += [f"-DARIA_BUILD_TESTS={'ON' if args.test else 'OFF'}",
                  "-DARIA_BUILD_BENCHMARK=OFF", "-DARIA_BUILD_DOCS=OFF",
                  f"-DARIA_BUILD_QT6={'ON' if target == 'qt' else 'OFF'}",
                  f"-DARIA_BUILD_HTTP={'ON' if target == 'web' else 'OFF'}",
                  f"-DARIA_BUILD_UIKIT={'ON' if target == 'ios' else 'OFF'}",
                  f"-DARIA_BUILD_JNI={'ON' if target == 'android' else 'OFF'}"]
    elif kind == "tools":
        selected = "qt" if target == "native" else target
        flags += [f"-DWORKBENCH_TARGET_{name.upper()}={'ON' if name == selected else 'OFF'}"
                  for name in ("qt", "web", "ios", "android")]
        flags += [f"-DARIA_DIR={aria}"]
        if args.test:
            flags += ["-DWORKBENCH_BUILD_TESTS=ON"]
    elif kind == "agent":
        flags += [f"-DARIA_DIR={aria}", "-DARIA_TARGET_QT=ON"]
    else:
        if args.aria_prefix:
            version = locked_aria_version(root)
            flags += ["-DARIA_ROOT=", f"-DARIA_SDK_PREFIX={args.aria_prefix.resolve()}",
                      f"-DARIA_DEP_ARIA_VERSION={version}"]
        else:
            flags += [f"-DARIA_ROOT={aria}", "-DARIA_SDK_PREFIX="]
        flags += [f"-DBUILD_TESTING={'ON' if args.test else 'OFF'}",
                  f"-DARIA_TUTORIAL_QT6={'ON' if target == 'qt' else 'OFF'}",
                  f"-DARIA_TUTORIAL_HTTP={'ON' if target == 'web' else 'OFF'}"]
    qt_prefix = args.qt_prefix
    needs_qt = target == "qt" or (target == "native" and kind in {"tools", "agent"})
    if not qt_prefix and needs_qt and host == "Darwin" and not args.dry_run and shutil.which("brew"):
        found = subprocess.run(["brew", "--prefix", "qt"], capture_output=True, text=True,
                               encoding="utf-8", check=False)
        if found.returncode == 0:
            qt_prefix = Path(found.stdout.strip())
    if not qt_prefix and needs_qt and host == "Windows" and toolchain == "msvc" and not args.dry_run:
        qt_prefix = windows_qt(os.environ)
    prefixes = ([str(args.aria_prefix.resolve())] if args.aria_prefix else [])
    if qt_prefix:
        prefixes.append(str(qt_prefix.resolve()))
    if prefixes:
        flags.append(f"-DCMAKE_PREFIX_PATH={';'.join(prefixes)}")
    device_team = args.ios_team if kind == "tools" and target == "ios" and args.ios_sdk == "iphoneos" else None
    if target == "ios":
        generator = generator or "Xcode"
        flags += ["-DCMAKE_SYSTEM_NAME=iOS", f"-DCMAKE_OSX_SYSROOT={args.ios_sdk}",
                  f"-DCMAKE_OSX_ARCHITECTURES={args.arch or 'arm64'}", "-DARIA_BUILD_SHARED=OFF"]
        if device_team:
            flags.append(f"-DWB_IOS_DEV_TEAM={device_team}")
    if target == "android":
        ndk = args.ndk
        sdk = android_sdk(args, host) if tools_android else None
        if not ndk and sdk:
            # Same NDK as the Gradle JNI bridge: the reviewed Android profile.
            version = android_toolchain(root, "ndk")
            ndk = sdk / "ndk" / version if version else None
        if not ndk:
            raise ValueError("Android requires --ndk or ANDROID_NDK_ROOT")
        flags += [f"-DCMAKE_TOOLCHAIN_FILE={ndk}/build/cmake/android.toolchain.cmake",
                  f"-DANDROID_ABI={arch}", "-DANDROID_PLATFORM=android-24", "-DARIA_BUILD_SHARED=OFF"]
        generator = generator or "Ninja"
        if tools_android:
            cmake, ninja = android_build_tools(root, sdk, host)
            if ninja:
                flags.append(f"-DCMAKE_MAKE_PROGRAM={ninja}")
    if toolchain == "mingw":
        generator = generator or "Ninja"
        if generator.startswith("Visual Studio"):
            raise ValueError("--toolchain mingw requires a MinGW-compatible generator, such as Ninja")
        flags += ["-DCMAKE_C_COMPILER=gcc", "-DCMAKE_CXX_COMPILER=g++"]
    elif toolchain == "msvc" and generator and not generator.startswith("Visual Studio"):
        flags += ["-DCMAKE_C_COMPILER=cl", "-DCMAKE_CXX_COMPILER=cl"]
    if host == "Darwin" and target not in {"ios", "android"}:
        flags.append(f"-DCMAKE_OSX_ARCHITECTURES={arch}")
    # On Windows CMake's default Visual Studio generator discovers MSVC;
    # a caller choosing Ninja must use a configured developer environment.
    configure = [cmake, "-S", str(source), "-B", str(build)]
    if generator:
        configure += ["-G", generator]
    if generator_platform:
        configure += ["-A", generator_platform]
    commands.append(configure + flags + extra_definitions(args.cmake_arg, flags))
    if args.command == "open":
        return commands + [["open", str(build / "workbench.xcodeproj")]]
    if args.configure_only or args.command == "deps":
        return commands
    build_command = [cmake, "--build", str(build), "--config", args.config,
                     "--parallel", str(args.jobs)] + (["--target", *args.target] if args.target else [])
    if device_team:
        # Automatic signing may need to create a development profile.
        build_command += ["--", "-allowProvisioningUpdates", f"DEVELOPMENT_TEAM={device_team}"]
    commands.append(build_command)
    if args.test and kind == "tools":
        # Exercise the assembled application, including localization and the
        # Qt probe, then keep the six independent module-build contracts.
        commands.append(["ctest", "--test-dir", str(build), "-C", args.config,
                         "--output-on-failure", "--no-tests=error", "--timeout", "120"])
        standalone = ("calendar", "cart", "dashboard", "frameworklab", "notes", "tools")
        for module in (() if args.quick_test else standalone):
            module_build = build / "module-tests" / module
            configure_module = ["cmake", "-S", str(source / "modules" / module / "tests"),
                                "-B", str(module_build)]
            if generator:
                configure_module += ["-G", generator]
            if generator_platform:
                configure_module += ["-A", generator_platform]
            compiler_flags = [flag for flag in flags if definition(flag)[0] in {
                "CMAKE_C_COMPILER", "CMAKE_CXX_COMPILER", "CMAKE_OSX_ARCHITECTURES", "CMAKE_PREFIX_PATH"}]
            sdk_features = {"QT": selected == "qt", "HTTP": selected == "web", "TLS": False,
                            "JNI": selected == "android", "UIKIT": selected == "ios", "SHARED": False}
            module_flags = compiler_flags + [f"-DARIA_SDK_{key}={'ON' if value else 'OFF'}"
                                             for key, value in sdk_features.items()] + [
                f"-DCMAKE_BUILD_TYPE={args.config}", f"-DARIA_DIR={aria}",
                f"-DFORGEDEPS_PYTHON_EXECUTABLE={sys.executable}",
                f"-DARIA_DEPENDENCIES_OFFLINE={'ON' if args.offline else 'OFF'}",
                "-DWORKBENCH_TARGET_QT=OFF", "-DWORKBENCH_TARGET_IOS=OFF"]
            commands.append(configure_module + module_flags + extra_definitions(args.cmake_arg, module_flags))
            commands.append(["cmake", "--build", str(module_build), "--config", args.config,
                             "--parallel", str(args.jobs)])
            commands.append(["ctest", "--test-dir", str(module_build), "-C", args.config,
                             "--output-on-failure", "--no-tests=error"])
    elif args.test:
        commands.append(["ctest", "--test-dir", str(build), "-C", args.config,
                         "--output-on-failure", "--no-tests=error"])
    if tools_android:
        commands.append(["@stage-android", str(build)])
        if args.apk:
            project_dir = source / "platform/android"
            commands.append([sys.executable, str(root / "scripts/ci/android_dependencies.py"),
                             "check" if args.offline else "resolve"])
            commands.append([gradle_command(project_dir, host), "-p", str(project_dir),
                             *(["--offline"] if args.offline else []),
                             "assembleDebug" if args.config == "Debug" else "assembleRelease",
                             f"-PwbNativeRoot={root}"])
    if args.command == "run":
        commands.append(["@ios-install", str(build), args.config, args.ios_device or ""] if target == "ios"
                        else ["@launch", shell, str(build), args.config])
    elif args.command == "probe":
        commands.append(["@launch", shell, str(build), args.config, "--probe"])
    return commands


def cache_values(directory):
    cache = Path(directory) / "CMakeCache.txt"
    values = {}
    if not cache.is_file():
        return values
    for line in cache.read_text(encoding="utf-8").splitlines():
        if line and not line.startswith(("#", "//")) and "=" in line:
            key, value = line.split("=", 1)
            values[key.split(":", 1)[0]] = value
    return values


def is_cmake(program):
    return Path(str(program)).name.lower() in {"cmake", "cmake.exe"}


def validate_cache(command, env=None):
    """Reject conflicting explicit cache reuse, never delete or relabel it."""
    if not is_cmake(command[0]) or "-S" not in command or "-B" not in command:
        return
    directory = Path(command[command.index("-B") + 1])
    if not (directory / "CMakeCache.txt").is_file():
        return
    values = cache_values(directory)
    env = os.environ if env is None else env
    expected = {"CMAKE_HOME_DIRECTORY": str(Path(command[command.index("-S") + 1]).resolve()),
                "CMAKE_TOOLCHAIN_FILE": env.get("CMAKE_TOOLCHAIN_FILE", "")}
    if "-G" in command:
        expected["CMAKE_GENERATOR"] = command[command.index("-G") + 1]
    elif env.get("CMAKE_GENERATOR"):
        expected["CMAKE_GENERATOR"] = env["CMAKE_GENERATOR"]
    if "-A" in command:
        expected["CMAKE_GENERATOR_PLATFORM"] = command[command.index("-A") + 1]
    elif env.get("CMAKE_GENERATOR_PLATFORM"):
        expected["CMAKE_GENERATOR_PLATFORM"] = env["CMAKE_GENERATOR_PLATFORM"]
    for variable, key in (("CC", "CMAKE_C_COMPILER"), ("CXX", "CMAKE_CXX_COMPILER")):
        if env.get(variable):
            expected[key] = env[variable]
    for argument in command:
        if argument.startswith("-D") and "=" in argument:
            key, value = definition(argument)
            if key in {"CMAKE_BUILD_TYPE", "CMAKE_TOOLCHAIN_FILE", "ANDROID_ABI", "CMAKE_OSX_SYSROOT",
                       "CMAKE_OSX_ARCHITECTURES", "CMAKE_SYSTEM_NAME", "CMAKE_C_COMPILER", "CMAKE_CXX_COMPILER",
                       "ARIA_DIR", "ARIA_ROOT", "ARIA_SDK_PREFIX", "ARIA_DEP_ARIA_VERSION", "CMAKE_PREFIX_PATH"}:
                expected[key] = value
    for key, value in expected.items():
        actual = values.get(key)
        if actual is not None and actual != value:
            # Multi-config generators intentionally leave CMAKE_BUILD_TYPE empty.
            if key == "CMAKE_BUILD_TYPE" and not actual and values.get("CMAKE_CONFIGURATION_TYPES"):
                continue
            if actual and value and key in {"CMAKE_HOME_DIRECTORY", "CMAKE_TOOLCHAIN_FILE", "ARIA_DIR", "ARIA_ROOT", "ARIA_SDK_PREFIX"}:
                if Path(actual).resolve() == Path(value).resolve():
                    continue
            if actual and value and key == "CMAKE_PREFIX_PATH":
                # Prefix search order is significant; spelling via a symlink is not.
                # Preserve empty elements rather than silently dropping arguments.
                canonical = lambda paths: [str(Path(item).resolve()) if item else ""
                                           for item in paths.split(";")]
                if canonical(actual) == canonical(value):
                    continue
            if actual and value and key in {"CMAKE_C_COMPILER", "CMAKE_CXX_COMPILER"}:
                resolved = shutil.which(value, path=env.get("PATH")) or value
                if Path(actual).resolve() == Path(resolved).resolve():
                    continue
            raise ValueError(f"{key} conflicts with cache {directory}: {actual!r} != {value!r}; choose another --build-dir")


def command_environment(command, env):
    result = dict(env)
    if command[0] == "ctest":
        directory = Path(command[command.index("--test-dir") + 1])
        config = command[command.index("-C") + 1]
        # Standalone module tests and MSVC multi-config executables need the
        # matching runtime directory, not DLLs from another build's PATH.
        result["PATH"] = os.pathsep.join([str(directory / "bin" / config),
                                         str(directory / "bin"), env.get("PATH", "")])
    return result


# ── Workbench steps ('@' commands in the plan, run by this script) ──────────

def stage_android(build):
    """Collect libwb_*.a for the Gradle JNI project; check its JSON headers."""
    destination = build / "lib"
    destination.mkdir(parents=True, exist_ok=True)
    archives = sorted(path for path in build.rglob("libwb_*.a")
                      if "CMakeFiles" not in path.parts and destination not in path.parents)
    if not archives:
        raise ValueError(f"No libwb_*.a archives were built under {build}")
    for archive in archives:
        shutil.copy2(archive, destination / archive.name)
    # CMake stages the headers of the selected nlohmann_json target; cached
    # archives of other versions must never reach the separate JNI build.
    if not (build / "include/nlohmann/json.hpp").is_file():
        raise ValueError("The selected JSON headers were not staged for the JNI bridge")
    print(f"Staged {len(archives)} static libraries in {destination}", flush=True)


def executable(shell, build, config, host=None, bundle=False):
    """Locate a built Workbench shell across single- and multi-config layouts."""
    host = host or platform.system()
    name = {"qt": "workbench", "web": "workbench_web"}[shell]
    if shell == "qt" and host == "Darwin":
        apps = [build / "platform/qt" / f"{name}.app", build / "platform/qt" / config / f"{name}.app"]
        candidates = apps if bundle else [app / "Contents/MacOS" / name for app in apps]
    else:
        file = executable_name(name, host)
        folder = build / "platform" / shell
        candidates = [build / "bin" / config / file, build / "bin" / file, folder / config / file, folder / file]
    found = next((path for path in candidates if path.exists()), None)
    if found is None:
        raise ValueError(f"The built {name} was not found under {build}")
    return found


def runtime_paths(build):
    """Qt and compiler runtime folders recorded by the build (Windows launch)."""
    values = cache_values(build)
    paths = []
    if values.get("Qt6_DIR"):
        paths.append(Path(values["Qt6_DIR"]).parents[2] / "bin")
    if values.get("CMAKE_CXX_COMPILER") and Path(values["CMAKE_CXX_COMPILER"]).is_absolute():
        paths.append(Path(values["CMAKE_CXX_COMPILER"]).parent)
    return [str(path) for path in paths if path.is_dir()]


def launch(shell, build, config, arguments, env, host=None, run=subprocess.run):
    host = host or platform.system()
    env = dict(env)
    probe = "--probe" in arguments
    if shell == "qt" and probe:
        env.setdefault("QT_QPA_PLATFORM", "offscreen")
    if host == "Windows":
        env["PATH"] = os.pathsep.join(runtime_paths(build) + [env.get("PATH", "")])
    if shell == "qt" and host == "Darwin" and not probe:
        command = ["open", str(executable(shell, build, config, host, bundle=True))]
    else:
        command = [str(executable(shell, build, config, host)), *arguments]
    print("+ " + shlex.join(command), flush=True)
    return run(command, cwd=ROOT, env=env, check=True)


def connected_device(listing):
    """First connected physical device in `xcrun devicectl list devices` output."""
    pattern = re.compile(r"\b([0-9A-Fa-f]{8}-(?:[0-9A-Fa-f]{4}-){3}[0-9A-Fa-f]{12}|[0-9A-Fa-f]{8}-[0-9A-Fa-f]{16})\b")
    for line in listing.splitlines():
        if "connected" in line and "physical" in line:
            match = pattern.search(line)
            if match:
                return match.group(1)
    return None


def ios_install(build, config, device, env, run=subprocess.run):
    apps = sorted(build.glob(f"**/{config}-iphoneos/workbench.app"))
    if not apps:
        raise ValueError(f"The signed device workbench.app was not found under {build}")
    app = apps[0]
    if not device:
        listing = run(["xcrun", "devicectl", "list", "devices"], capture_output=True, text=True,
                      env=env, check=False)
        device = connected_device(listing.stdout or "")
    if not device:
        print(f"No connected device; the app is at {app}. Connect one and run:\n"
              f"  xcrun devicectl device install app --device <ID> {shlex.quote(str(app))}", flush=True)
        return None
    run(["xcrun", "devicectl", "device", "install", "app", "--device", device, str(app)], env=env, check=True)
    launched = run(["xcrun", "devicectl", "device", "process", "launch", "--device", device, IOS_BUNDLE_ID],
                   env=env, check=False)
    if launched.returncode:
        print("Launch failed: on a first install, trust the developer under Settings > General > "
              "VPN & Device Management, then run again.", flush=True)
    return launched


def clean(paths, root=ROOT):
    """Delete planned build trees only: never the repository or arbitrary folders."""
    root = root.resolve()
    for value in paths:
        path = Path(value).resolve()
        if not path.exists():
            continue
        gradle_output = path.parent.name == "app" and path.name in {"build", ".cxx"} and root in path.parents
        allowed = (path != root and (root / "build").resolve() in path.parents) or gradle_output \
            or (path / "CMakeCache.txt").is_file()
        if not allowed or path in {root, (root / "build").resolve(), Path.home().resolve()}:
            raise ValueError(f"Refusing to delete {path}: it is not a build tree")
        shutil.rmtree(path)
        print(f"Removed {path}", flush=True)


def run_step(command, env):
    """Session runner: '@' entries are this script's own steps, others are processes."""
    print("+ " + shlex.join(command), flush=True)
    name, rest = command[0], command[1:]
    if name == "@stage-android":
        return stage_android(Path(rest[0]))
    if name == "@launch":
        return launch(rest[0], Path(rest[1]), rest[2], rest[3:], env)
    if name == "@ios-install":
        return ios_install(Path(rest[0]), rest[1], rest[2], env)
    if name == "@clean":
        return clean(rest)
    if name.startswith("@"):
        raise ValueError(f"Unknown build step {name}")
    return subprocess.run(command, cwd=ROOT, env=env, check=True)


# ── Toolchain environments ──────────────────────────────────────────────────

MSYS_COMPILER_VARIABLES = ("INCLUDE", "LIB", "CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH")


def single_path(env):
    """One PATH key. MSBuild rejects a process block holding both Path and PATH."""
    variants = [key for key in env if key.upper() == "PATH"]
    if len(variants) <= 1:
        return dict(env)
    value = env.get("PATH", env[variants[0]])
    result = {key: item for key, item in env.items() if key.upper() != "PATH"}
    result["PATH"] = value
    return result


def without_msys_compiler_paths(env):
    """MSYS2/MinGW INCLUDE/LIB values break MSVC discovery and compilation."""
    return {key: value for key, value in env.items()
            if not (key.upper() in MSYS_COMPILER_VARIABLES and re.search(r"msys64|mingw", value, re.I))}


def program_roots(env):
    return list(dict.fromkeys(value for value in (env_get(env, "ProgramFiles(x86)"), env_get(env, "ProgramFiles"))
                              if value))


def newest_directory(path, pattern=None):
    try:
        entries = [entry for entry in Path(path).iterdir()
                   if entry.is_dir() and (pattern is None or re.match(pattern, entry.name))]
    except OSError:
        return None
    return max(entries, key=lambda entry: version_key(entry.name), default=None)


def visual_studio(env, run=subprocess.run):
    """(installation, major version) of the newest VS with the x64 C++ toolset."""
    explicit = env_get(env, "VSINSTALLDIR")
    if explicit and Path(explicit).is_dir():
        return Path(explicit), None
    vswhere = shutil.which("vswhere.exe", path=env_get(env, "PATH")) or next(
        (str(candidate) for candidate in (Path(root) / "Microsoft Visual Studio/Installer/vswhere.exe"
                                          for root in program_roots(env)) if candidate.is_file()), None)
    if vswhere:
        query = [vswhere, "-latest", "-products", "*", "-requires",
                 "Microsoft.VisualStudio.Component.VC.Tools.x86.x64"]
        found = run(query + ["-property", "installationPath"], capture_output=True, text=True, check=False)
        location = (found.stdout or "").strip()
        if location:
            version = run(query + ["-property", "installationVersion"], capture_output=True, text=True, check=False)
            major = re.match(r"(\d+)", (version.stdout or "").strip())
            return Path(location), int(major.group(1)) if major else None
    for root in program_roots(env):
        for year, major in (("2026", 18), ("2022", 17)):
            for edition in ("Professional", "Enterprise", "Community", "BuildTools"):
                candidate = Path(root) / "Microsoft Visual Studio" / year / edition
                if (candidate / "VC/Auxiliary/Build/vcvars64.bat").is_file():
                    return candidate, major
    return None, None


def windows_kits_root(env):
    try:
        import winreg
        with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, r"SOFTWARE\Microsoft\Windows Kits\Installed Roots") as key:
            value, _ = winreg.QueryValueEx(key, "KitsRoot10")
            if value:
                return Path(value.rstrip("\\"))
    except (ImportError, OSError):
        pass
    return next((Path(root) / "Windows Kits/10" for root in program_roots(env)
                 if (Path(root) / "Windows Kits/10").is_dir()), None)


def msvc_environment(env, run=subprocess.run, kits=None):
    """Put the newest x64 MSVC toolset and Windows SDK on PATH/INCLUDE/LIB.

    Ninja cannot locate cl.exe the way the Visual Studio generator does. Returns
    (environment, details) or (None, reason); an active developer shell wins.
    """
    vs, major = visual_studio(env, run)
    if not vs:
        return None, "Visual Studio with the x64 C++ toolset was not found"
    msvc = newest_directory(vs / "VC/Tools/MSVC")
    if not msvc:
        return None, f"No MSVC toolset under {vs}"
    kits = kits or windows_kits_root(env)
    sdk = newest_directory(kits / "Include", r"^\d") if kits else None
    if not sdk:
        return None, "The Windows SDK was not found"
    tools = msvc / "bin/Hostx64/x64"
    version = sdk.name
    result = single_path(env)
    paths = [tools, kits / "bin" / version / "x64", vs / "Common7/IDE", vs / "MSBuild/Current/Bin"]
    bundled_ninja = vs / "Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja"
    if not shutil.which("ninja", path=result.get("PATH")) and bundled_ninja.is_dir():
        paths.append(bundled_ninja)
    result["PATH"] = os.pathsep.join([*map(str, paths), result.get("PATH", "")])
    result["INCLUDE"] = os.pathsep.join(str(path) for path in (
        msvc / "include", kits / "Include" / version / "ucrt", kits / "Include" / version / "um",
        kits / "Include" / version / "shared"))
    result["LIB"] = os.pathsep.join(str(path) for path in (
        msvc / "lib/x64", kits / "Lib" / version / "ucrt/x64", kits / "Lib" / version / "um/x64"))
    return result, {"visual_studio": str(vs), "major": major, "msvc": msvc.name,
                    "windows_sdk": version, "compiler": str(tools / "cl.exe")}


def xcode_environment(env, run=subprocess.run,
                      candidates=("/Applications/Xcode.app", "/Applications/Xcode-beta.app")):
    """Use an installed Xcode for this build when xcode-select points at CLT only."""
    def works(environment):
        try:
            return run(["xcodebuild", "-version"], env=environment, capture_output=True,
                       text=True, check=False).returncode == 0
        except OSError:
            return False
    if works(env):
        return env
    for application in candidates:
        developer = Path(application) / "Contents/Developer"
        trial = dict(env, DEVELOPER_DIR=str(developer))
        if developer.is_dir() and works(trial):
            print(f"Using Xcode at {developer} for this build", flush=True)
            return trial
    raise ValueError("Full Xcode is required (only Command Line Tools found): install Xcode or run "
                     "sudo xcode-select -s /Applications/Xcode.app/Contents/Developer")


def uses_generator(commands, name):
    return any(is_cmake(row[0]) and "-G" in row and row[row.index("-G") + 1] == name for row in commands)


def prepare_environment(args, commands, env, host=None, run=subprocess.run):
    """Toolchain environment the planned commands need on this host."""
    host = host or platform.system()
    if host == "Windows":
        env = single_path(env)
        if selected_toolchain(args, host) == "msvc":
            env = without_msys_compiler_paths(env)
            if uses_generator(commands, "Ninja") and not shutil.which("cl", path=env.get("PATH")):
                prepared, details = msvc_environment(env, run)
                if prepared is None:
                    raise ValueError(f"Ninja + MSVC needs a developer shell or Visual Studio: {details}. "
                                     "Alternatively use --generator \"Visual Studio 18 2026\".")
                print(f"MSVC {details['msvc']} / Windows SDK {details['windows_sdk']} from {details['visual_studio']}",
                      flush=True)
                env = prepared
    if args.platform == "ios" and host == "Darwin":
        env = xcode_environment(env, run)
    if args.platform == "android":
        # Gradle's JNI build imports ForgeDeps from this interpreter.
        env["PYTHON"] = sys.executable
        sdk = android_sdk(args, host)
        if sdk:
            env["ANDROID_SDK_ROOT"] = str(sdk)
    return env


def report_environment(args, host=None, run=subprocess.run):
    """Print what a build would use; non-zero when a required toolchain is missing."""
    host = host or platform.system()
    options = argparse.Namespace(**{**vars(args), "command": "build", "configure_only": True, "test": False})
    configure = plan(options, host=host)[0]
    definitions = dict(definition(item) for item in configure if item.startswith("-D"))
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import forgedeps_bootstrap
    report = {"project": project(ROOT), "platform": args.platform, "host": host,
              "toolchain": selected_toolchain(args, host), "python": sys.executable,
              "forgedeps_home": str(forgedeps_bootstrap.workspace_home()[0]),
              "build_dir": configure[configure.index("-B") + 1], "cmake": configure[0],
              "generator": configure[configure.index("-G") + 1] if "-G" in configure else "default",
              "prefix_path": definitions.get("CMAKE_PREFIX_PATH", "")}
    ok = True
    if host == "Windows" and report["toolchain"] == "msvc":
        compiler = shutil.which("cl")
        if compiler:
            report["msvc"] = {"compiler": compiler, "source": "developer shell"}
        else:
            prepared, details = msvc_environment(single_path(dict(os.environ)), run)
            report["msvc"] = details
            ok = prepared is not None or report["generator"] != "Ninja"
    if args.platform == "ios" and host == "Darwin":
        try:
            environment = xcode_environment(dict(os.environ), run)
            report["developer_dir"] = environment.get("DEVELOPER_DIR", "xcode-select default")
        except ValueError as error:
            report["xcode"] = str(error)
            ok = False
    if args.platform == "android":
        toolchain_file = Path(definitions["CMAKE_TOOLCHAIN_FILE"])
        report["android"] = {"sdk": str(android_sdk(args, host) or ""), "ndk": str(toolchain_file.parents[2]),
                             "make_program": definitions.get("CMAKE_MAKE_PROGRAM", "")}
        ok = ok and toolchain_file.is_file()
    print(json.dumps(report, ensure_ascii=False, indent=2))
    return 0 if ok else 1


def main(argv=None):
    args = arguments(argv)
    try:
        commands = plan(args)
        if args.dry_run:
            print(json.dumps(commands, ensure_ascii=False, indent=2))
            return 0
        if args.command == "clean":
            for command in commands:
                run_step(command, dict(os.environ))
            return 0
        if args.command == "env":
            return report_environment(args)
        # A fresh clone needs only Python: prepare (once, shared) the pinned
        # ForgeDeps tooling plus CMake/Ninja when missing, then continue here.
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import forgedeps_bootstrap
        forgedeps_bootstrap.ensure(ROOT / "requirements-build.txt")
        env = dict(os.environ, PYTHONUTF8="1", PYTHONIOENCODING="utf-8")
        if os.name == "nt":
            env["VSLANG"] = "1033"
            if args.toolchain == "mingw":
                prefix = Path(env.get("MSYS2_ROOT", "C:/msys64")) / "ucrt64/bin"
                if not (prefix / "g++.exe").is_file():
                    raise ValueError("MinGW requires MSYS2_ROOT with ucrt64/bin/g++.exe")
                env["PATH"] = str(prefix) + os.pathsep + env.get("PATH", "")
        env = prepare_environment(args, commands, env)
        # Validate every existing cache before fetching dependencies or writing.
        for command in commands:
            validate_cache(command, env)
        from forgedeps.build_kit.session import run_session
        run_session(commands, cwd=ROOT, env=env, command_environment=command_environment,
                    run_command=run_step)
        return 0
    except (ValueError, OSError, subprocess.CalledProcessError) as error:
        print(f"build: {error}", file=sys.stderr)
        return error.returncode if isinstance(error, subprocess.CalledProcessError) else 2


if __name__ == "__main__":
    for stream in (sys.stdout, sys.stderr):
        if hasattr(stream, "reconfigure"):
            stream.reconfigure(encoding="utf-8")
    raise SystemExit(main())