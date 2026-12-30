"""Offline contracts for the portable build entry; no toolchains or network needed."""
import importlib.util
import json
from pathlib import Path
import os
import sys
import tempfile
import unittest
from unittest import mock

ROOT = Path(__file__).resolve().parents[2]
ENTRY = ROOT / "scripts/build.py"
if not ENTRY.exists():
    ENTRY = ROOT / "scripts/build.py"

spec = importlib.util.spec_from_file_location("build_entry", ENTRY)
build = importlib.util.module_from_spec(spec)
spec.loader.exec_module(build)


class BuildEntryTests(unittest.TestCase):
    def setUp(self):
        # These cases exercise planning and the session around mocked commands;
        # the tooling bootstrap has its own tests and must not run here.
        bootstrap = mock.patch.dict(os.environ, {"FORGEDEPS_BOOTSTRAP": "0"})
        bootstrap.start()
        self.addCleanup(bootstrap.stop)
        self.temp = tempfile.TemporaryDirectory(prefix="build-entry-")
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name) / "project with spaces"
        self.root.mkdir()

    def layout(self, kind):
        markers = {"aria": "modules/abi", "tools": "Workbench", "agent": "core/agent", "tutorial": "demos"}
        folder = self.root / markers[kind]
        folder.mkdir(parents=True)
        if kind == "tools":
            (folder / "CMakeLists.txt").write_text("", encoding="utf-8")

    def plan(self, *args, host="Linux"):
        return build.plan(build.arguments(list(args)), self.root, host)

    def test_aria_native_uses_cmake_and_ctest_without_fetch(self):
        self.layout("aria")
        commands = self.plan("--test", "--jobs", "2")
        self.assertEqual([row[0] for row in commands], ["cmake", "cmake", "ctest"])
        self.assertIn("-DARIA_BUILD_TESTS=ON", commands[0])
        self.assertIn("--no-tests=error", commands[-1])
        self.assertIn(str(self.root), commands[0])

    def test_consumers_prepare_shared_sdk_without_source_bootstrap(self):
        self.layout("agent")
        commands = self.plan("--offline")
        self.assertEqual(commands[0][0], "cmake")
        self.assertIn("-DARIA_DIR=", commands[0])
        self.assertIn("-DARIA_DEPENDENCIES_OFFLINE=ON", commands[0])
        self.assertFalse(any("fetch_aria.py" in str(row) for row in commands))

    def test_build_uses_current_python_for_all_sdk_consumers(self):
        self.layout("tools")
        executable = str(self.root / "venv with spaces" / "python")
        with mock.patch.object(build.sys, "executable", executable):
            commands = self.plan("--platform", "web", "--test", "--offline")
            self.assertEqual(commands[0][0], "cmake")
            configurations = [row for row in commands if row[0] == "cmake" and "-S" in row]
            self.assertEqual(len(configurations), 7)
            for row in configurations:
                self.assertIn("-DFORGEDEPS_PYTHON_EXECUTABLE=" + executable, row)
            with self.assertRaisesRegex(ValueError, "FORGEDEPS_PYTHON_EXECUTABLE"):
                self.plan("--cmake-arg=-DFORGEDEPS_PYTHON_EXECUTABLE=/other/python")

    def test_local_source_is_explicit_and_not_fetched(self):
        self.layout("tutorial")
        commands = self.plan("--aria-root", str(self.root / "local"), "--test")
        self.assertEqual(commands[0][0], "cmake")
        self.assertIn(f"-DARIA_ROOT={(self.root / 'local').resolve()}", commands[0])

    def test_agent_rejects_unimplemented_mobile_shell(self):
        self.layout("agent")
        with self.assertRaisesRegex(ValueError, "not implemented"):
            self.plan("--platform", "android")

    def test_tools_selects_one_shell(self):
        self.layout("tools")
        configure = self.plan("--platform", "web")[0]
        self.assertIn("-DWORKBENCH_TARGET_WEB=ON", configure)
        self.assertIn("-DWORKBENCH_TARGET_QT=OFF", configure)
        self.assertIn(str(self.root / "Workbench"), configure)

    def test_android_requires_explicit_toolchain(self):
        self.layout("aria")
        with mock.patch.dict(build.os.environ, {}, clear=True):
            with self.assertRaisesRegex(ValueError, "--ndk"):
                self.plan("--platform", "android")
        commands = self.plan("--platform", "android", "--ndk", str(self.root / "NDK"), "--arch", "x86_64")
        self.assertIn("-DANDROID_ABI=x86_64", commands[0])

    def test_mobile_tests_do_not_silently_run_host_ctest(self):
        self.layout("aria")
        with self.assertRaisesRegex(ValueError, "device runner"):
            self.plan("--platform", "ios", "--test", host="Darwin")

    def test_windows_toolchains_have_distinct_caches(self):
        self.layout("aria")
        msvc = self.plan("--toolchain", "msvc", host="Windows")[0]
        mingw = self.plan("--toolchain", "mingw", host="Windows")[0]
        self.assertNotEqual(msvc[msvc.index("-B") + 1], mingw[mingw.index("-B") + 1])
        self.assertIn("-DCMAKE_CXX_COMPILER=g++", mingw)

    def test_ios_sdk_has_distinct_cache(self):
        self.layout("aria")
        simulator = self.plan("--platform", "ios", host="Darwin")[0]
        device = self.plan("--platform", "ios", "--ios-sdk", "iphoneos", host="Darwin")[0]
        self.assertNotEqual(simulator[4], device[4])
        self.assertIn("-DCMAKE_OSX_SYSROOT=iphoneos", device)

    def test_configure_only_does_not_build(self):
        self.layout("aria")
        commands = self.plan("--configure-only", "--cmake-arg=-DARIA_BUILD_HTTP=ON")
        self.assertEqual(len(commands), 1)
        self.assertIn("-DARIA_BUILD_HTTP=ON", commands[0])

    def test_plan_does_not_create_build_tree(self):
        self.layout("aria")
        self.plan("--dry-run")
        self.assertFalse((self.root / "build").exists())

    def test_tools_test_runs_application_and_all_six_module_projects(self):
        self.layout("tools")
        commands = self.plan("--platform", "web", "--test", "--offline")
        tests = [row for row in commands if row[0] == "ctest"]
        self.assertIn("-DWORKBENCH_BUILD_TESTS=ON", commands[0])
        self.assertEqual(len(tests), 7)
        self.assertEqual(tests[0][2], commands[0][commands[0].index("-B") + 1])
        self.assertEqual(tests[0][-2:], ["--timeout", "120"])
        self.assertEqual([Path(row[2]).name for row in tests[1:]],
                         ["calendar", "cart", "dashboard", "frameworklab", "notes", "tools"])
        for row in tests:
            self.assertIn("--no-tests=error", row)
        module_configs = [row for row in commands if "-DWORKBENCH_TARGET_IOS=OFF" in row
                          and "-S" in row and "module-tests" in row[row.index("-B") + 1]]
        self.assertEqual(len(module_configs), 6)
        for row in module_configs:
            self.assertIn("-DWORKBENCH_TARGET_QT=OFF", row)
            self.assertIn("-DARIA_DEPENDENCIES_OFFLINE=ON", row)

    def test_quick_test_keeps_assembled_tests_without_standalone_builds(self):
        self.layout("tools")
        commands = self.plan("--platform", "web", "--quick-test", "--offline")
        self.assertIn("-DWORKBENCH_BUILD_TESTS=ON", commands[0])
        self.assertEqual([row[0] for row in commands], ["cmake", "cmake", "ctest"])
        self.assertIn("--no-tests=error", commands[-1])
        self.assertNotIn("module-tests", str(commands))

    def test_tools_test_cannot_disable_application_regressions(self):
        self.layout("tools")
        with self.assertRaisesRegex(ValueError, "WORKBENCH_BUILD_TESTS"):
            self.plan("--test", "--cmake-arg=-DWORKBENCH_BUILD_TESTS=OFF")
        configure = self.plan("--platform", "qt", "--test", "--configure-only")
        self.assertEqual(len(configure), 1)
        self.assertIn("-DWORKBENCH_BUILD_TESTS=ON", configure[0])

    def test_tools_mobile_builds_do_not_run_host_regressions(self):
        self.layout("tools")
        for target, host in (("android", "Linux"), ("ios", "Darwin")):
            with self.subTest(target=target):
                args = ["--platform", target, "--ndk", str(self.root / "NDK")]
                commands = self.plan(*args, host=host)
                self.assertFalse(any(row[0] == "ctest" for row in commands))
                self.assertNotIn("-DWORKBENCH_BUILD_TESTS=ON", commands[0])
                with self.assertRaisesRegex(ValueError, "device runner"):
                    self.plan(*args, "--test", host=host)

    def test_cache_conflict_does_not_delete_existing_build(self):
        directory = self.root / "existing"
        directory.mkdir()
        cache = directory / "CMakeCache.txt"
        cache.write_text("CMAKE_GENERATOR:INTERNAL=Ninja\nCMAKE_BUILD_TYPE:STRING=Release\n", encoding="utf-8")
        command = ["cmake", "-S", str(self.root), "-B", str(directory), "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Debug"]
        with self.assertRaisesRegex(ValueError, "another --build-dir"):
            build.validate_cache(command)
        self.assertTrue(cache.exists())
        command[-1] = "-DCMAKE_BUILD_TYPE=Release"
        build.validate_cache(command)

    def test_matching_runtime_path_is_added_for_ctest(self):
        command = ["ctest", "--test-dir", str(self.root), "-C", "Debug"]
        env = build.command_environment(command, {"PATH": "original"})
        self.assertTrue(env["PATH"].startswith(str(self.root / "bin/Debug")))
        self.assertTrue(env["PATH"].endswith("original"))

    def test_invalid_jobs_rejected(self):
        for jobs in ("0", "-1", "257"):
            with self.subTest(jobs=jobs), self.assertRaises(SystemExit):
                build.arguments(["--jobs", jobs])

    def test_extra_arguments_cannot_redirect_configure_or_override_configuration(self):
        self.layout("tutorial")
        for argument in ("-Belsewhere", "-Selsewhere", "--fresh", "--preset=other",
                         "-DCMAKE_GENERATOR:STRING=Ninja", "-DCMAKE_BUILD_TYPE:STRING=Debug"):
            with self.subTest(argument=argument), self.assertRaisesRegex(ValueError, "cmake-arg"):
                self.plan("--cmake-arg=" + argument)
        self.plan("--cmake-arg=-DCMAKE_BUILD_TYPE:STRING=Release")

    def test_selected_source_and_shell_cannot_be_overridden_by_extra_definition(self):
        self.layout("tools")
        for argument in ("-DARIA_DIR:PATH=/other/aria", "-DWORKBENCH_TARGET_QT:BOOL=ON"):
            with self.subTest(argument=argument), self.assertRaisesRegex(ValueError, "conflicts"):
                self.plan("--platform", "web", "--cmake-arg=" + argument)

    def test_apple_architecture_reaches_application_and_all_module_projects(self):
        self.layout("tools")
        commands = self.plan("--platform", "web", "--arch", "x86_64", "--test", host="Darwin")
        configs = [row for row in commands if row[0] == "cmake" and "-S" in row]
        self.assertEqual(len(configs), 7)
        for command in configs:
            self.assertIn("-DCMAKE_OSX_ARCHITECTURES=x86_64", command)

    def test_architecture_is_not_just_a_build_directory_label(self):
        self.layout("aria")
        with self.assertRaisesRegex(ValueError, "--arch"):
            self.plan("--arch", "arm64", host="Linux")
        with self.assertRaisesRegex(ValueError, "Android ABI"):
            self.plan("--platform", "android", "--ndk", "ndk", "--arch", "arm64")

    def test_msvc_ninja_selects_msvc_and_mingw_rejects_visual_studio(self):
        self.layout("aria")
        command = self.plan("--toolchain", "msvc", "--generator", "Ninja", host="Windows")[0]
        self.assertIn("-DCMAKE_CXX_COMPILER=cl", command)
        with self.assertRaisesRegex(ValueError, "MinGW-compatible"):
            self.plan("--toolchain", "mingw", "--generator", "Visual Studio 17 2022", host="Windows")

    def test_visual_studio_platform_reaches_all_projects_and_guards_cache(self):
        self.layout("tools")
        commands = self.plan("--generator", "Visual Studio 18 2026", "--generator-platform", "ARM64", "--test", host="Windows")
        configs = [row for row in commands if row[0] == "cmake" and "-S" in row]
        self.assertEqual(len(configs), 7)
        for command in configs:
            self.assertEqual(command[command.index("-A") + 1], "ARM64")
        directory = Path(configs[0][configs[0].index("-B") + 1])
        directory.mkdir(parents=True)
        (directory / "CMakeCache.txt").write_text("CMAKE_GENERATOR_PLATFORM:INTERNAL=x64\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "CMAKE_GENERATOR_PLATFORM"):
            build.validate_cache(configs[0], env={})
        with self.assertRaisesRegex(ValueError, "Visual Studio"):
            self.plan("--generator", "Ninja", "--generator-platform", "x64", host="Windows")

    def test_tutorial_sdk_uses_locked_exact_version_without_fetch_and_keeps_qt_prefix(self):
        self.layout("tutorial")
        lock = json.loads((ROOT / "dependencies.json").read_text(encoding="utf-8"))
        # Aria itself is not its own dependency; its source consumer fixture uses
        # the same known complete Git lock record as the downstream projects.
        if "aria" not in lock["dependencies"]:
            lock["dependencies"]["aria"] = {"artifact": "git", "provider": "github", "repo": "dqsjqian/Aria", "tag_prefix": "v", "resolved": {
                "version": "3.1.1", "requested": "latest", "revision": "a56ad396433f5278fba81d920ddd86d1fe5aa923",
                "url": "https://github.com/dqsjqian/Aria.git", "request_hash": "2c6620ad60a1854f8c761cdfd7caebc063116d49a2d34f36c920a1a617d014ce"}}
        version = lock["dependencies"]["aria"]["resolved"]["version"]
        (self.root / "dependencies.json").write_text(json.dumps(lock), encoding="utf-8")
        sdk, qt = self.root / "SDK with spaces", self.root / "Qt"
        command = self.plan("--aria-prefix", str(sdk), "--qt-prefix", str(qt), "--platform", "qt")[0]
        self.assertEqual(command[0], "cmake")
        self.assertIn("-DARIA_ROOT=", command)
        self.assertIn(f"-DARIA_SDK_PREFIX={sdk.resolve()}", command)
        self.assertIn(f"-DARIA_DEP_ARIA_VERSION={version}", command)
        self.assertIn(f"-DCMAKE_PREFIX_PATH={sdk.resolve()};{qt.resolve()}", command)
        self.assertTrue(command[command.index("-B") + 1].endswith("-sdk"))
        self.assertEqual(len(self.plan("deps", "--aria-prefix", str(sdk))), 1)
        with self.assertRaisesRegex(ValueError, "conflicts"):
            self.plan("--aria-prefix", str(sdk), "--cmake-arg=-DARIA_DEP_ARIA_VERSION=3.0.0")
        lock["dependencies"]["aria"]["version"] = "999.0.0"
        (self.root / "dependencies.json").write_text(json.dumps(lock), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "declaration changed"):
            self.plan("--aria-prefix", str(sdk))

    def test_sdk_requires_a_lock_and_is_tutorial_only(self):
        self.layout("tutorial")
        (self.root / "dependencies.json").write_text("{}", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "resolved Aria version"):
            self.plan("--aria-prefix", "sdk")
        with self.assertRaises(SystemExit):
            build.arguments(["--aria-prefix", "sdk", "--aria-root", "source"])
        (self.root / "core/agent").mkdir(parents=True)
        with self.assertRaisesRegex(ValueError, "only to AriaTutorial"):
            self.plan("--aria-prefix", "sdk")

    def test_cache_checks_typed_definitions_and_source_sdk_mode_changes(self):
        directory = self.root / "cache"
        directory.mkdir()
        cache = directory / "CMakeCache.txt"
        command = ["cmake", "-S", str(self.root), "-B", str(directory)]
        conflicts = (("CMAKE_TOOLCHAIN_FILE", "/old/toolchain", "/new/toolchain"),
                     ("CMAKE_CXX_COMPILER", "/old/compiler", "/new/compiler"),
                     ("CMAKE_OSX_ARCHITECTURES", "arm64", "x86_64"),
                     ("ARIA_DIR", "/old/source", "/new/source"),
                     ("ARIA_ROOT", "/source", ""),
                     ("ARIA_ROOT", "", "/source"),
                     ("ARIA_SDK_PREFIX", "/sdk/old", "/sdk/new"),
                     ("ARIA_DEP_ARIA_VERSION", "3.1.0", "3.1.1"),
                     ("CMAKE_PREFIX_PATH", "/sdk;/qt/old", "/sdk;/qt/new"))
        for key, old, new in conflicts:
            with self.subTest(key=key, old=old):
                content = f"{key}:STRING={old}\n"
                cache.write_text(content, encoding="utf-8")
                with self.assertRaisesRegex(ValueError, key):
                    build.validate_cache(command + [f"-D{key}:STRING={new}"], env={})
                self.assertEqual(cache.read_text(encoding="utf-8"), content)

    def test_prefix_cache_accepts_equivalent_paths_but_preserves_search_order(self):
        directory = self.root / "cache"
        directory.mkdir()
        first, second = self.root / "Qt", self.root / "SDK"
        first.mkdir()
        second.mkdir()
        (directory / "CMakeCache.txt").write_text(
            f"CMAKE_PREFIX_PATH:STRING={first};{second}\n", encoding="utf-8")
        command = ["cmake", "-S", str(self.root), "-B", str(directory)]
        build.validate_cache(command + [f"-DCMAKE_PREFIX_PATH={first}/../Qt;{second}"], env={})
        with self.assertRaisesRegex(ValueError, "CMAKE_PREFIX_PATH"):
            build.validate_cache(command + [f"-DCMAKE_PREFIX_PATH={second};{first}"], env={})
        with self.assertRaisesRegex(ValueError, "CMAKE_PREFIX_PATH"):
            build.validate_cache(command + [f"-DCMAKE_PREFIX_PATH={first};;{second}"], env={})
        link = self.root / "Qt-link"
        try:
            link.symlink_to(first, target_is_directory=True)
        except OSError:
            return  # The canonical-path and order checks above apply on every host.
        build.validate_cache(command + [f"-DCMAKE_PREFIX_PATH={link};{second}"], env={})

    def test_cached_toolchain_does_not_leak_into_unrequested_native_build(self):
        directory = self.root / "cache"
        directory.mkdir()
        (directory / "CMakeCache.txt").write_text("CMAKE_TOOLCHAIN_FILE:FILEPATH=/android/toolchain\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "CMAKE_TOOLCHAIN_FILE"):
            build.validate_cache(["cmake", "-S", str(self.root), "-B", str(directory)], env={})

    def test_environment_compiler_and_generator_changes_are_checked(self):
        directory = self.root / "cache"
        directory.mkdir()
        (directory / "CMakeCache.txt").write_text("CMAKE_CXX_COMPILER:FILEPATH=/old/cxx\nCMAKE_GENERATOR:INTERNAL=Ninja\n", encoding="utf-8")
        command = ["cmake", "-S", str(self.root), "-B", str(directory)]
        for env in ({"CXX": "/new/cxx"}, {"CMAKE_GENERATOR": "Unix Makefiles"}):
            with self.subTest(env=env), self.assertRaisesRegex(ValueError, "conflicts"):
                build.validate_cache(command, env)

    def test_multi_config_cache_does_not_treat_empty_build_type_as_conflict(self):
        directory = self.root / "cache"
        directory.mkdir()
        (directory / "CMakeCache.txt").write_text("CMAKE_BUILD_TYPE:STRING=\nCMAKE_CONFIGURATION_TYPES:STRING=Debug;Release\n", encoding="utf-8")
        build.validate_cache(["cmake", "-S", str(self.root), "-B", str(directory), "-DCMAKE_BUILD_TYPE=Release"], env={})

    def test_all_caches_are_checked_before_dependency_fetch(self):
        fetch = [sys.executable, "fetch_aria.py"]
        configure = ["cmake", "-S", str(self.root), "-B", str(self.root / "build")]
        with mock.patch.object(build, "plan", return_value=[fetch, configure]), \
             mock.patch.object(build, "validate_cache", side_effect=[None, ValueError("conflicting cache")]), \
             mock.patch.object(build.subprocess, "run") as run:
            self.assertEqual(build.main([]), 2)
            run.assert_not_called()

    # ── Workbench actions and toolchain environments (former platform scripts) ──

    def test_workbench_actions_plan_their_launch_steps(self):
        self.layout("tools")
        probe = self.plan("probe", "--platform", "qt", host="Darwin")
        self.assertEqual(probe[-1][:2], ["@launch", "qt"])
        self.assertEqual(probe[-1][-2:], ["Release", "--probe"])
        run = self.plan("run", "--platform", "web")
        self.assertEqual(run[-1][:2], ["@launch", "web"])
        self.assertEqual(run[-2][1], "--build")
        opened = self.plan("open", "--platform", "ios", host="Darwin")
        directory = Path(opened[0][opened[0].index("-B") + 1])
        self.assertEqual(opened[1:], [["open", str(directory / "workbench.xcodeproj")]])

    def test_workbench_actions_are_validated(self):
        self.layout("tools")
        with mock.patch.dict(build.os.environ, {}, clear=True):
            with self.assertRaisesRegex(ValueError, "probe supports"):
                self.plan("probe", "--platform", "ios", host="Darwin")
            with self.assertRaisesRegex(ValueError, "iphoneos"):
                self.plan("run", "--platform", "ios", host="Darwin")
            with self.assertRaisesRegex(ValueError, "signing team"):
                self.plan("run", "--platform", "ios", "--ios-sdk", "iphoneos", host="Darwin")
            with self.assertRaisesRegex(ValueError, "--apk"):
                self.plan("--apk", "--platform", "qt")

    def test_actions_belong_to_the_workbench(self):
        self.layout("aria")
        with self.assertRaisesRegex(ValueError, "Workbench action"):
            self.plan("run")

    def test_ios_device_build_signs_and_installs(self):
        self.layout("tools")
        commands = self.plan("run", "--platform", "ios", "--ios-sdk", "iphoneos", "--ios-team", "TEAM123",
                             "--ios-device", "DEVICE", host="Darwin")
        self.assertIn("-DWB_IOS_DEV_TEAM=TEAM123", commands[0])
        self.assertEqual(commands[1][-3:], ["--", "-allowProvisioningUpdates", "DEVELOPMENT_TEAM=TEAM123"])
        self.assertEqual(commands[-1][0], "@ios-install")
        self.assertEqual(commands[-1][-2:], ["Release", "DEVICE"])
        simulator = self.plan("--platform", "ios", "--ios-team", "TEAM123", host="Darwin")
        self.assertFalse(any("WB_IOS_DEV_TEAM" in argument for argument in simulator[0]))

    def test_android_build_stages_gradle_input_and_packages_apk(self):
        self.layout("tools")
        project = self.root / "Workbench/platform/android"
        project.mkdir(parents=True)
        (project / "gradlew").write_text("", encoding="utf-8")
        sdk = self.root / "sdk"
        tools = sdk / "cmake/3.22.1/bin"
        tools.mkdir(parents=True)
        for name in ("cmake", "ninja"):
            (tools / name).write_text("", encoding="utf-8")
        versions = {"ndk": "30.0.1", "cmake": "3.22.1"}
        with mock.patch.object(build, "android_toolchain", side_effect=lambda root, field: versions[field]), \
             mock.patch.dict(build.os.environ, {}, clear=True):
            commands = self.plan("--platform", "android", "--android-sdk", str(sdk), "--apk")
            offline = self.plan("--platform", "android", "--android-sdk", str(sdk), "--apk", "--offline")
            debug = self.plan("--platform", "android", "--android-sdk", str(sdk), "--apk", "--config", "Debug")
        self.assertEqual(offline[3][-1], "check")
        self.assertIn("--offline", offline[4])
        configure = commands[0]
        self.assertEqual(configure[0], str(tools / "cmake"))
        self.assertEqual(Path(configure[configure.index("-B") + 1]), (self.root / "build/platforms/android").resolve())
        self.assertIn(f"-DCMAKE_TOOLCHAIN_FILE={sdk / 'ndk/30.0.1'}/build/cmake/android.toolchain.cmake", configure)
        self.assertIn(f"-DCMAKE_MAKE_PROGRAM={tools / 'ninja'}", configure)
        self.assertEqual(commands[1][:2], [str(tools / "cmake"), "--build"])
        self.assertEqual(commands[2][0], "@stage-android")
        self.assertEqual(commands[3][-2:], [str(self.root / "scripts/ci/android_dependencies.py"), "resolve"])
        self.assertEqual(commands[4][:4], [str(project / "gradlew"), "-p", str(project), "assembleRelease"])
        self.assertIn("assembleDebug", debug[4])
        self.assertIn(f"-PwbNativeRoot={self.root}", commands[4])
        with self.assertRaisesRegex(ValueError, "--build-dir"):
            self.plan("--platform", "android", "--ndk", "ndk", "--apk", "--build-dir", str(self.root / "other"))
        with self.assertRaisesRegex(ValueError, "arm64-v8a"):
            self.plan("--platform", "android", "--ndk", "ndk", "--apk", "--arch", "x86_64")
        native = self.plan("--platform", "android", "--ndk", "ndk")
        self.assertEqual(native[-1][0], "@stage-android")

    def test_stage_android_collects_archives_and_requires_json_headers(self):
        directory = self.root / "android"
        for relative in ("core/app/libwb_core_app.a", "modules/cart/libwb_module_cart.a",
                         "CMakeFiles/x/libwb_ignored.a", "libaria_core.a"):
            (directory / relative).parent.mkdir(parents=True, exist_ok=True)
            (directory / relative).write_text(relative, encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "JSON headers"):
            build.stage_android(directory)
        (directory / "include/nlohmann").mkdir(parents=True)
        (directory / "include/nlohmann/json.hpp").write_text("", encoding="utf-8")
        build.stage_android(directory)
        build.stage_android(directory)  # lib/ itself is never re-collected
        self.assertEqual(sorted(path.name for path in (directory / "lib").iterdir()),
                         ["libwb_core_app.a", "libwb_module_cart.a"])

    def test_clean_removes_only_build_trees(self):
        self.layout("tools")
        commands = self.plan("clean", "--platform", "web")
        self.assertEqual(commands[0][0], "@clean")
        target = Path(commands[0][1])
        (target / "nested").mkdir(parents=True)
        build.clean(commands[0][1:], root=self.root)
        self.assertFalse(target.exists())
        for protected in (self.root / "Workbench", self.root / "build", self.root):
            with self.subTest(path=protected), self.assertRaisesRegex(ValueError, "Refusing"):
                build.clean([str(protected)], root=self.root)
            self.assertTrue(protected.exists())
        external = Path(self.temp.name) / "external build"
        external.mkdir()
        (external / "CMakeCache.txt").write_text("", encoding="utf-8")
        build.clean([str(external)], root=self.root)
        self.assertFalse(external.exists())
        android = self.plan("clean", "--platform", "android")
        self.assertEqual([Path(path).name for path in android[0][1:]], ["android", "build", ".cxx"])

    def test_executables_are_found_in_each_layout(self):
        directory = self.root / "out"
        web = directory / "bin/Release/workbench_web.exe"
        web.parent.mkdir(parents=True)
        web.write_text("", encoding="utf-8")
        self.assertEqual(build.executable("web", directory, "Release", host="Windows"), web)
        bundle = directory / "platform/qt/workbench.app"
        (bundle / "Contents/MacOS").mkdir(parents=True)
        (bundle / "Contents/MacOS/workbench").write_text("", encoding="utf-8")
        self.assertEqual(build.executable("qt", directory, "Release", host="Darwin"),
                         bundle / "Contents/MacOS/workbench")
        self.assertEqual(build.executable("qt", directory, "Release", host="Darwin", bundle=True), bundle)
        with self.assertRaisesRegex(ValueError, "not found"):
            build.executable("qt", directory, "Release", host="Linux")
        (directory / "platform/qt/workbench").write_text("", encoding="utf-8")
        self.assertEqual(build.executable("qt", directory, "Release", host="Linux"), directory / "platform/qt/workbench")

    def test_qt_probe_is_offscreen_and_mac_run_opens_the_bundle(self):
        directory = self.root / "out"
        binary = directory / "platform/qt/workbench.app/Contents/MacOS/workbench"
        binary.parent.mkdir(parents=True)
        binary.write_text("", encoding="utf-8")
        run = mock.Mock()
        build.launch("qt", directory, "Release", ["--probe"], {"PATH": "p"}, host="Darwin", run=run)
        self.assertEqual(run.call_args.args[0], [str(binary), "--probe"])
        self.assertEqual(run.call_args.kwargs["env"]["QT_QPA_PLATFORM"], "offscreen")
        build.launch("qt", directory, "Release", [], {"PATH": "p"}, host="Darwin", run=run)
        self.assertEqual(run.call_args.args[0], ["open", str(directory / "platform/qt/workbench.app")])

    def test_devicectl_selection_install_and_launch(self):
        listing = ("Name   Hostname      Identifier                             State      Model\n"
                   "Phone  phone.local   12345678-ABCD-ABCD-ABCD-1234567890AB   connected  iPhone   physical\n"
                   "Sim    -             708275A3-9904-4BFE-B86A-CA7F1236C327   shutdown   iPhone   simulated\n")
        self.assertEqual(build.connected_device(listing), "12345678-ABCD-ABCD-ABCD-1234567890AB")
        self.assertIsNone(build.connected_device("Old  -  00008120-001474580AA0C01E  unavailable  iPhone  physical"))
        (self.root / "ios/Debug-iphoneos/workbench.app").mkdir(parents=True)
        run = mock.Mock(side_effect=[mock.Mock(stdout=listing), mock.Mock(returncode=0), mock.Mock(returncode=0)])
        build.ios_install(self.root / "ios", "Debug", "", {}, run=run)
        calls = [call.args[0] for call in run.call_args_list]
        self.assertEqual(calls[1][:5], ["xcrun", "devicectl", "device", "install", "app"])
        self.assertEqual(calls[2][-1], build.IOS_BUNDLE_ID)
        quiet = mock.Mock(return_value=mock.Mock(stdout=""))
        self.assertIsNone(build.ios_install(self.root / "ios", "Debug", "", {}, run=quiet))
        quiet.assert_called_once()

    def test_xcode_environment_falls_back_to_an_installed_xcode(self):
        developer = self.root / "Xcode.app/Contents/Developer"
        developer.mkdir(parents=True)
        run = mock.Mock(side_effect=lambda command, env, **_: mock.Mock(returncode=0 if env.get("DEVELOPER_DIR") else 1))
        env = build.xcode_environment({}, run=run, candidates=(str(self.root / "Missing.app"), str(self.root / "Xcode.app")))
        self.assertEqual(env["DEVELOPER_DIR"], str(developer))
        with self.assertRaisesRegex(ValueError, "Full Xcode"):
            build.xcode_environment({}, run=mock.Mock(return_value=mock.Mock(returncode=1)), candidates=())

    def test_msvc_environment_discovers_visual_studio_and_windows_sdk(self):
        vs = self.root / "VS"
        for version in ("14.40.1", "14.50.2"):
            (vs / "VC/Tools/MSVC" / version / "bin/Hostx64/x64").mkdir(parents=True)
        kits = self.root / "Kits"
        for version in ("10.0.22621.0", "10.0.26100.0", "wdf"):
            (kits / "Include" / version).mkdir(parents=True)
        prepared, details = build.msvc_environment({"Path": "a", "PATH": "b", "VSINSTALLDIR": str(vs)}, kits=kits)
        self.assertEqual((details["msvc"], details["windows_sdk"]), ("14.50.2", "10.0.26100.0"))
        self.assertEqual([key for key in prepared if key.upper() == "PATH"], ["PATH"])
        parts = prepared["PATH"].split(os.pathsep)
        self.assertEqual(parts[0], str(vs / "VC/Tools/MSVC/14.50.2/bin/Hostx64/x64"))
        self.assertEqual(parts[-1], "b")
        self.assertIn(str(kits / "Include/10.0.26100.0/ucrt"), prepared["INCLUDE"].split(os.pathsep))
        self.assertIn(str(kits / "Lib/10.0.26100.0/um/x64"), prepared["LIB"].split(os.pathsep))
        programs = self.root / "Program Files"
        installer = programs / "Microsoft Visual Studio/Installer"
        installer.mkdir(parents=True)
        (installer / "vswhere.exe").write_text("", encoding="utf-8")
        run = mock.Mock(side_effect=[mock.Mock(stdout=f"{vs}\n"), mock.Mock(stdout="18.0.11205\n")])
        self.assertEqual(build.visual_studio({"ProgramFiles": str(programs), "PATH": ""}, run=run), (vs, 18))
        missing = build.msvc_environment({"PATH": ""}, run=mock.Mock(return_value=mock.Mock(stdout="")))
        self.assertIsNone(missing[0])

    def test_windows_environment_merges_path_and_bootstraps_msvc_for_ninja(self):
        self.layout("tools")
        qt = ["--qt-prefix", str(self.root / "Qt")]
        ninja = build.arguments(["--generator", "Ninja", "--toolchain", "msvc", *qt])
        commands = build.plan(ninja, self.root, "Windows")
        env = {"Path": "x", "PATH": "y", "INCLUDE": r"C:\msys64\ucrt64\include", "CPATH": "kept"}
        prepared = {"PATH": "msvc"}
        details = {"msvc": "14", "windows_sdk": "10", "visual_studio": "VS"}
        with mock.patch.object(build, "msvc_environment", return_value=(prepared, details)) as discover, \
             mock.patch.object(build.shutil, "which", return_value=None):
            self.assertIs(build.prepare_environment(ninja, commands, env, host="Windows"), prepared)
        passed = discover.call_args.args[0]
        self.assertEqual(([key for key in passed if key.upper() == "PATH"], passed["PATH"]), (["PATH"], "y"))
        self.assertNotIn("INCLUDE", passed)
        self.assertEqual(passed["CPATH"], "kept")
        visual_studio = build.arguments(["--toolchain", "msvc", *qt])
        with mock.patch.object(build, "msvc_environment") as discover:
            build.prepare_environment(visual_studio, build.plan(visual_studio, self.root, "Windows"), env, host="Windows")
        discover.assert_not_called()
        with mock.patch.object(build, "msvc_environment", return_value=(None, "missing")), \
             mock.patch.object(build.shutil, "which", return_value=None), \
             self.assertRaisesRegex(ValueError, "developer shell"):
            build.prepare_environment(ninja, commands, env, host="Windows")

    def test_windows_qt_prefers_the_newest_msvc_kit(self):
        for version, kit in (("6.8.3", "msvc2022_64"), ("6.10.3", "msvc2019_64"), ("6.11.0", "mingw_64")):
            config = self.root / "Qt" / version / kit / "lib/cmake/Qt6"
            config.mkdir(parents=True)
            (config / "Qt6Config.cmake").write_text("", encoding="utf-8")
        self.assertEqual(build.windows_qt({}, roots=[self.root / "missing", self.root / "Qt"]),
                         self.root / "Qt/6.10.3/msvc2019_64")

    def test_cache_checks_accept_sdk_cmake_and_skip_internal_steps(self):
        directory = self.root / "cache"
        directory.mkdir()
        (directory / "CMakeCache.txt").write_text("CMAKE_BUILD_TYPE:STRING=Release\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "CMAKE_BUILD_TYPE"):
            build.validate_cache([str(self.root / "sdk/cmake"), "-S", str(self.root), "-B", str(directory),
                                  "-DCMAKE_BUILD_TYPE=Debug"], env={})
        build.validate_cache(["@stage-android", str(directory)], env={})

    def test_internal_steps_are_dispatched_and_unknown_steps_rejected(self):
        with mock.patch.object(build, "stage_android") as stage:
            build.run_step(["@stage-android", "native"], {})
        stage.assert_called_once_with(Path("native"))
        with self.assertRaisesRegex(ValueError, "Unknown build step"):
            build.run_step(["@unknown"], {})


if __name__ == "__main__":
    unittest.main()