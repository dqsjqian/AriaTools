# Workbench 架构说明

跨平台工作台，基于 [Aria](https://github.com/dqsjqian/Aria) C++23 MVVM 框架。
核心理念：**一份 C++ 核心（Model + ViewModel + Service），多套平台 View 壳**。

## 目录与职责

```text
AriaTools/
├── Workbench/
│   ├── core/
│   │   ├── app/               AppCore、模块装配与导航
│   │   ├── infra/             locale、存储、设置、同步等服务接口与实现
│   │   ├── module_api/        模块契约、上下文与跨模块能力（header-only）
│   │   └── utils/             平台无关工具函数
│   ├── modules/<module>/      每模块的 Model、Service、VM、View 与测试
│   ├── platform/              Qt、UIKit、Android、Web 入口与平台壳
│   └── cmake/                 模块注册与独立测试构建 helper
├── scripts/build.py           唯一构建入口：各平台 build/run/probe/open/clean/env
├── scripts/ci/                固定版本依赖获取与安全回归
├── docs/marketing/            有日期的发布介绍与配图
└── build/                     Git 忽略的构建目录（Aria 与第三方 SDK 在 ForgeDeps 工作区）
```

## 装配与平台边界

`core/` 的业务接口和 VM 不直接操作平台控件。`wb_core_app` 装配模块，
模块 CMake 根据目标平台选择 Qt / UIKit 等 View 源文件；平台壳负责
适配器、UI 调度和 BindingEngine。Android 的 Compose 入口由
`ModulePages.kt` 显式注册，Web 壳提供 HTTP / REST / SSE 访问。

Qt / UIKit 模块由 CMake 扫描 `modules/*/CMakeLists.txt` 生成的
`<build>/generated/app/GeneratedModuleList.h` 注册；增加模块时同时提供相应平台 View 入口。
每个构建目录持有自己的生成文件，不修改源码目录。

## 数据与服务实现

数据根目录默认是 `~/WorkbenchData`。Notes 使用 Markdown 文件持久化，
Apple 平台提供原生加解密；设置、同步、密钥和 HTTP 的默认实现中仍有
内存或 Stub 服务。远端仓库与凭据由用户在运行时配置，同步与安全存储
接口不等于已经接入真实 Git 同步或系统密钥链。
具体装配以 `core/infra/ServiceHub.cpp` 和 `ServiceFactories.h` 为准。

## 模块内 MVVM 分层

Workbench 采用以**模块级共享 Model**为状态中心的强类型 MVVM：

```text
Platform View
    ↓ Binding / Command
ViewModel
    ↓ 强类型调用与状态订阅
Module Model
    ↓
Module Service Interface
    ↓
Service Implementation
    ↓
Core Infrastructure
    ↓
文件系统 / 网络 / DB / Git / 系统 API
```

职责和依赖规则：

- **View** 只负责平台控件与绑定，不调用 Model、Service 或基础设施。
- **ViewModel** 只维护页面展示/交互状态，将用户操作转给 Module Model；VM 之间不直接互调。
- **Module Model** 是模块唯一业务状态源，封装业务操作、协调 Service，并供模块内多个 VM 共享。
- **Module Service** 提供数据访问边界，隐藏文件格式、网络协议、缓存和数据库细节。
- **Core Infrastructure** 提供不含业务语义的稳定能力，如存储、网络、加密、密钥和 Git。
- 纯数据类型使用 `Note`、`NoteId` 等命名，不使用 `NoteModel`，避免与 MVVM Model 混淆。
- Model/Service 由 Module 创建并通过构造函数注入；它们可以在模块作用域内唯一，但不得实现为静态全局 Singleton。
- 每个模块的静态资源归入 `assets/`：文案位于 `assets/i18n/`，模块图标位于 `assets/icons/`；只创建实际需要的资源目录。
- 全模块共享资源位于 `modules/_shared/assets/`，源码目录不再重复增加 `common/`；构建时映射为运行时 `common` 命名空间。
- 同模块多 VM 通过共享 Model 协作；跨模块事实通知使用 EventBus，跨模块能力使用显式接口。
- 默认不增加 Domain、ApplicationService、Repository 或 BizModel 空转层；复杂编排真实出现后再从 Model 抽取 UseCase/Policy。
- 使用强类型方法、结果和事件，不采用 Service Locator 或 `Variant + 数字 ID` 作为常规业务接口。

以 Notes 为例：

```text
NotesView → NotesVm → NotesModel → INotesService
                                   ↓
                         MarkdownNotesService
                                   ↓
                            IStorageService
```

生命周期由应用装配树明确持有：

```text
AppCore
  └── NotesModule
        ├── MarkdownNotesService（模块作用域实例）
        ├── NotesModel（模块作用域共享实例）
        └── Notes VM（共享 NotesModel）
```

## 模块与构建

当前模块列表、平台依赖和完整构建命令统一维护在[仓库 README](../../README.md)。
所有平台只用 `scripts/build.py` 一个入口（原 `Workbench/scripts/` 的平台脚本已并入），
构建产物进入根目录的 `build/`：桌面与 iOS 按平台、工具链、配置、架构分目录放在
`build/unified/`，Android 原生核心固定在 Gradle 工程读取的 `build/platforms/android/`。
Aria 与第三方 SDK 由入口按依赖锁准备在 ForgeDeps 工作区，无需先单独获取。

## Aria 提供的通用能力

本工程通过 ForgeRecipes 0.1.10 配置 Aria 3.4.0 的可选组件。正式版本与源码
revision 固定在依赖锁中；显式本地 Aria 源码覆盖仍可用于开发验证。
Workbench 直接使用 Aria 的类型，不再包一层同名外观（原 `BaseVm`、`wb::i18n`、
`NavigatorHost`、`MountRegistry`/`ModuleRegistry` 包装均已删除）。

`aria::i18n` 拥有 XML 解析与缓存、语言与资源修订信号、fallback 查询和
`TextBindings`。`wb::infra::make_locale` 只写 Workbench 的策略：`zh-CN` 默认语言、
`common` 公共域、DomainFirst 查询顺序（模块当前语言 → 模块默认语言 → common 当前语言
→ common 默认语言）。ServiceHub 在容器里注册这个 `LocaleContext`，经
`ModuleContext::i18n_context()` 注入每个 VM；没有进程级 backend 指针。

VM 直接继承 `aria::binding::ViewModel`，组合一个 `aria::i18n::TextBindings texts_`：
它声明在最后、最先析构，域名显式写模块目录名（如 `"notes"`），不再由源文件路径推导。
`texts_.text(prop, key)` 绑定静态文案；需要随语言重建的逻辑写成
`texts_.localize([this] { aria::reactive::untracked([this] { ... }); })`，
`untracked` 保证只有语言或资源变化才重跑，回调里读到的其他响应式值不会触发它。
View 需要即时翻译时调用 VM 暴露的 `i18n().tr(domain, key)`。后台操作先回到
UI executor，再翻译完成消息。

`aria::app` 拥有 `ModuleRegistry` 的标识与排序、`ViewModelProvider`
的主 VM 缓存与新实例工厂、单提供者 `MountRegistry`、`TypedRouteRegistry`、
可撤销 `ExtensionRegistry` 和 `ModuleLifecycle`。`ModuleContext` 直接持有
`aria::binding::Navigator`、`routes()`、`mounts()` 和 `views()`（最后声明，缓存的主 VM
先于槽位和路由析构）；它唯一的 Workbench 补充是 `navigate<I>(payload, NavOptions)`：
解析 typed 路由后把结果包成 `NavigationEntryVm` 推入导航栈，`Push/Modal/Window`
呈现元数据仍属于应用。

AppCore 用 `aria::app::ModuleLifecycle` 分四步事务装配：注册清单模块 → 注册页面工厂
（`views().add`）→ 各模块 `IModule::contribute(ctx, handles)` 提交路由与槽位 → 用
`views().get` 生成主 VM。任何一步失败都逆序撤销前面的步骤，可修复资源后重试；退出时
逆序释放。`IModule` 是工作台页面贡献契约，框架模块不必有页面。JSON 负载
（`INavigationTarget`、`IMountArgs`）、导航标题与平台控件属于应用。平台 ViewFactory
复用通用注册表，但 QWidget / UIViewController builder 留在平台支持层。根控件/控制器
持有 View 包装，销毁时释放其订阅，避免槽位撤销通知访问已销毁页面。

注册句柄由装配层持有；丢弃句柄或显式撤销会移除后续解析能力。已经交付的 VM
按共享所有权继续存活，不表示二进制卸载。重复模块、路由或槽位注册直接抛出
`std::invalid_argument`，启动事务随之整体回滚；替换路由需先 `routes().remove<I>()`，
旧句柄之后释放也不会误删新注册。`resolve<I>` 返回的 VM 必须实现指定接口并接受负载，
否则解析失败；不带负载的 `resolve(slot)` 直接挂载。槽位 enable/remove 变更会通知
宿主，Dashboard 无需手工同步其他调用者的变更。

## 迁移回归

配置 `-DWORKBENCH_BUILD_TESTS=ON` 可在同一生产构建中运行六个业务模块测试，
以及 i18n 策略与 application 集成测试。Aria 自身的测试已覆盖通用的 catalog、
locale 与注册表行为；这里的 i18n 测试只验证 `make_locale` 的 Workbench 策略
（默认语言、common 回退、`[domain/key]` 缺失标记、不搜索其他域、DomainFirst 顺序、
显式语言查询）和 VM 组合 `TextBindings` 的刷新与析构释放。application 测试遍历真实
XML，覆盖启动回滚与重试、主 VM 共享、槽位变更和异步文案；dashboard 测试覆盖 typed /
JSON 导航、重复贡献被拒、带参挂载和释放句柄后槽位撤销。
`workbench --probe` 创建临时数据目录后实例化所有 Qt 页面；测试与 probe 不写个人
`~/WorkbenchData`。桌面 `scripts/build.py --test` 自动打开主应用测试并执行 CTest，
再保留六个独立模块工程的配置、构建和测试；移动端不使用主机 CTest。