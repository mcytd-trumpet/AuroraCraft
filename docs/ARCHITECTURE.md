# 架构

## 线程模型

```
UI 线程 ── setTheme / 布局 / 拉取皮肤（HttpURLConnection → 文件）──┐
                                                                  │ 文件
GL 线程 ── onSurfaceCreated: nativeInit ──────────────────────────┘
        └─ onDrawFrame(dt):
             1 帧 = 1 次 JNI
             world_update(budget=3) → 生成/上网格
             player_update          → AABB 物理
             sky → chunks → skin → HUD
```

* 触摸事件通过 `queueEvent` 投递到 GL 线程，避免与帧循环竞争。
* 网络（ping / 登录）永远在独立线程，结果用 `nativeSetStatus` 写入一段固定 `char[256]`，不加锁。
* UI 线程从不碰 GL 纹理。皮肤先落地为 `filesDir/skin.png`，由 `onSurfaceCreated` 里上传。

## JNI 面

只有一个类 `com.auroracraft.core.NativeBridge`，17 个方法，全部是标量入参：

| 方法 | 频率 | 说明 |
| --- | --- | --- |
| `nativeFrame(float)` | 每帧 | 唯一的热路径调用 |
| `nativeTouch(int,int,float,float)` | 事件 | 原始指针流，命中测试在 C 侧 |
| `nativePing` / `nativeLogin` | 一次 | 阻塞调用，务必在子线程 |
| `nativeLoadSkinFile` / `nativeSetSkinRgba` | 一次 | 皮肤上传 |
| `nativeSetRenderDistance` / `nativeSetDayTime` / `nativeSetTheme` | 偶发 | 就地重建世界或改 uniform |

## 渲染管线（单 pass，无后处理）

1. **天空**：全屏两个三角形，顶点着色器用相机基向量还原视线方向，片元做天顶/地平线插值、
   太阳/月亮盘、夜间星空（哈希星点）。`uNight` 由 `day_time` 推出。
2. **地形**：每个区块一个 VBO（世界坐标，`pos3 + uv2 + light1`），一次 `glDrawArrays`。
   顶点里的 `light` 已经烘进了面朝向系数（顶 1.0、底 0.52、侧 0.8/0.9/0.68）和角落 AO。
3. **玩家模型**：6 个盒体部件共用一块 216 顶点的 VBO，靠 `uModel` 逐部件变换（走路摆臂、头部俯仰）。
4. **HUD**：CPU 侧把四边形塞进定长数组，按纹理分组上传（UI 图集 / 字体 / 纯白 / 圆形 / 圆环），每组一次 draw。

没有阴影贴图、没有延迟渲染，全部是前向 + 雾。这是骨架阶段刻意的取舍：先让帧时间可预测。

## 坐标系与单位

* 右手系，Y 上，1 单位 = 1 方块。相机默认朝 **-Z**，`yaw=0` 即朝北。
* 玩家 AABB：宽 0.60、高 1.80、眼高 1.62。步高 0.6（和原版一致，不能自动上整格）。
* 区块：X/Z 16、Y 96。世界用环形缓冲缓存 `(2r+1)²` 个区块，按距离从内向外排生成队列。

## 地形与网格

* 高程 = 3 octave value noise 叠加，海平面 y=24，最高 84。
* 表层按高度/温度切换草、沙、雪；水下填水；矿石用哈希在石头层稀疏替换。
* 树木按列哈希确定性生成，限制在本区块内（避免跨区块写入）。
* 网格：逐方块 6 面判断邻居，透明方块之间不生成内面；水只保留可见面。

实测：25 个区块共 173,844 顶点（约 4 MB 顶点数据），折合每区块 1,159 个四边形。

## 内存预算（渲染距离 4）

| 项 | 大小 |
| --- | --- |
| 区块顶点（81 区块） | ≈ 13 MB 显存 |
| 方块图集 512×512 RGBA | 1 MB |
| UI 图集 1024×64 | 256 KB |
| 区块体素数据 | 81 × 24 KB ≈ 2 MB |
| 原生库 | 368 KB |

## 协议层

`net.c` 自带 VarInt/VarLong 编解码、非阻塞 connect（poll 超时）、zlib 分帧。

* **Ping**：handshake(next=1) → status request → 解析 JSON 的 `version.name`、`players.online/max`、`description`，剥掉 `§` 颜色码。
* **登录**：handshake(next=2) → Login Start（name + 16 字节离线 UUID）→ 读取 Set Compression(0x03) →
  按阈值切换 zlib 解帧 → Login Success(0x02) 或 Disconnect(0x00) 的 reason。
* 协议号 767（1.21）。服务端版本不匹配时会回 Disconnect，文本原样带回。

## 为什么 UI 不画在 GL 里

可点击区域、文字排版、深色/浅色切换、无障碍、输入法，这些交给 Android 原生 View 成本最低、
观感最稳。游戏内 HUD（摇杆、物品栏、准星、血量）必须跟着帧走，所以放在 C 里；两者通过
`ThemeManager.isDark()` 共享同一套语义色，保证切换主题时 HUD 与界面一起变。
