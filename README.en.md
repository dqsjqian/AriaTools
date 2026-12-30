<h1 align="center"><img src="images/readme-hero.svg" width="100%" alt="AriaTools · One workbench. Four hosts."></h1>

<p align="center"><strong>Follow one module from its shared C++ logic to Qt, iOS, Android and the web.</strong></p>

[简体中文](README.md)　·　[Quick start](#guide-quick-start)　·　[Modules](#guide-modules)　·　[Screenshots](#guide-screenshots)　·　[Dependencies](docs/dependency-updates.en.md)

[Aria](https://github.com/dqsjqian/Aria) · Qt 6 / iOS / Android / Web

[![C++23](https://img.shields.io/badge/C%2B%2B-23-blue.svg)](https://en.cppreference.com/w/cpp/23)
[![Source version](https://img.shields.io/badge/AriaTools-v1.3.3-green.svg)](https://github.com/dqsjqian/AriaTools/releases)
[![Framework](https://img.shields.io/badge/Aria-v3.5.1-blueviolet.svg)](https://github.com/dqsjqian/Aria)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

See the [Workbench architecture guide](Workbench/docs/ARCHITECTURE.md) for directory responsibilities and module layering.

Dependencies retain their own licenses; see [third-party notices and distribution scope](THIRD_PARTY_NOTICES.md). Android builds package selected license texts and an input inventory in the APK's `assets/licenses/`.

---

## 🎯 What is this?

**AriaTools** (formerly AiTools) is the flagship cross-platform example for [Aria](https://github.com/dqsjqian/Aria) (C++23 reactive MVVM framework, Mira-powered HTTP transport) — and a **best-practice blueprint** for Aria's cross-platform architecture:

- **One pure-C++ core (Model + ViewModel + Service), four platform view shells** (Qt6 desktop / iOS UIKit / Android Compose / Web HTTP)
- **Plugin-style modular architecture**: 17 business modules, one static library each (`wb_module_<name>`); adding a module = one directory + one registration line
- **All logic sinks into the cross-platform layer** (VM/Model/Service); views only bind and render — no business computation, no state juggling, no hard-coded copy in views
- **Zero-logic views are enforced by architecture**: every platform resolves pages through a registration registry (QtViewFactory / UIViewFactory / ComposeViewFactory) keyed by module id

> In short: **AriaTools demonstrates "one ViewModel, four platforms"** — the ViewModel is a single C++ codebase; Qt / iOS / Android / Web each only write their own view shell.

## ✨ Key Features

- 🧩 **Plugin module architecture** — `IModule` contract + `make_<mod>_module()` factory + explicit `ModulesManifest` registration; modules depend only on core infrastructure (`ModuleContext`), never on each other
- 📦 **One module, one library** — single-line `wb_add_module()`; SOURCES (cross-platform logic) + QT_SOURCES / IOS_SOURCES / Android pages (platform views) compiled per-platform
- 🎛 **Strongly-typed MVVM** — View → ViewModel → Model → Service → infrastructure, DI via `ServiceHub`/Container; no Service Locator, no global singletons
- 🌍 **Internationalization** — `aria::i18n` used directly: `ServiceHub` owns an explicit `LocaleContext` (XML catalog, `zh-CN` default, shared `common` domain); VMs compose `aria::i18n::TextBindings` with an explicit module domain and refresh on language switches
- 🔌 **Platform service injection** — UI-thread executor / worker pool / delayed scheduler injected by each platform shell into `ServiceHub`; modules get them via `ModuleContext` — business code stays platform-free
- 🖥 **Four platform shells** — Qt6 (desktop), iOS (UIKit), Android (Compose side-channel + native View/JniAdapter paths), Web (HTTP/REST/SSE thin client)
- 🧭 **Route presentation** — `ctx.navigate<I>(payload, NavOptions)` resolves the target through `aria::app::TypedRouteRegistry`, pushes it onto `aria::binding::Navigator` and picks HOW it appears in one call: `Push` (stack-embedded) / `Modal` (dialog) / `Window` (standalone top-level window). Each shell maps it to the native presentation (Qt QStackedWidget / QDialog / top-level window; iOS child VC / present VC; Android embedded / Compose Dialog); closing a modal or window pops the stack entry
- 🧩 **Extension points (`aria::app::MountRegistry`)** — `IModule::contribute` lets one module mount its UI into a slot another module declares (VS Code `contributes.views` / Eclipse extension-point pattern): `provide(slotId, providerId, factory)` / `resolve(slotId)`; host and provider are fully decoupled (host only knows the slot id, provider never knows the host); `set_enabled` hot-toggles, empty slots render a placeholder (graceful degradation); the mounted VM is the provider's PRIMARY instance — shares state with the module's own tab, so interaction is identical across all three platforms
- 🧪 **Framework Lab** — a real cross-platform module combining `ObservableList`, `FilteredList`, `Selection`, `Property` → `Computed` derivations, and `GraphInspector` snapshots in one shared C++ ViewModel.

## 🏗 Architecture

```
AriaTools/
├── Workbench/
│   ├── core/                     # ★ pure C++, zero platform-UI dependency
│   │   ├── utils/                #   wb_utils
│   │   ├── infra/                #   wb_infra (locale/storage/settings/…) + DI + EventBus
│   │   ├── module_api/           #   wb_module_api (IModule/ModuleContext/NavigationEntryVm)
│   │   └── app/                  #   wb_core_app (AppCore + ModulesManifest)
│   ├── modules/<mod>/            # ★ business modules, one static lib each
│   │   ├── viewmodels/           #   VM: all business logic (Property/Computed/Command)
│   │   ├── models/ services/     #   Model / Service
│   │   ├── module/               #   business entry: IModule + VM factory
│   │   ├── platforms/qt/         #   View + separate ViewEntry (QT_SOURCES)
│   │   ├── platforms/ios/        #   UIKit View + separate ViewEntry (IOS_SOURCES)
│   │   ├── platforms/android/    #   Compose Page + separate PageEntry
│   │   └── assets/i18n/          #   module strings
│   └── platform/
│       ├── qt/                   #   Qt shell (QtViewFactory + UiHelpers)
│       ├── ios/                  #   iOS shell (UIViewFactory + IosUi)
│       ├── android/              #   Compose + typed JniAdapter lab
│       └── web/                  #   HTTP/REST/SSE shell + thin browser client
└── $FORGEDEPS_HOME/build/aria/<target>               # Aria framework (pinned fetch: scripts/ci/fetch_aria.py)
```

**Data flow (JNI side-channel; identical shape on every platform)**:

```
C++ VM (aria::Property) → on_changed → JNI callback → Kotlin StateFlow → Compose recomposition
```

<a id="guide-modules"></a>

## 📦 Modules (17)

| Module | Purpose | Aria capabilities demonstrated |
|---|---|---|
| dashboard | Home overview | Property / i18n / extension-point host (mounted cart, hot-toggle) + cross-module nav (modal / window) |
| notes / calendar / tools | Notes / Calendar / Tools | ObservableList / forms |
| settings / sync | Settings / Sync | service injection / EventBus |
| tipcalc | Tip calculator | Computed / Command / reactive::batch |
| unitconvert | Unit converter | auto-tracking Computed |
| cart | Shopping cart | ObservableList derived collections |
| signup | Sign-up form | FormField / FormValidator |
| search | Search box | debounce / delayed scheduling |
| login | Fake login | AsyncCommand / executor injection |
| chat | Chat room | EventBus cross-module messaging |
| theme | Theme switch | Container DI |
| wizard | Sign-up wizard | multi-step form state machine |
| frameworklab | Framework capability lab | ObservableList + FilteredList + Selection / Property → Computed derivations / GraphInspector snapshots |
| echo | Hot-plug template | minimal module skeleton |

### Platform View contract

Every platform separates page implementation from platform registration:

| Platform | UI implementation | Registration entry |
|---|---|---|
| Qt | `<Mod>View.h/.cpp` | `<Mod>ViewEntry.cpp` |
| iOS | `<Mod>View.h/.mm` or ViewController | `<Mod>ViewEntry.mm` |
| Android | `<Mod>Page.kt` | `<Mod>PageEntry.kt` |

The business `module/<Mod>Module.cpp`, UI implementation, and platform Entry are three distinct layers. View/Page files must not register themselves with a Factory.

### Cross-module extension points (aria::app::MountRegistry)

Besides *navigating* (pushing another module's page onto the stack), a module can *mount* its UI into a slot another module declares — the C++ take on VS Code `contributes.views` / Eclipse extension points, fully decoupled both ways:

```cpp
// provider (cart module, inside IModule::contribute; AppCore owns the handle)
handles += ctx.mounts().provide(DashboardSlots::kContent, id(),
    [](ModuleContext& context) {
        return context.views().get("cart");  // shares state with the cart tab
    });

// host (dashboard module)
if (auto m = ctx.mounts().resolve(DashboardSlots::kContent)) {
    // render m->provider_id's UI via the View factory, data from m->vm
} else {
    render_placeholder();  // empty slot -> placeholder (graceful degradation)
}
```

- **Zero coupling**: the host only knows the slot id, the provider never knows who consumes it; deleting the provider module just empties the slot — no crash
- **Hot toggle**: `set_enabled(slotId, bool)` keeps the provider factory and only flips the switch — dashboard's "toggle extension" button demonstrates it
- **Parameterized mounts**: `resolve<IMountCartArgs>(slot, CartArgs{...})` passes a typed struct, `resolve<IMountArgs>(slot, json)` passes JSON; a VM that lacks the interface or rejects the payload is not mounted
- **Registrations are handles**: providing the same slot twice throws `std::invalid_argument` and rolls the whole startup back; releasing the handle revokes the contribution
- **Shared instance**: the mounted VM is the provider's PRIMARY instance, so the mounted UI and the module's tab show/edit the same data; Android side-channel command routing works with zero changes
- **Orthogonal to navigation**: navigation pushes a fresh page instance (returnable); mounting is a resident shared panel. The dashboard demonstrates both at once (mounted cart + modal/window navigation)

<a id="guide-screenshots"></a>

## 🖼 Cross-platform screenshots

AriaTools runs on the Aria framework plus native view shells per platform; one C++ ViewModel produces the same result on all four:

| Platform | Screenshot | Adapter |
|---|---|---|
| macOS (Qt6) | ![AriaTools-Mac](docs/marketing/images/AriaTools-Mac.png) | `aria-qt6` |
| iOS / UIKit | ![AriaTools-iOS](docs/marketing/images/AriaTools-iOS.png) | `aria-uikit` |
| Android (Compose side-channel) | ![AriaTools-Android](docs/marketing/images/AriaTools-Android.png) | `aria-jni` |
| Web (HTTP/REST/SSE) | ![AriaTools-Web](docs/marketing/images/AriaTools-Web.png) | `aria-http` |

> **Why no Windows / Linux screenshots?** The macOS shell is built on **Aria (the
> framework base) + the Qt6 adapter (the View layer)**; the Windows and Linux builds
> look identical to the macOS one (same Qt widgets + the same C++ ViewModel), so
> duplicate screenshots would add nothing. Windows additionally has two independently
> validated toolchains — MSVC + Qt6 and MSYS2 UCRT64.

## Portable Python entry

Every platform uses the single entry `scripts/build.py` (the former
`Workbench/scripts/` platform scripts were merged into it):

| Command | Purpose |
|---|---|
| `build` (default) | configure and build; `--test` runs the host regressions |
| `run` | build, then start: Qt (`open` on the macOS .app), the Web server, or an iOS device (signed, installed and launched with devicectl) |
| `probe` | build, then run the `--probe` self-check: Qt (offscreen) instantiates every module and View, Web verifies the HTTP protocol |
| `open` | generate the iOS Xcode project and open it |
| `clean` | delete the planned build tree (Android: also the Gradle outputs); only build trees are deleted |
| `env` | report the toolchain a build would use (MSVC / Xcode / Android SDK, NDK and CMake / ForgeDeps workspace); non-zero when missing |
| `deps` | configure only, preparing the shared dependency SDKs |

`--platform qt|web|ios|android` selects the implemented native shell/core. Use
`--dry-run` for a read-only command plan, `--offline` for cached dependencies.
For desktop builds, `--test` enables and runs the application's CTest suite,
including localization, module composition, and the Qt offscreen probe, then
separately configures, builds and runs the six module CTest projects: calendar,
cart, dashboard, frameworklab, notes and tools. Mobile execution still requires a
simulator or device runner. Build directories isolate platform, toolchain,
configuration, architecture and iOS SDK; switching configuration never wipes
another directory.

- **Android**: the build directory is `build/platforms/android`, the Gradle
  project's native input. Without `--ndk`/`ANDROID_NDK_ROOT` the NDK comes from
  the `android-dependencies.json` profile inside `ANDROID_SDK_ROOT` (or
  `--android-sdk`), together with the profile's SDK CMake/Ninja. After the build,
  `libwb_*.a` is collected into `lib/` and the JSON headers are checked; `--apk`
  then runs `android_dependencies.py resolve` and `gradlew assembleRelease` under
  the same SDK lease. The APK is signed with the local debug key, so it installs
  directly; use your own key to distribute it.
- **iOS**: Xcode generator; when `xcode-select` points at the Command Line Tools
  only, an installed Xcode is used through `DEVELOPER_DIR` for that build.
  `--ios-sdk iphoneos` with `--ios-team` (or `WB_IOS_DEV_TEAM`) enables automatic
  signing; `run` uses `--ios-device` (or `WB_IOS_DEVICE`) or the first connected device.
- **Windows**: the default Visual Studio generator finds MSVC itself. With
  `--generator Ninja` outside a developer shell, vswhere and the registry locate
  Visual Studio, the newest MSVC toolset and the Windows SDK for PATH/INCLUDE/LIB;
  PATH variants differing only in case are merged and MSYS2 INCLUDE/LIB values are
  dropped. Without `--qt-prefix`/`QT_DIR` the standard Qt installer folders are
  searched for `msvc2022_64`/`msvc2019_64`. External TLS dependencies still need
  Perl/NASM; MSYS2 UCRT64 requires make, perl and git.

On macOS, `--arch x86_64` / `--arch arm64` selects the actual architecture of
both the app and module tests. Visual Studio accepts `--generator-platform x64`
(or `ARM64`). `--cmake-arg=-DNAME[:TYPE]=VALUE` adds CMake definitions without
overriding the selected configuration, source or platform. Existing build caches
are checked for compiler, toolchain, architecture and dependency-path conflicts
before fetching or configuring; choose another build directory on conflict.

<a id="guide-quick-start"></a>

## 🚀 Quick Start

Install the build tools and register one workspace shared by your projects:

```bash
python -m pip install -r requirements-build.txt
python -m forgedeps init /path/to/ForgeDepsWorkspace
python scripts/build.py --test
```

Builds use the recorded `dependencies.json` selection without selecting new releases. `FORGEDEPS_HOME` overrides the registered workspace. Sources live in `sources/`; Aria and third-party SDKs live in `build/<name>/<target>/`. Applications link those prefixes directly. Each target keeps one current artifact; changes to versions, compilers, ABI, source contents or recipes rebuild it transactionally and preserve the previous artifact on failure.

This project uses Aria 3.5.1's `aria::i18n` and `aria::app`, configured by ForgeRecipes 0.2.0. Build tooling is pinned in `requirements-build.txt`; the Aria source version and revision are pinned in `dependencies.json`.

`--aria-root /path/to/Aria` (CMake `ARIA_DIR`, or Tutorial `ARIA_ROOT`) selects editable sources which are still content-hashed and built into the shared SDK. Qt, NDK and Apple SDKs are installed separately; actual toolchain and Qt contents participate in artifact identity. Use `scripts/ci/update_dependencies.py` to change versions, then review and commit the lock.

The Python entry holds reader leases through configure, build, tests and deployment. For manual commands use `python -m forgedeps.build_kit.session --configure -- cmake -S ... -B ...`, then `python -m forgedeps.build_kit.session --build-dir <build> -- <command>`. Offline builds require prepared sources/downloads and the toolchain; incompatible or modified artifacts fail verification.

`fetch_aria.py` is optional shared-source preparation. Local mirror development checkouts require `--source <repo> --destination <path>`. Application builds prepare their SDK automatically.


### Qt desktop (macOS / Linux / Windows)

```bash
python scripts/build.py --platform qt                 # configure + build (Release; Homebrew Qt on macOS)
python scripts/build.py run --platform qt             # build and launch
python scripts/build.py probe --platform qt           # build + verify every module and Qt View
python scripts/build.py --platform qt --quick-test    # run host tests without six standalone builds
python scripts/build.py --platform qt --test          # build + application and six module tests
python scripts/build.py --platform qt --config Debug  # Debug (separate build directory)
```

Windows defaults to MSVC with the Visual Studio generator; Qt comes from
`--qt-prefix`, `QT_DIR` or the standard Qt installer folders. `--generator Ninja`
prepares the MSVC environment automatically, `--generator "Visual Studio 18 2026"
--generator-platform x64` selects Visual Studio explicitly, and MSYS2 uses
`--toolchain mingw`.

### iOS (needs Xcode)

```bash
python scripts/build.py open --platform ios           # generate and open the Xcode project
python scripts/build.py --platform ios                # simulator build (no signing)
python scripts/build.py run --platform ios --ios-sdk iphoneos --ios-team YOUR_TEAM_ID  # sign, install and launch on a device
```

### Android (locked toolchain profile)

Install the SDK/NDK/CMake and JDK selected by the
[Android dependency profile](docs/android-dependencies.md). The current profile
uses NDK r30, compile SDK 37.1 and JDK 17. The entry reads exact toolchain versions
from `android-dependencies.json`; the native core and APK must use the same selection.

```bash
python scripts/build.py --platform android            # core static libs only -> build/platforms/android/
python scripts/build.py --platform android --apk      # core + Gradle APK
python scripts/build.py clean --platform android      # remove native and Gradle outputs
```

### Web

The Web shell has no Qt dependency; the commands are the same on every desktop OS:

```bash
python scripts/build.py --platform web                # build the C++ HTTP shell
python scripts/build.py run --platform web            # serve http://127.0.0.1:19090
python scripts/build.py probe --platform web          # verify /aria/health + /aria/views
```

The Web shell reuses the C++ `TipCalcVm`: browser input hops from an HTTP worker to the graph thread before writing `Property`; derived results return from `Computed` through `BindingEngine` and REST/SSE.

## 🛠 Tech Stack

| Area | Technology |
|---|---|
| Language | C++23 |
| Framework | [Aria](https://github.com/dqsjqian/Aria) (pinned fetch, C++23 MVVM) |
| Desktop | Qt6 (macOS / Windows / Linux) |
| iOS | UIKit (Xcode project) |
| Android | Kotlin + Jetpack Compose side-channel; Android View + typed JniAdapter lab |
| Web | Aria HTTP adapter (REST/SSE) + thin browser client |
| Build | CMake + Gradle + Xcode |

## 📜 License

MIT © dqsjqian
