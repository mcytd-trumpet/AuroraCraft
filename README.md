# AuroraCraft

一个从零重写的 Android 端 Minecraft 客户端骨架：**世界、网格、皮肤、网络全部是 C**，Java 只保留窗口、原生 UI 和输入转发。

> 目标不是"再套一层启动器"，而是把渲染与协议做进一个没有 GC、没有第三方运行时依赖的原生核心里。

| 项目 | 现状 |
| --- | --- |
| 原生渲染核心 | ✅ OpenGL ES 3.0，C11，单文件图集，区块网格 + AO + 雾 + 昼夜天空 |
| 区块世界 | ✅ 16×96×16 区块、程序化地形、树木、水面、逐面剔除、视锥裁剪 |
| 玩家与物理 | ✅ AABB 碰撞、重力、跳跃、游泳下沉、飞行、第三人称 |
| 皮肤 | ✅ 64×64 皮肤模型（头/身/双臂/双腿 6 部件），本地 PNG 解码（zlib），LittleSkin 拉取 |
| 服务器连接 | ✅ 真实 TCP：Server List Ping（MOTD/在线人数/延迟）+ 离线登录握手（至 Login Success） |
| Android UI | ✅ 主题/动画/深色浅色来自 ShizukuPlus 资源体系，非原生自绘 |
| 世界同步（Play 状态） | ⛔ 下一阶段（见 `docs/ROADMAP.md`） |

APK 约 **400 KB**（含 909 张方块图集与 UI 图集），无 Gradle、无 AndroidX、无 Kotlin 运行时。

## 为什么用 C

* **零 GC**：帧循环里没有任何 Java 对象分配，唯一一次 JNI 调用是 `nativeFrame(dt)`。
* **可预测的内存**：每个区块网格是普通 `malloc` 出来的顶点数组，进 VBO 后立即释放；渲染距离 4 区块时常驻显存约 13 MB。
* **启动即渲染**：不经过 View 树合成，天空/地形/HUD 一次提交完。

## 目录

```
app/jni/            C 渲染核心（CMake）
  src/gfx.c         图集加载、着色器、GL 程序
  src/world.c       方块表、地形生成、区块网格、视锥裁剪
  src/player.c      AABB 物理、相机
  src/skin.c        64×64 皮肤模型、PNG 解码（zlib）
  src/hud.c         2D 精灵批处理、字体、虚拟摇杆
  src/net.c         VarInt、握手、状态查询、离线登录、zlib 分帧
  src/engine.c      JNI 边界与帧循环
app/src/            Java 外壳（原生 UI，无 AndroidX）
app/res/            主题/动画/图标/布局
assets/             图集二进制（font.bin、default_skin.bin 随仓库）
ui/shizuku/         从 ShizukuPlus 提取的完整 UI 参考资源（Apache-2.0）
tools/              build_assets.py（真实贴图）、make_placeholder_atlas.py（占位图集）、make_icons.py
scripts/build.sh    aapt2 → javac → d8 → zipalign → apksigner
```

## 构建

需要 Android SDK（platform 35、build-tools 34）与 NDK r27。

```bash
export ANDROID_SDK_ROOT=/opt/android-sdk
export ANDROID_NDK_ROOT=$ANDROID_SDK_ROOT/ndk/android-ndk-r27c

# 1. 贴图：把客户端素材包放到 assets_raw/，生成 atlas.bin / ui.bin / font.bin
python3 tools/build_assets.py assets_raw

# 2. 编译原生核心 + 打包签名
scripts/build.sh                 # 默认 arm64-v8a
scripts/build.sh arm64-v8a x86_64
```

**关于贴图**：仓库不附带 Mojang 美术资源。`assets/atlas.bin` 与 `assets/ui.bin` 由 `tools/build_assets.py`
在你自己的客户端素材上生成；没有素材时运行 `tools/make_placeholder_atlas.py` 会生成一套自带配色的
占位图集，保证空仓库也能编译运行（方块是纯色格子）。

## 已验证 / 未验证

已验证（本机实际执行）：

* `scripts/build.sh` 全流程通过，产出已签名 APK；`aapt2 dump badging` 确认 minSdk 24 / target 35。
* 原生库 arm64-v8a（368 KB）与 armeabi-v7a（279 KB）均零警告编译。
* 世界逻辑在主机端跑了真实用例：25 个区块 → 173,844 个顶点；落地精确停在方块表面；撞墙停在 0.30 边界；跳跃高度 1.31 格。
* 协议层对真实服务器实测：Hypixel 返回 26,662 在线 / 200,000 上限，CubeCraft 返回 1,136/5,000，
  MOTD 正确解析；离线登录包被服务端正确解析并回包（CubeCraft 返回 "Hey there!" 断开原因）。

未验证：**没有在真机/模拟器上跑过**（沙箱无 KVM，无法启动 Android 模拟器）。GL 画面、触摸手感、
主题切换的实际观感需要装到设备上确认。详见 `docs/VERIFICATION.md`。

## 设计文档

* [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) — 模块划分、帧管线、坐标系、内存预算
* [`docs/UI-SOURCE.md`](docs/UI-SOURCE.md) — ShizukuPlus UI 的提取范围与改动
* [`docs/ROADMAP.md`](docs/ROADMAP.md) — 从骨架到可玩客户端的路径
* [`docs/VERIFICATION.md`](docs/VERIFICATION.md) — 实测命令与输出

## 许可

GPL-3.0（沿用本仓库原有许可）。`ui/shizuku/` 下的资源来自 [ShizukuPlus](https://github.com/thejaustin/ShizukuPlus)，
Apache-2.0，与 GPL-3.0 兼容，详见 `docs/UI-SOURCE.md`。
