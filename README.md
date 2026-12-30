<h1 align="center"><img src="images/readme-hero.svg" width="100%" alt="AriaTools · 从一个模块看懂应用装配：同一套业务逻辑如何接入 Qt、iOS、Android 和 Web。"></h1>

<p align="center"><strong>从一个模块看懂应用装配：同一套业务逻辑如何接入 Qt、iOS、Android 和 Web。</strong></p>

[English](README.en.md)　·　[快速开始](#guide-quick-start)　·　[模块清单](#guide-modules)　·　[跨端截图](#guide-screenshots)　·　[依赖与回退](docs/dependencies.md)

[Aria](https://github.com/dqsjqian/Aria) · Qt 6 / iOS / Android / Web

[![C++23](https://img.shields.io/badge/C%2B%2B-23-blue.svg)](https://en.cppreference.com/w/cpp/23)
[![源码版本](https://img.shields.io/badge/AriaTools-v1.3.3-green.svg)](https://github.com/dqsjqian/AriaTools/releases)
[![Framework](https://img.shields.io/badge/Aria-v3.5.1-blueviolet.svg)](https://github.com/dqsjqian/Aria)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)

目录职责与模块内分层见 [Workbench 架构说明](Workbench/docs/ARCHITECTURE.md)。

第三方组件保留各自许可，见 [第三方许可与分发说明](THIRD_PARTY_NOTICES.md)。Android 构建会将实际依赖的许可文本与来源清单打包到 APK 的 `assets/licenses/`。

---

## 🎯 这是什么？

**AriaTools**（原 AiTools）是 [Aria](https://github.com/dqsjqian/Aria)（C++23 响应式 MVVM 框架，HTTP 传输层为 Mira）的**旗舰级跨平台示例工程**，也是 Aria 跨平台架构的**最佳实践样板**：

- **一份纯 C++ 核心（Model + ViewModel + Service），四个平台 View 壳**（Qt6 桌面 / iOS UIKit / Android Compose / Web HTTP）
- **插件化模块化**：业务模块各自独立成库（一个模块一个 `wb_module_<name>` 静态库），**热插拔**——新增模块只需加目录，删除模块只需删目录，**不改任何核心文件**，CMake 自动发现
- **模块间零耦合**：模块间通过 EventBus 通信（publish/subscribe），无直接依赖；跨模块事件演示：cart 加商品 → dashboard/chat/notes 三模块同时收到通知
- **逻辑全部下沉**：所有业务逻辑在跨平台层（VM/Model/Service），View 层只做绑定与展示——View 里不允许出现业务计算、状态判断、硬编码文案
- **View 零逻辑由架构保证**：各平台 View 通过统一的注册表机制（QtViewFactory / UIViewFactory / ComposeViewFactory）按模块 id 取页面，模块自注册

> 一句话：**AriaTools 演示「一个 ViewModel 跑四个平台」——ViewModel 一份 C++ 代码，Qt / iOS / Android / Web 各自只写自己的 View 壳。**

## ✨ 核心特性

- 🧩 **静态模块装配** —— `IModule` 契约 + `make_<mod>_module()` 工厂；CMake **自动扫描** `modules/` 目录生成模块列表（`GeneratedModuleList.h`），新增模块只需加目录、删除模块只需删目录，**不改任何核心文件**
- 📦 **一个模块一个库** —— `wb_add_module()` 单行声明；SOURCES（跨平台逻辑）+ QT_SOURCES / IOS_SOURCES / Android 页面（平台 View）按平台条件编译；每个模块可独立编译为静态库
- 🔓 **模块间零耦合** —— 模块间通过 `EventBus` 通信（publish/subscribe），无直接依赖；演示：cart 加商品 → dashboard/chat/notes 三模块同时收到通知
- 🎛 **强类型 MVVM** —— View → ViewModel → Model → Service → 基础设施，依赖注入走 `ServiceHub`/DI Container，无 Service Locator、无全局单例
- 🌍 **国际化** —— 直接使用 `aria::i18n`：ServiceHub 持有显式 `LocaleContext`（XML catalog、`zh-CN` 默认、`common` 公共域），VM 组合 `aria::i18n::TextBindings` 并显式写出模块域名，运行时切语言自动刷新文案
- 🔌 **平台服务注入** —— UI 线程 executor / 工作线程池 / 延时调度器由各平台壳注入 `ServiceHub`，模块经 `ModuleContext` 获取，业务代码零平台依赖
- 🖥 **四平台 View 壳** —— Qt6（桌面）、iOS（UIKit）、Android（Compose side-channel + 原生 View/JniAdapter 双路径）、Web（HTTP/REST/SSE 薄客户端）
- 🧭 **路由呈现方式（presentation）** —— `ctx.navigate<I>(payload, NavOptions)` 经 `aria::app::TypedRouteRegistry` 解析目标、推入 `aria::binding::Navigator`，一次调用指定目标**如何呈现**：`Push`（栈内嵌）/ `Modal`（模态对话框）/ `Window`（独立顶层窗口）；三端 View 各自映射原生呈现（Qt QStackedWidget / QDialog / 顶层窗口，iOS child VC / present VC，Android 内嵌 / Compose Dialog），关闭模态或窗口自动 Pop 栈条目
- 🧩 **拓展点（`aria::app::MountRegistry`）** —— `IModule::contribute` 让一个模块把 UI 挂载到另一个模块声明的槽位（VS Code `contributes.views` / Eclipse extension-point 模式）：`provide(slotId, providerId, factory)` / `resolve(slotId)`；宿主与提供者**零耦合**（宿主只认槽位 id，提供者不知宿主）；`set_enabled` 热切换、无填充物显示占位（优雅降级）；挂载的是提供者**主 VM**（与模块 tab 共享数据，三端交互一致）
- 🧪 **Framework Lab** —— 用一个真实跨端模块展示 `ObservableList` + `FilteredList` + `Selection`、`Property` → `Computed` 派生链和 `GraphInspector` 快照；Qt / UIKit / Compose 共用同一份 C++ ViewModel。

## 🏗 架构分层

```
AriaTools/
├── Workbench/
│   ├── core/                     # ★ 纯 C++，零平台 UI 依赖
│   │   ├── utils/                #   wb_utils    工具函数
│   │   ├── infra/                #   wb_infra    稳定服务（locale/storage/settings/…）+ DI + EventBus
│   │   ├── module_api/           #   wb_module_api 模块契约（IModule/ModuleContext/NavigationEntryVm）
│   │   └── app/                  #   wb_core_app 组装层（AppCore + ModulesManifest）
│   ├── modules/<mod>/            # ★ 业务模块，每个一个静态库
│   │   ├── viewmodels/           #   VM：全部业务逻辑（Property/Computed/Command）
│   │   ├── models/ services/     #   Model / Service
│   │   ├── module/               #   业务入口：IModule 实现 + VM 工厂
│   │   ├── platforms/qt/         #   View 实现 + 独立 ViewEntry（QT_SOURCES）
│   │   ├── platforms/ios/        #   UIKit 实现 + 独立 ViewEntry（IOS_SOURCES）
│   │   ├── platforms/android/    #   Compose Page + 独立 PageEntry
│   │   └── assets/i18n/          #   模块文案
│   └── platform/
│       ├── qt/                   #   Qt 壳（shell + QtViewFactory + UiHelpers）
│       ├── ios/                  #   iOS 壳（shell + UIViewFactory + IosUi）
│       ├── android/              #   Android 工程（Compose + typed JniAdapter lab）
│       └── web/                  #   HTTP/REST/SSE 壳 + 浏览器薄客户端
└── $FORGEDEPS_HOME/build/aria/<target>               # Aria 框架（pinned fetch：scripts/ci/fetch_aria.py）
```

**数据流（JNI side-channel 示意，各平台同构）**：

```
C++ VM（aria::Property）→ on_changed → JNI 回调 → Kotlin StateFlow → Compose 重组
```

<a id="guide-modules"></a>

## 📦 模块清单（17）

| 模块 | 说明 | 演示的 Aria 能力 |
|---|---|---|
| dashboard | 首页概览 | Property / i18n / 拓展点宿主（挂载 cart，可热切换）+ 跨模块导航（模态 / 窗口） |
| notes / calendar / tools | 记事 / 日历 / 小工具 | ObservableList / 表单 |
| settings / sync | 设置 / 同步 | 服务注入 / EventBus |
| tipcalc | 小费计算器 | Computed / Command / reactive::batch |
| unitconvert | 单位换算 | Computed 自动追踪 |
| cart | 购物车 | ObservableList 派生集合 |
| signup | 注册表单 | FormField / FormValidator |
| search | 搜索框 | debounce / 延时调度 |
| login | 模拟登录 | AsyncCommand / executor 注入 |
| chat | 聊天室 | EventBus 跨模块通信（多 VM：Publisher + Subscriber） |
| theme | 主题切换 | Container DI |
| wizard | 注册向导 | 多步表单状态机（3 子 VM + Navigator） |
| frameworklab | 框架能力实验室 | ObservableList + FilteredList + Selection / Property → Computed 派生链 / GraphInspector 快照 |
| echo | 热插拔演示 | 最小化模块模板 |

<a id="guide-screenshots"></a>

## 🖼 跨端截图

AriaTools 基于 Aria 框架 + 各平台原生 View 壳实现，一份 C++ ViewModel 在四个平台跑出下表所示的同源结果：

| 平台 | 截图 | 适配器 |
|---|---|---|
| macOS（Qt6） | ![AriaTools-Mac](docs/marketing/images/AriaTools-Mac.png) | `aria-qt6` |
| iOS / UIKit | ![AriaTools-iOS](docs/marketing/images/AriaTools-iOS.png) | `aria-uikit` |
| Android（Compose side-channel） | ![AriaTools-Android](docs/marketing/images/AriaTools-Android.png) | `aria-jni` |
| Web（HTTP/REST/SSE） | ![AriaTools-Web](docs/marketing/images/AriaTools-Web.png) | `aria-http` |

> **关于 Windows / Linux 截图**：Mac 的壳基于 **Aria（框架技术底座）+ Qt6 Adapter（View 层）** 构建，在 Windows / Linux 上跑出来的程序与 Mac 视觉上完全一致（同一份 Qt 控件 + 同一份 C++ ViewModel），所以不必重复截图。Windows 下还另有 MSVC + Qt6 与 MSYS2 UCRT64 两条工具链可以独立验证。

## 🔌 模块装配与运行时扩展

AriaTools 的模块在构建时静态链接；新增、删除模块通过重新构建生效。运行时支持槽位启停和注册撤销，没有动态库加载或二进制卸载。

**CMake 自动发现**：`Workbench/CMakeLists.txt` 用 `file(GLOB CONFIGURE_DEPENDS)` 扫描 `modules/*/CMakeLists.txt`，在各自构建目录的 `generated/app/` 下生成 `GeneratedModuleList.h`，`ModulesManifest.cpp` 和 Qt/iOS `ViewManifest` 通过宏展开自动注册；Android 由 `ModulePages.kt` 维护 Compose 入口清单。

### 平台 View 目录契约

每个平台都严格分离“页面实现”和“平台注册入口”：

| 平台 | 页面实现 | 注册入口 |
|---|---|---|
| Qt | `<Mod>View.h/.cpp` | `<Mod>ViewEntry.cpp` |
| iOS | `<Mod>View.h/.mm` 或 ViewController | `<Mod>ViewEntry.mm` |
| Android | `<Mod>Page.kt` | `<Mod>PageEntry.kt` |

- `module/<Mod>Module.cpp` 只负责平台无关的业务模块与 VM 工厂。
- `View` / `Page` 只负责 UI、布局和 binding，不引用平台 Factory。
- `ViewEntry` / `PageEntry` 只负责把 builder 注册到平台 Factory，不写 UI。
- 平台入口禁止命名为 `<Mod>Module`，避免与业务 Module 混淆。

### 新增模块

```bash
# 1. 创建模块目录
mkdir -p Workbench/modules/mymod/{module,viewmodels,platforms/{qt,ios,android},assets/i18n}

# 2. 写 CMakeLists.txt
cat > Workbench/modules/mymod/CMakeLists.txt << 'EOF'
wb_add_module(NAME mymod
    SOURCES module/MyModModule.cpp
    QT_SOURCES
        platforms/qt/MyModView.cpp
        platforms/qt/MyModViewEntry.cpp
    IOS_SOURCES
        platforms/ios/MyModView.mm
        platforms/ios/MyModViewEntry.mm
)
EOF

# 3. 写 IModule + VM + 三端 View/Page + 独立 Entry（参考 modules/echo/）
# 4. Qt/iOS 重新构建即可自动发现；Android 另在 ModulePages.kt 加一条入口
# 5. 业务 Module、View/Page、平台 Entry 三层不得合并
```

### 删除模块

```bash
rm -rf Workbench/modules/mymod
# 重新构建——CMake 自动移除，编译不报错
```

### 模块间通信（零耦合）

模块间通过 `EventBus` 通信，无直接依赖：

```cpp
// cart 模块发布事件
bus.publish(wb::shared::events::ItemAddedToCart{"Apple", 3.5, 1});

// dashboard 模块订阅（不知道谁发的）
bus.subscribe<wb::shared::events::ItemAddedToCart>([](const auto& ev) {
    cartBadge.set("Cart: " + std::to_string(ev.qty));
});
```

演示链：cart 加商品 → dashboard 徽章刷新 + chat 系统消息 + notes 自动创建日志。

### 跨模块拓展点（aria::app::MountRegistry）

除了"导航"（把另一个模块的页面推入栈），模块还可以把 UI **挂载**到另一个模块声明的槽位——这是 VS Code `contributes.views` / Eclipse extension-point 模式的 C++ 实现，宿主与提供者零耦合：

```cpp
// 提供者（cart 模块，IModule::contribute 里；句柄交给 AppCore 持有）
handles += ctx.mounts().provide(DashboardSlots::kContent, id(),
    [](ModuleContext& context) {
        return context.views().get("cart");  // 共享主 VM：与 tab 数据一致
    });

// 宿主（dashboard 模块）
if (auto m = ctx.mounts().resolve(DashboardSlots::kContent)) {
    // 渲染 m->provider_id 的 UI（按 ViewFactory），数据来自 m->vm
} else {
    render_placeholder();  // 无填充物 → 占位（优雅降级）
}
```

- **零耦合**：宿主只认识槽位 id（`DashboardSlots::kContent`），提供者不知道谁在消费；删掉提供者模块 → 槽位自动空置，不崩
- **热切换**：`set_enabled(slotId, bool)` 保留提供者 factory 只切换开关——dashboard 的"切换拓展挂载"按钮即演示
- **带参挂载**：`resolve<IMountCartArgs>(slot, CartArgs{...})` 走强类型参数，`resolve<IMountArgs>(slot, json)` 走 JSON；目标 VM 未实现该接口或拒绝参数时不挂载
- **注册即句柄**：同一槽位重复 `provide` 会抛 `std::invalid_argument`，启动事务整体回滚；释放句柄即撤销贡献
- **共享实例**：挂载的是提供者**主 VM**，挂载 UI 与模块 tab 显示/编辑同一份数据；Android side-channel 命令路由因此零改动即可交互
- **与导航正交**：导航 = 推入新页面实例（可返回）；挂载 = 常驻共享面板。dashboard 同时演示两者（挂载 cart + 模态/窗口导航）

## 统一 Python 入口

所有平台只有一个入口 `scripts/build.py`（原 `Workbench/scripts/` 下的平台脚本已合并进来）：

| 命令 | 作用 |
|---|---|
| `build`（默认） | 配置并构建；加 `--test` 运行主机回归 |
| `run` | 构建后启动：Qt（macOS 用 `open` 打开 .app）、Web 服务、iOS 真机（签名后经 devicectl 安装并启动） |
| `probe` | 构建后运行 `--probe` 自检：Qt（离屏）实例化所有模块与 View，Web 校验 HTTP 协议 |
| `open` | 生成 iOS Xcode 工程并打开 |
| `clean` | 删除本次计划的构建目录（Android 同时删除 Gradle 产物），只删构建树 |
| `env` | 输出构建将使用的工具链（MSVC / Xcode / Android SDK·NDK·CMake / ForgeDeps 工作区），缺失时返回非零 |
| `deps` | 只配置，准备共享依赖 SDK |

`--platform qt|web|ios|android` 选择实际存在的壳或原生核心。`--dry-run` 只输出计划，`--offline` 复用缓存。桌面构建加 `--test` 会开启并运行主应用 CTest（含 i18n、模块组装及 Qt 离屏 probe），再分别配置、构建并运行 calendar、cart、dashboard、frameworklab、notes、tools 六个模块的独立 CTest 工程；移动端执行仍需模拟器或真机 runner。构建目录隔离平台、工具链、配置、架构和 iOS SDK，避免 MSVC/MinGW 与设备/模拟器缓存混用；切换配置不会清空旧目录。

- **Android**：构建目录固定为 Gradle 工程读取的 `build/platforms/android`；未给 `--ndk`/`ANDROID_NDK_ROOT` 时，按 `android-dependencies.json` 的 profile 从 `ANDROID_SDK_ROOT`（或 `--android-sdk`）选 NDK，并使用 profile 指定的 SDK CMake/Ninja。构建后把 `libwb_*.a` 收集到 `lib/` 并校验 JSON 头；`--apk` 再在同一 SDK 租约下运行 `android_dependencies.py resolve` 与 `gradlew assembleRelease`（用本机调试密钥签名，可直接安装）。
- **iOS**：Xcode 生成器；`xcode-select` 只指向 Command Line Tools 时临时改用已安装 Xcode 的 `DEVELOPER_DIR`。`--ios-sdk iphoneos` 配合 `--ios-team`（或 `WB_IOS_DEV_TEAM`）开启自动签名；`run` 用 `--ios-device`（或 `WB_IOS_DEVICE`）或第一台已连接真机。
- **Windows**：默认 Visual Studio 生成器自行发现 MSVC；`--generator Ninja` 且未处于开发者命令行时，用 vswhere 与注册表定位 VS、最新 MSVC 和 Windows SDK 并写入 PATH/INCLUDE/LIB，同时合并大小写不同的 PATH、移除 MSYS2 的 INCLUDE/LIB。未指定 `--qt-prefix`/`QT_DIR` 时在标准 Qt 安装目录查找 `msvc2022_64`/`msvc2019_64`。外部 TLS 构建仍需 Perl/NASM；MSYS2 UCRT64 需 make、perl 和 git。

macOS 的 `--arch x86_64` / `--arch arm64` 同时选择应用和模块测试的实际目标架构；Visual Studio 使用 `--generator-platform x64`（或 `ARM64`）。`--cmake-arg=-DNAME[:TYPE]=VALUE` 只补充 CMake 定义，不能覆盖入口已选择的配置、源码或平台。复用 `--build-dir` 时会先检查已有编译器、工具链、架构和依赖路径；冲突需另选目录，原缓存不会删除。

<a id="guide-quick-start"></a>

## 🚀 快速开始

安装构建工具后，注册一个可供所有项目共享的工作区：

```bash
python -m pip install -r requirements-build.txt
python -m forgedeps init /path/to/ForgeDepsWorkspace
python scripts/build.py --test
```

默认从 `dependencies.json` 的已解析锁准备源码和 SDK；构建不自动选择新版本。`FORGEDEPS_HOME` 可覆盖已注册工作区。源码位于工作区 `sources/`，Aria 和第三方产物位于 `build/<name>/<target>/`；应用直接链接此处，每个目标只保留当前产物。版本、编译器、ABI、源码或配方变化会触发显式构建替换，失败保留旧产物。

本工程使用 Aria 3.5.1 的 `aria::i18n` 与 `aria::app`，由 ForgeRecipes 0.2.0 配置 SDK；构建工具固定在 `requirements-build.txt`，Aria 源码版本与 revision 固定在 `dependencies.json`。

`--aria-root /path/to/Aria`（CMake 的 `ARIA_DIR`，Tutorial 为 `ARIA_ROOT`）提供可编辑源码；其内容仍被哈希并编译进共享 SDK，不再嵌入应用子目录。Qt、NDK 和 Apple SDK 由用户安装，实际工具链与 Qt 内容进入产物身份。更新版本使用 `scripts/ci/update_dependencies.py`，审查并提交锁文件。

Python 入口持有配置、编译、测试和部署所需的消费锁。手工命令使用 `python -m forgedeps.build_kit.session --configure -- cmake -S ... -B ...`，后续构建/测试使用 `python -m forgedeps.build_kit.session --build-dir <build> -- <command>`。离线构建要求已准备对应源码、归档和工具链；不兼容或被改动的产物会失败。

`fetch_aria.py` 只用于单独准备共享源码；本地镜像开发 checkout 使用 `--source <repo> --destination <path>`。默认应用构建不需要先运行此命令。


### Qt 桌面（macOS / Linux / Windows）

```bash
python scripts/build.py --platform qt                 # configure + build（Release；macOS 自动用 Homebrew Qt）
python scripts/build.py run --platform qt             # 构建后直接启动
python scripts/build.py probe --platform qt           # 构建 + 校验所有模块与 Qt View
python scripts/build.py --platform qt --quick-test    # 本地：运行主工程回归，不重复构建六个独立模块工程
python scripts/build.py --platform qt --test          # 完整：主工程回归 + 六个独立模块工程测试
python scripts/build.py --platform qt --config Debug  # Debug（独立构建目录）
```

Windows 默认 MSVC + Visual Studio 生成器，Qt 取 `--qt-prefix`、`QT_DIR` 或标准 Qt 安装目录；`--generator Ninja` 会自动准备 MSVC 环境，`--generator "Visual Studio 18 2026" --generator-platform x64` 显式选 VS；MSYS2 用 `--toolchain mingw`。

### iOS（需 Xcode）

```bash
python scripts/build.py open --platform ios           # 生成 Xcode 工程并打开
python scripts/build.py --platform ios                # 构建模拟器（免签）
python scripts/build.py run --platform ios --ios-sdk iphoneos --ios-team YOUR_TEAM_ID  # 真机签名、安装并启动
```

### Android（使用锁定的工具链 profile）

先按 [Android 依赖说明](docs/android-dependencies.md) 安装所选 profile 的 SDK/NDK/CMake 与 JDK；当前 profile 使用 NDK r30、compile SDK 37.1 和 JDK 17。入口从 `android-dependencies.json` 读取具体工具链版本，原生核心与 APK 必须使用一致的选择。

```bash
python scripts/build.py --platform android            # 仅核心静态库 → build/platforms/android/
python scripts/build.py --platform android --apk      # 核心 + Gradle 打包 APK
python scripts/build.py clean --platform android      # 清理原生与 Gradle 产物
```

### Web

Web 壳不依赖 Qt，各桌面系统命令相同：

```bash
python scripts/build.py --platform web                # 构建 C++ HTTP 壳
python scripts/build.py run --platform web            # 启动 http://127.0.0.1:19090
python scripts/build.py probe --platform web          # 实测 /aria/health + /aria/views
```

Web 壳直接复用 C++ `TipCalcVm`：浏览器输入通过 HTTP worker 回到 graph thread，再写入 `Property`；派生结果从 `Computed` 经 `BindingEngine` 返回 REST/SSE。

## 🛠 技术栈

| 领域 | 技术 |
|---|---|
| 语言 | C++23 |
| 框架 | [Aria](https://github.com/dqsjqian/Aria)（pinned fetch，C++23 MVVM） |
| 桌面 | Qt6（macOS / Windows / Linux） |
| iOS | UIKit（Xcode 工程） |
| Android | Kotlin + Jetpack Compose side-channel；Android View + typed JniAdapter lab |
| Web | Aria HTTP adapter（REST/SSE）+ 浏览器薄客户端 |
| 构建 | CMake + Gradle + Xcode |

## 📜 License

MIT © dqsjqian
