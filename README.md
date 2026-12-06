# AuroraCraft

一个用 **Rust 重写的 Minecraft 26.3 原生客户端内核** + **Android 启动器**。
界面按 [ZalithLauncher2](https://github.com/ZalithLauncher/ZalithLauncher2/) 的 7:3 双栏布局复刻：左侧版本卡片区，右侧人物 / 账号 / 版本 / 启动操作面板。

> 这不是 Mojang 官方产品，与 Mojang / Microsoft 无关，仅用于技术研究与学习。
> 仓库内不包含任何 Minecraft 游戏资源或 Mojang 代码。

## 现在能做什么

- **原生渲染**：Rust + EGL + OpenGL ES 3.2，GLSL ES 320 着色器，程序化 16×16 材质数组（无贴图资源）。
- **多核世界流式加载**：N-1 个工作线程负责地形生成与网格构建，渲染线程只做上传与绘制；不再“一核有难，多核围观”。
- **体素世界**：16×16×128 区块、起伏地形、海洋/沙滩/雪线、树木、洞穴碎石，逐顶点 AO 与方向光。
- **可玩的第一人称**：重力、跳跃、游泳、AABB 碰撞、摇杆移动 + 拖拽视角 + 跳跃键。
- **内存预算**：设置里 512–8192 MB 可调，内核按预算淘汰最远区块并实时统计占用。
- **启动器**：版本卡片、操作面板、模组扫描、JDK 25 检测、渲染距离 / 帧率 / VSync 设置。
- **两种 ABI**：`arm64-v8a` 与 `x86_64` 分开打包，安装包内只含对应 ABI 的 `.so`。

## 必须说清楚的能力边界

| 项目 | 状态 |
| --- | --- |
| 原生 Rust 客户端内核（渲染/世界/物理） | ✅ 已实现 |
| OpenGL ES 3.2 + 多线程区块管线 | ✅ 已实现 |
| 内存分配可调 + 实时统计 | ✅ 已实现 |
| Fabric 模组 **元数据** 读取（`fabric.mod.json`、依赖、版本约束） | ✅ 已实现 |
| Fabric **Java 模组字节码执行** | ❌ 未实现，需要 JVM |
| 完整复刻 Minecraft 26.3 全部内容（生物/红石/维度/网络） | ❌ 当前是内核与可玩原型，不是 1:1 复刻 |

Fabric 生态的模组是 JVM 字节码，Rust 端没有 JVM 就无法执行。本项目选择**不伪装**：

- 启动器会真实解析 `fabric.mod.json`，展示 id / 版本 / 依赖，并校验 `depends.minecraft`；
- 内核提供原生扩展 API（方块注册、事件总线），后续可做 Fabric 适配桥；
- 若要走完整 Java 模组，需要 64 位 JDK 25 的 Java 运行时桥（设置页已做检测与入口）。

这也是为什么安装包不内置 JRE/JDK：Android 上没有可用的 JDK 25 运行时，硬塞一个 200MB 的“假 JRE”只会让启动变慢且无法执行模组。

## 安装

从 [Releases](../../releases) 下载对应 ABI：

- 绝大多数手机 / 平板：`AuroraCraft_release_V0.1.0_arm64-v8a.apk`
- 模拟器 / x86 平板：`AuroraCraft_release_V0.1.0_x86_64.apk`

要求：Android 8.0+（API 26），支持 OpenGL ES 3.2。

## 构建

```bash
export ANDROID_HOME=/path/to/android-sdk       # 需要 platform 35 + build-tools 35.0.0
export ANDROID_NDK_HOME=/path/to/ndk           # 需要 NDK r26+
export JAVA_HOME=/path/to/jdk-25

./scripts/build.sh debug     # -> dist/debug/AuroraCraft_debug_V0.1.0_<abi>.apk
./scripts/build.sh release   # -> dist/release/AuroraCraft_release_V0.1.0_<abi>.apk
```

构建脚本不使用 Gradle：`aapt2 → javac → d8 → zipalign → apksigner`，全程可复现。
Release 签名默认写到 `/workspace/AuroraCraft-signing/`（仓库外），**不会**进入 Git。

## 目录结构

```
app/                       Android 壳（纯 framework，无 AndroidX）
  src/com/auroracraft/launcher/
    MainActivity.java      ZL2 风格 7:3 双栏主页 / 模组 / 设置
    GameActivity.java      全屏 SurfaceView + HUD + 摇杆
    ui/                    自绘组件（卡片、滑块、开关、图标、摇杆、背景）
    core/                  JNI 桥、Prefs、Fabric 元数据扫描
core/                      Rust cdylib
  src/engine.rs            EGL/GLES 3.2 渲染循环、区块流、物理、内存预算
  src/world.rs             地形生成 + 网格 + AO
  src/atlas.rs             程序化材质
  src/pool.rs              工作线程池
docs/ARCHITECTURE.md       线程模型、JNI 约定、渲染管线
scripts/build.sh           无 Gradle 构建
```

## 致谢

- 界面布局参考 [ZalithLauncher2](https://github.com/ZalithLauncher/ZalithLauncher2/)（GPL-3.0），本仓库为独立实现，未复制其 Kotlin/Compose 代码。
- 渲染依赖 [glow](https://github.com/grovesNL/glow) 与 [khronos-egl](https://github.com/timothee-haudebourg/khronos-egl)。

## 许可证

GPL-3.0，见 [LICENSE](LICENSE)。
