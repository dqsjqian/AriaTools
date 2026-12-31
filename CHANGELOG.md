# Changelog

## 1.3.4 — 2026-12-31

- Move the application to the repository root: `core/`, `modules/`, `platform/`, `cmake/` and `tests/` no longer sit below `Workbench/`. Configure with `cmake -S .`; `scripts/build.py` usage is unchanged. Existing build directories have to be configured again.

## 1.3.3 — 2026-12-30

- Use the prebuilt Aria 3.5.1 and Mira 1.7.0 packages on macOS, iOS, Android, Linux and Windows when one matches the toolchain, and build the locked sources otherwise.
- Assemble the Android APK as Release, signed with the local debug key. `--config Debug` still builds the debug APK. CI builds the iOS app as Release too.
- Update OpenSSL to 4.1.1.

## 1.3.2 — 2026-12-17

- Use Mira 1.6.0 for the Workbench Web probe. The five-second timeout now covers the entire request, including reading the response. Limit each reply to 1 MiB.
- Pin the refreshed Aria 3.5.0 release alongside Mira 1.6.0.

## 1.3.1 — 2026-12-17

- Use Aria 3.5.0's `FeatureProvider` for Workbench pages while retaining the `ViewModelProvider` fallback for older SDKs.
- Refresh the English and Chinese guides with direct links to setup, modules and screenshots.

## 1.3.0 — 2026-12-15

- Preserve drafts across background events and folder changes. Ask before switching away from a modified note and name unreadable notes on reload.
- Update Qt lists incrementally, validate calendar data before replacing the cache, and keep sync credentials out of shared Android properties.
- Disable file encryption commands when the platform has no crypto backend. The sync module remains a demonstration.
- Use server-sent events for the web calculator, with a REST fallback. Add `--quick-test` for host tests without rebuilding the six standalone module projects.
- Build against Aria 3.4.2 and Mira 1.5.0. CI checks out the exact Aria commit from the dependency lock.

## 1.2.1 — 2026-11-30

- Update the Workbench dependency lock to Aria 3.4.1 and Mira 1.4.0, and use ForgeRecipes 0.1.11 with OpenSSL 4.1.0.
- Update Android to Compose BOM 2026.11.01 and Lifecycle 2.11.1. Compile against SDK 37.1 as required by Compose; the minimum and target SDKs are unchanged.

## 1.2.0 — 2026-11-25

- Use Aria's localization and application composition modules in Workbench.
- Remove the Workbench wrappers over them (`BaseVm`, `wb::i18n`, `II18nService`,
  `NavigatorHost` and the `MountRegistry`/`ModuleRegistry` facades). ViewModels
  derive from `aria::binding::ViewModel` and compose `aria::i18n::TextBindings`;
  `wb::infra::make_locale` keeps the zh-CN / `common` / domain-first policy;
  `ModuleContext` owns the Aria navigator, route, mount and view registries and
  adds `navigate<I>()`; `wb_module_api` is header-only.
- Replace `IModule::register_navigation`/`register_mounts` with
  `IModule::contribute(ctx, handles)`. Behavior changes: a duplicate route or slot
  registration now throws and rolls the startup back instead of being ignored,
  and translation domains are written explicitly instead of being inferred from
  the source path.
- Merge the platform scripts (`Workbench/scripts/gen-*.sh`, `gen-*.ps1`,
  `msvc-env.ps1`) into `scripts/build.py`: `run`, `probe`, `open`, `clean` and
  `env` commands, Android `--apk` packaging, signed iOS device install/launch,
  and MSVC/Windows SDK discovery for Ninja builds.
- Expire view registries before releasing their shutdown handles.
- Build against Aria 3.4.0 and Mira 1.3.0; select OpenSSL 4.1.0 with
  ForgeRecipes 0.1.10.

## 1.1.0

- Select the published Aria 3.2.0 and Mira 1.1.1 dependencies.
- Add one configure/build/test entry point with explicit platform selection.
- Validate typed CMake definitions, configuration, compilers, source/SDK locations
  and cached build identity before fetching or configuring.
- Apply selected macOS architectures and Visual Studio generator platforms to
  the actual application and test projects.
- Build and run all six independent module test projects through `--test`.