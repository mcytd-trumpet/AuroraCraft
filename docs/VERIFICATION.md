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
