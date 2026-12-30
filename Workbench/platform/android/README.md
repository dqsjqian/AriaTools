# platform/android —— Android (JNI) 端

## 定位
复用 `core/`（纯 C++，经 NDK 交叉编译为静态库），View 层用原生
Kotlin/Compose，通过 JNI side-channel 把 `Property`/`Command` 桥接到
Android。与 iOS/Qt 完全对称：一份 core，换一套 View + 适配器。

## 结构
```
platform/android/
├── jni/                     # C++ 桥：AndroidShell + jni_bridge（复用 core/）
│   ├── AndroidShell.h/cpp   # 持 AppCore，暴露模块元数据 + 激活
│   └── jni_bridge.cpp       # JNI_OnLoad + 属性订阅 → Kotlin 回调
├── app/                     # Gradle app module（Kotlin + Compose + JNI）
│   ├── build.gradle.kts
│   └── src/main/
│       ├── cpp/CMakeLists.txt   # externalNativeBuild：aria_jni.so 链接 core 静态库
│       ├── java/com/dqsjqian/ariatools/
│       │   ├── MainActivity.kt  # assets/i18n → filesDir + 建 shell
│       │   ├── JniBridge.kt     # 静态回调 + native 声明
│       │   ├── AppViewModel.kt  # StateFlow 壳
│       │   └── AppRoot.kt       # Compose 导航 + 页面
│       └── AndroidManifest.xml
├── settings.gradle.kts / build.gradle.kts / gradle.properties / gradlew
└── README.md
```

## 生成方式
在仓库根目录运行统一入口 `scripts/build.py`，驱动 NDK + Gradle：
```
python scripts/build.py --platform android         # 阶段1：NDK 交叉编译 core 静态库 → build/platforms/android/
python scripts/build.py --platform android --apk   # 阶段1 + 阶段2：Gradle assembleRelease 出 APK
python scripts/build.py clean --platform android   # 清原生与 Gradle 构建产物
python scripts/build.py env --platform android     # 查看将使用的 SDK / NDK / CMake
```

阶段 1 用 profile 指定的 SDK CMake 与 Ninja 配置并编译，等价于（`--dry-run` 可打印实际命令）：
```
"$ANDROID_SDK_ROOT/cmake/3.22.1/bin/cmake" -S Workbench -B build/platforms/android -G Ninja \
      -DWORKBENCH_TARGET_ANDROID=ON -DWORKBENCH_TARGET_QT=OFF \
      -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 \
      -DCMAKE_TOOLCHAIN_FILE="$ANDROID_SDK_ROOT/ndk/30.0.16248370/build/cmake/android.toolchain.cmake"
```
随后把 `libwb_*.a` 收集到 `build/platforms/android/lib/` 并校验 `include/nlohmann/json.hpp` 已暂存；
i18n 资源在 `build/platforms/android/i18n/`，Aria 静态库由 `aria-sdk.txt` 指向的共享 SDK 提供。
`--apk` 在同一 SDK 读租约下运行 `scripts/ci/android_dependencies.py resolve` 与
`gradlew assembleRelease -PwbNativeRoot=<仓库根>`；JNI 工程会拒绝租约之外的直接打包。
APK 位于 `app/build/outputs/apk/release/app-release.apk`，用本机调试密钥签名，可直接安装；分发前请换成自己的密钥。
NDK 取 `--ndk` / `ANDROID_NDK_ROOT`，未设置时取 profile 版本；SDK 取 `--android-sdk` /
`ANDROID_SDK_ROOT` / `ANDROID_HOME`，再回退到各系统的默认安装目录。

## 架构（JNI side-channel，同 Aria demo5）
```
C++ AppCore / VM（aria::Property）→ on_changed →
JNI 回调（JniBridge.onPropertyChanged）→ Kotlin StateFlow → Compose 重组
```
业务逻辑全在 C++；Kotlin 只做 StateFlow 薄壳。

当前 side-channel 以模块 ID 共用一份属性表，写入与命令路由到主模块 VM；同一模块同时出现在主页面、挂载区和导航弹窗时，尚未隔离各 VM 实例。因此弹窗展示及编辑的属性不保证对应导航参数创建的实例，实例隔离需要由 Android 桥接层补齐。

## 桥接入口
- Compose 页面由 [ModulePages.kt](app/src/main/java/com/dqsjqian/ariatools/ui/ModulePages.kt) 注册；各模块在 `Workbench/modules/<module>/platforms/android/` 提供页面与 JNI 绑定。
- [JniBridge.kt](app/src/main/java/com/dqsjqian/ariatools/JniBridge.kt) 的 `postToMain` 通过主线程 Handler 驱动原生任务队列。
- `ViewBindingLabActivity` 另行验证 View-backed `JniAdapter` 绑定路径。

## 依赖
- Android NDK r30 (30.0.16248370)、SDK CMake 3.22.1 + Ninja
- Gradle、AGP、Kotlin、Compose 与 SDK 版本以 [android-dependencies.json](android-dependencies.json) 的已验证 profile 为准；wrapper 使用其中锁定的 Gradle。