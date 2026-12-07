# 验证记录

沙箱：Ubuntu 22.04 / x86_64，Android SDK platform 35 + build-tools 34.0.0 + NDK r27c（clang 18）。
**没有 KVM，无法启动 Android 模拟器**，所以下面是"能编、能算、能连"的证据，不含真机截图。

## 1. 原生核心编译

```
$ cmake --build build/arm64 -j5
$ ls -l build/arm64/libaurora.so
-rwxr-xr-x 368K libaurora.so          # arm64-v8a
-rwxr-xr-x 279K libaurora.so          # armeabi-v7a
```

零 error、零 warning（`-Wall -Wextra`）。

## 2. APK 打包

```
$ scripts/build.sh
==> resources (aapt2)
==> java
==> dex (d8)
==> package
==> sign
Signer #1 certificate DN: CN=AuroraCraft, OU=Dev, O=Aurora, L=CN, ST=CN, C=CN
APK: AuroraCraft-0.1.0-debug.apk (400K)
package: name='com.auroracraft' versionCode='100' versionName='0.1.0'
sdkVersion:'24'  targetSdkVersion:'35'
uses-permission: name='android.permission.INTERNET'
application-label:'AuroraCraft'
```

APK 内确认包含：`classes.dex`(35 KB)、`lib/arm64-v8a/libaurora.so`(367 KB)、
`assets/atlas.bin`(1.0 MB, 909 tiles)、`assets/ui.bin`(258 KB)、`assets/font.bin`(65 KB)、
`assets/default_skin.bin`(16 KB)、全部 `res/anim/*`。

JNI 导出符号核对：

```
$ llvm-nm -D --defined-only libaurora.so | grep Java_
T Java_com_auroracraft_core_NativeBridge_nativeFrame
T Java_com_auroracraft_core_NativeBridge_nativeInit
T Java_com_auroracraft_core_NativeBridge_nativeLogin
T Java_com_auroracraft_core_NativeBridge_nativePing
... (17 个方法全部存在)
```

## 3. 世界 / 物理（主机端跑真实代码）

用 GL 桩函数把 `world.c`、`player.c` 编到 Linux 上直接跑：

```
$ ./test_world
blocks: grass top=0 side=0, water solid=0, leaves transparent=1
chunks ready=25/25, total verts=173844 (4074.5 KB of vertex data)
surface at (3,5) = y26, solid just below=1, air above=0
projected point in front: ndc=(0.00, 0.00, 0.98, 5.00)   # 相机矩阵正确，点在屏幕中心
```

```
$ ./test_physics
surface y=37 (ground top = y38)
fall test: y=38.000 on_ground=1 (expect 38.0)     # 从 12 格高度落下，精确停在方块表面
wall test: z 2.50 -> 4.70 (must stay < 4.7)       # 撞 3 格高的墙，停在 0.30 半宽处，未穿透
jump test: peak 39.31 (expect ~39.2)              # 跳跃 1.31 格，符合 8.6²/(2×30)=1.23 的量级
```

## 4. 协议层对真实服务器

同一份 `net.c` 编成主机程序，直接连公网服务器：

```
$ ./nettest mc.hypixel.net 25565
== ping mc.hypixel.net:25565
  ok motd=Hypixel Network [1.8/26.3]  HOLIDAY SALE - SB TRIAL OF SCORPIUS
     online=26808/200000 version=Requires MC 1.8 / 1.21 latency=0ms
== login offline as Aurora
  result=0 msg=connection closed by server        # 在线模式服务器拒绝离线登录，符合预期

$ ./nettest play.cubecraft.net 25565
== ping play.cubecraft.net:25565
  ok motd=⏴ online=1136/5000 version=CubeCraft
== login offline as Aurora
  result=0 msg=服务器拒绝: Hey there!             # 服务端解析了我们的 Login Start 并回了 Disconnect reason
```

结论：握手包、VarInt 编码、JSON 状态解析、Login Start（name + UUID）、Disconnect 解析都是对的。
`latency=0ms` 是因为主机测试里 `aurora_now()` 被替换成桩函数，设备上走 `clock_gettime`。

## 5. 皮肤接口

```
$ curl -s -o skin.png https://littleskin.cn/skin/Notch.png
$ file skin.png   → PNG 64x64 RGBA      # 接口可用，正好是客户端要的尺寸
$ curl ... /skin/Steve.png → 64x32      # 旧版皮肤，SkinStore.normalize() 会补成 64x64
```

## 6. 没有验证的部分

| 项 | 原因 |
| --- | --- |
| 画面是否真的正确显示 | 无模拟器/真机 |
| EGLConfig(8,8,8,8,24,0) 在各类 GPU 上的兼容性 | 同上 |
| 触摸手感、摇杆死区 | 同上 |
| 主题切换的实际观感 | 同上（资源链接期已通过 aapt2 校验） |
| 在 1.21 服务端完整进入 Play 状态 | 未实现（见 ROADMAP P1） |

装到设备上的第一件事建议：`adb logcat -s AuroraCore` 看 `engine ready` 与 `atlas ... entries` 两行日志。

## 7. 首轮真机反馈：启动即崩（0.1.0 → 0.1.1）

真机日志：

```
InflateException: Binary XML file line #104 in layout/activity_main:
  You must supply a layout_width attribute.
```

根因不是机型兼容，是**布局写错了**：`activity_main` 里第 104 行起的 `<TextView>` 只写了
`style="@style/AuroraBody"`，而当时的 `AuroraBody` / `AuroraLabel` / `AuroraSectionTitle`
三个文本样式**没有定义 layout_width / layout_height**（`AuroraCard`、`AuroraInput`、
`AuroraButton*` 里是定义了的，所以只有文本类 View 触发）。`LayoutParams` 读不到宽度时
直接抛 `UnsupportedOperationException`，Activity 在 `setContentView` 阶段就挂了。

静态检查为什么漏了：aapt2 的 link 阶段只校验资源引用，不校验 View 的布局参数；
`javac` 更不可能知道。唯一能发现它的环节是"真正 inflate 一次"，而当时没有设备也没有模拟器。

修复与防复发：

1. 所有 `layout_*` 参数从 style 里移出，**逐条写进标签**（共 87 条），style 只保留视觉属性。
   这样无论 `Theme.obtainStyledAttributes` 对 `style` 的解析行为如何，`LayoutParams`
   都能直接读到。
2. 新增 `tools/check_layout.py`，构建前强制运行，检查：
   - 每个 View 必须有显式 `layout_width` / `layout_height`（或由 style 提供）
   - `layout_weight` 的父节点必须是 LinearLayout
   - `@drawable/@string/@style/@anim/@color/@layout` 引用是否都能解析
   - 同一文件内 id 是否重复
3. `build.sh` 里 `javac ... | grep -v Note || true` 会吞掉编译错误，改为先落日志再判退出码。

验证方式（没有设备时能做到的最硬的一层）：反查**编译产物**里每个节点的属性，而不是只看源码。

```
$ aapt2 dump xmltree --file res/layout/activity_main.xml AuroraCraft-0.1.1-debug.apk \
    | <统计每个 E: 节点是否带 layout_width/layout_height>
activity_main:     nodes missing bounds: 0
activity_settings: nodes missing bounds: 0
activity_game:     nodes missing bounds: 0
```

另外核对了 Java 侧 25 个 `R.id.*` 引用全部存在于 28 个已声明 id 中，排除 `findViewById` 返回 null 的 NPE。
顺手修掉 `applyPing` 的数组越界隐患：原来只要 payload 有 2 段就索引 `parts[2..5]`，
现在要求至少 6 段才走成功分支。

## 8. 第二轮真机反馈：还是不渲染（0.1.1 → 0.1.2）

用户设备是 GLES 3.2，进游戏后仍然没有任何画面。为了不再靠猜，这一轮把渲染管线搬到了主机上：
用 Mesa 的 llvmpipe 提供真实 EGL + GLES 3.2，跑**同一份** `gfx.c` / `world.c` / `hud.c`，
把 `glReadPixels` 的结果写成 PPM 再转 PNG 人眼检查。

```
GL_VERSION  : OpenGL ES 3.2 Mesa 25.2.8
GL_RENDERER : llvmpipe (LLVM 20.1.2, 256 bits)
atlas atlas.bin: 512x512, 909 entries
programs: terrain=3 sky=6 sprite=9 model=12
```

在第一次成功出图之前，依次暴露出**四个独立的致命缺陷**，任何一个都足以黑屏：

| # | 缺陷 | 后果 | 位置 |
| --- | --- | --- | --- |
| 1 | `glEnableVertexAttribArray` 从未调用 | GLES3 默认关闭顶点属性数组，所有顶点读到 (0,0,0,1)，三角形零面积 → 只有清屏色 | engine.c |
| 2 | 每个方块面只写 4 个顶点却用 `GL_TRIANGLES` 绘制 | 每面只成一个三角形，第 4 个顶点与下一个面的顶点串位，整个网格错乱 | world.c `build_mesh` |
| 3 | 图集条目名字长度 ≥ 40 时，游标只前进了截断后的长度 | 909 个条目的偏移全部错位，最后判定"像素数据截断"并 **放弃加载** → `engine_init` 返回 0 → 一帧都不画 | gfx.c `atlas_load` |
| 4 | HUD 四边形是顺时针绕序，而 GL 默认剔除背面 | 摇杆、按钮、物品栏、准星全部被剔除；批次提交了，一个像素都没到帧缓冲 | hud.c `flush` |

第 3 条是最隐蔽的：`atlas.bin` 文件本身完全正确（`1072237` 字节，`16 + 909 entries + 512×512×4` 严丝合缝），
但解析器在遇到最长 41 字节的名字时少前进 2 字节，累积 192 字节偏差，最终把一次成功的加载判成失败。
真机上表现为"进程还活着、日志里只有一行 truncated、然后永远黑屏"。

修复后的验证：

```
$ EGL_PLATFORM=surfaceless ./host_render frame.ppm 0.9 -0.30 20
spawn surface y=24, chunks ready=81
pixels lit=518400/518400, edges=150169, mean=(150,172,202)
wrote frame.ppm
```

三个视角的成图见 `docs/shots/`：远景地形、HUD、软件逐行。

### 渲染档位（这一轮新增）

按"最快→最稳"排成一条链，运行时不满足就往下走一档，只降画质不中断：

| 档位 | 做法 | 依赖 |
| --- | --- | --- |
| `fast` | 区块 VBO 批渲染 + 视锥裁剪 + AO + 雾 + 天空着色器 | 全部 GL 特性 |
| `safe` | 去掉天空着色器与第三人称模型，只清屏+地形 | 深度测试 |
| `lowend` | 关深度测试、关背面剔除、画家算法远→近、渲染距离减半 | 只要能把三角形画出来 |
| `scanline` | CPU 每像素 DDA 射线，逐条扫描线填充，分 3 帧完成一帧 | 只要能上传一张纹理 |

降档触发条件：平滑帧时间 > 40 ms 持续 90 帧降一档；< 15 ms 持续 600 帧升一档；GPU 自检失败直接落到 `scanline`。
自检的做法是画一个全屏洋红三角形再 `glReadPixels` 读中心像素 —— 这是唯一能在无人值守时区分
"引擎在跑"和"引擎在跑且 GPU 真的在光栅化"的办法。

### 分帧调度

- 地形生成 + 网格构建：每帧 3 个区块（低档 2 个），按到玩家的距离排序入队
- 软件光栅：每帧只填 1/3 的扫描行，`glTexSubImage2D` 按行段增量上传，画面渐进刷新
- 图集上传：一次性（1 MB，不值得拆）

### 软件光栅器的正确性

主机端单独测过（`core_test/test_raster.c`）：朝下必命中地形、朝上必是天空、地平线必须两者都有、
同一视角连续两次渲染逐字节一致。四条全过才接进引擎。

### MobileGlues

设置页新增"渲染引擎"：自动 / 原生 GL / MobileGlues / 软件逐行。
MobileGlues 由 [MobileGL-Dev](https://github.com/MobileGL-Dev/MobileGlues-release) 维护（LGPL-2.1，
最新 2.0.0 于 2026-08-09 发布），它的定位是**在宿主 GLES 3.x 之上提供桌面 GL**，供 PojavLauncher
运行 Java 版 Minecraft 使用。当前实现是：扫描 `Android/data/com.auroracraft/files/mg`、应用私有
`files/mg`、`/sdcard/MG` 下的 `libEGL.so` / `libGLESv2.so` / `libGL.so`，读 ELF 里的
`MobileGlues` 标记确认来源，把结果显示在设置页。

**没有做的事要说清楚**：接管它的 EGL/GL 需要把内核改造成"自建 EGL 线程 + 全部 gl* 走函数指针表"，
并且着色器要出桌面 GLSL 版本。这部分没有在真机上验证过，这一版不做，选中后会明确提示并回退原生路径。
官方插件签名的 SHA-256 是 `324f4efa…2ff5d5`，下载后应先用 `apksigner verify --print-certs` 核对。
