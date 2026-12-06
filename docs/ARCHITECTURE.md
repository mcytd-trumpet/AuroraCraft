# 架构说明

## 1. 总体分层

```
┌───────────────────────────────────────────────┐
│ MainActivity (Java)   ZL2 风格 7:3 双栏 UI      │
│ GameActivity (Java)   SurfaceView + HUD        │
├───────────────────────────────────────────────┤
│ NativeBridge (JNI)                             │
├───────────────────────────────────────────────┤
│ Rust core (libauroracraft_core.so)             │
│  engine.rs   EGL/GLES 生命周期 + 渲染循环       │
│  world.rs    地形生成 / 网格 / AO               │
│  pool.rs     工作线程池                         │
│  atlas.rs    程序化材质                         │
└───────────────────────────────────────────────┘
```

没有 JVM 参与渲染或世界逻辑。JDK 25 仅作为“外部 Java 实例 / 未来模组桥”的可选运行时，启动器只做检测。

## 2. 线程模型

| 线程 | 职责 |
| --- | --- |
| UI 线程 | 启动器界面、HUD 每 400ms 拉一次统计 |
| `ac-render` | 持有 EGLContext，唯一的 GL 调用者；物理、输入、视锥裁剪、绘制 |
| `ac-worker-N` | N = `available_parallelism - 1`（1–8），地形生成与网格构建 |

数据流：

1. 渲染线程发现缺区块 → `Job::Gen(cx,cz,seed)`；
2. 工作线程生成 `Chunk`（32KB 方块数组）→ `Msg::Gen`；
3. 渲染线程插入世界，四邻就绪后投递 `Job::Mesh(center + 4 neighbors)`；
4. 工作线程构建 padded 18×128×18 视图、做面剔除与 AO → `MeshData`；
5. 渲染线程上传 VBO/EBO（每帧限流），绘制不透明批次 + 水面批次。

`stopGame()` 会置位 `running=false` 并 **join** 渲染线程，保证 `surfaceDestroyed` 返回前 EGLSurface 已销毁。

## 3. 渲染管线

- 上下文：EGL 1.5，先请求 `EGL_CONTEXT_MAJOR_VERSION=3 / MINOR=2`，失败回退 `EGL_CONTEXT_CLIENT_VERSION=3`。
- 天空：`gl_VertexID` 全屏三角形 + 方向光渐变 + 太阳光晕，不写深度。
- 地形：单一 `TEXTURE_2D_ARRAY`（16×16×14 层，`NEAREST`），顶点 = `pos3 + uv2 + layer1 + shade1`（28B）。
- 面剔除：仅当相邻方块不透明时跳过；水面单独一批，混合 + 不写深度。
- 光照：面方向常数 × 顶点 AO（三邻居采样，`0.62 + 0.127*ao`）。
- 雾：按相机距离平方混合到地平线色，和天空衔接。
- 视锥裁剪：从 VP 矩阵提取 6 个平面做 AABB 测试。

## 4. 内存预算

`Engine.mem_budget_kb` 由设置页写入：

- 每个区块固定 32KB 方块数据；
- 网格按索引数估算；
- 超出预算时按“距玩家最远”顺序销毁 GL 对象并移除区块；
- `stats()` 返回 `mem=<MB>`，HUD 显示 `已用/预算`。

## 5. JNI 约定

`com.auroracraft.launcher.core.NativeBridge` 与 `core/src/lib.rs` 一一对应：

| Java | Rust |
| --- | --- |
| `startGame(Surface, String, int, int, long, int, int)` | `Java_..._startGame` |
| `stopGame()` | 置位 + join |
| `stats()` | `fps=..;chunks=..;tris=..;mem=..;x=..;y=..;z=..;workers=..;run=..` |
| `setMove/addLook/setJump` | 写入 `Input` 互斥量 |
| `setMemory` | 更新预算原子量 |

`ANativeWindow_fromSurface` 在 UI 线程获取，所有权转移到渲染线程，退出时 `ANativeWindow_release`。

## 6. UI 结构（对齐 ZL2）

- 顶部栏：方块 Logo + 标题/副标题 + 模组/设置入口；二级页显示返回键。
- 主页：`Row(weight 7 : 3)`。
  - 左：版本卡片（渐变 + 26.3 水印）、新建实例、CPU/内存/渲染距离、运行日志。
  - 右：人物像素画、账号行、版本行、启动按钮（渐变大按钮 + 流光）。
- 组件：`Widgets.Card / Icon / Slider / Toggle / PrimaryButton / Bg`，全部 Canvas 自绘，无图片资源。
- 动效：页面淡入+上移、按钮按压缩放、滑块拇指放大、背景光斑缓慢漂移、启动按钮流光。

## 7. Fabric 兼容路线

当前：

1. `ModManager` 用 `ZipFile` 读取 `fabric.mod.json`；
2. 解析 `id/name/version/depends.minecraft`，在模组页展示；
3. 不加载任何 Java 类。

后续可做（按优先级）：

1. 原生扩展 API：`auroracraft.mod.json` + 方块/物品注册；
2. 把 Fabric 的注册表语义映射到原生注册表（方块/物品/配方子集）；
3. 真要跑 Java 模组，只能引入 64 位 JDK 25 + JNI Invocation API，属于独立子系统，不能靠“兼容层”糊过去。

## 8. 已知限制

- 未实现光照传播、生物、红石、下界/末地、多人网络；
- 世界高度固定 128，未做洞穴噪声；
- 水面不透明排序为简单批次，极端视角可能有排序瑕疵；
- 模拟器（SwiftShader）可能只暴露 ES 3.0，需真机验证 3.2 路径。
