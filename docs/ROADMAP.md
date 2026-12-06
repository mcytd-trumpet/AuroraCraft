# 路线图

当前是**可运行的渲染骨架 + 真实网络握手**。下面按依赖顺序列后续工作。

## P1 世界同步（把"连进去"变成"玩起来"）

1. `net.c` 增加 AES-CFB8 + RSA 握手（离线服可跳过加密），实现 `Login Success` 之后的 Configuration 阶段 ack。
2. Play 状态：解析 `Join Game`、`Chunk Data and Update Light`、`Block Update`、`Player Position`。
3. 区块数据直接喂给 `world.c` 的体素数组，复用现有网格构建器（已有 `world_set` 与 `dirty` 标记）。
4. 断线重连与 keep-alive（每 15s 一次 `Serverbound Keep Alive`）。

## P2 渲染

- **贴图动画**：素材包有 54 个 `.mcmeta`，把帧序列打进图集并在网格顶点上带时间偏移。
- **区块流式加载**：现在按固定队列在原点周围生成，应改成以玩家为中心的环形加载 + 卸载。
- **实体渲染**：玩家皮肤模型已有，扩展到生物只需再加盒体表。
- **水面**：单独透明 pass + 深度排序，现在水是塞在不透明 pass 里的。
- **阴影**：方向光 shadow map（骨架阶段故意跳过）。

## P3 交互与 UI

- 物品栏交互、方块破坏/放置（raycast 已有 `world_solid_at` 可直接用）。
- 聊天框（Android 输入法 + 原生 HUD 文本）。
- 设置项补全：FOV、灵敏度、按键布局。

## P4 工程

- CI：`scripts/build.sh` 已经是纯命令行流程，直接塞进 GitHub Actions 即可（SDK/NDK 用 action 装）。
- 单元测试：`core_test/` 里的世界/物理用例应进仓库（现在只在本地跑）。
- 多 ABI 发布包（arm64-v8a + armeabi-v7a 已可编译）。

## 已知限制

| 限制 | 影响 |
| --- | --- |
| 未在真机验证 | 首帧着色器/EGL 配置可能需要按设备微调 |
| 只支持经典（4px 手臂）皮肤 | 细手臂（Alex）模型未做 |
| 世界不持久化 | 退出即丢弃，没有存档 |
| 区块只在原点周围生成 | 走远会看到边界 |
| 无光照传播 | 洞穴/夜晚全黑，没有火把照明 |
