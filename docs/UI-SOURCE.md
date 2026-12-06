# UI 来源：ShizukuPlus

上游：<https://github.com/thejaustin/ShizukuPlus>，提交 `cf2f466`（浅克隆 `--depth 1`），
许可 Apache-2.0。

按你的要求，UI 不重写、不"原生自绘"，直接把 ShizukuPlus 的资源体系搬过来用：
动效曲线、深色/浅色配色、卡片与控件的形状语言、图标，全部沿用。

## 直接进 `app/res/` 参与编译的部分

| 上游文件 | 去处 | 说明 |
| --- | --- | --- |
| `res/anim/activity_app_launch_enter/exit.xml` | `app/res/anim/` | Activity 进入/退出缩放+位移动画，挂在 `AuroraWindowAnimation` 上 |
| `res/anim/activity_app_close_enter/exit.xml` | `app/res/anim/` | 返回时的逆向动画 |
| `res/anim/item_slide_in_bottom.xml` | `app/res/anim/` | 列表项入场：位移 12% + 缩放 0.95→1 + 淡入 |
| `res/anim/layout_animation_slide_bottom.xml` | `app/res/anim/` | 页面首屏逐项延迟 0.06s 依次入场 |
| `res/anim/floating_nav_*.xml` | `app/res/anim/` | 预留：后续底部导航 |
| `res/interpolator/m3e_emphasized_decelerate.xml` | `app/res/interpolator/` | M3 emphasized decelerate (0.05,0.7,0.1,1) |
| `res/interpolator/m3e_emphasized_accelerate.xml` | `app/res/interpolator/` | M3 emphasized accelerate |
| `res/drawable/ic_*.xml` | `app/res/drawable/` | 服务器/播放/调色板/深色模式/测速/信息等 16 个矢量图标 |

## 配色映射

ShizukuPlus 用的是 Material 3 语义色。这里把它们改写成 11 个主题属性
（`res/values/attrs.xml`），这样"跟随系统 / 强制浅色 / 强制深色"三种模式可以在运行时切，
不必依赖 `values-night`：

| ShizukuPlus | AuroraCraft attr | 浅色 | 深色 |
| --- | --- | --- | --- |
| `app_color_light` / `app_color_dark` | `auroraPrimary` | `#3F51B5` | `#B1B8DF` |
| surface | `auroraSurface` | `#FFFBFE` | `#1A1A20` |
| surfaceContainerHigh | `auroraSurfaceHigh` | `#EDE7F6` | `#24242C` |
| onSurface | `auroraOnSurface` | `#1C1B1F` | `#EDEAF2` |
| onSurfaceVariant | `auroraOnSurfaceVariant` | `#49454F` | `#BDB8C8` |
| primaryContainer | `auroraPrimaryContainer` | `#DDE1FF` | `#2E3663` |
| outline | `auroraOutline` | `#CAC4D0` | `#4A4754` |
| `status_ok` / `status_error` / `status_starting` | `@color/status_*` | 同上游 | 同上游（night 变体） |

卡片与控件的形状也照搬：卡片 22dp 圆角 + 1dp outline 描边（上游 `bg_pv_card` 是 10dp/无描边，
这里按 M3 Expressive 的大圆角放大），按钮 16dp，输入框 14dp，chip 19dp 全圆。

## 只在 `ui/shizuku/` 存参考、不参与编译的部分

`anim/ interpolator/ color/ color-night/ drawable/ drawable-v26/ layout/ values/ values-night/`
共 265 个文件、1.7 MB。它们依赖 `Theme.Material3Expressive.*` 与 `?attr/colorSurfaceContainerHigh`
这类 Material 库属性，直接编译会缺依赖，所以作为**参考资源**保留：以后接 Material 库或
再实现某个界面时，可以直接对照上游原始的布局与配色，不必回仓库翻。

## 为了能编译做的改动

1. 图标里的 `?attr/colorControlNormal`（AppCompat 属性）→ `?android:attr/colorControlNormal`（框架属性），
   因为本项目不引入 AndroidX。
2. 样式名去点：`Aurora.Card` → `AuroraCard`。Android 的样式名里点号表示隐式父样式，
   `Aurora.Card` 会被解析成"父样式 Aurora"，链接期直接报错。
3. `materialSwitchStyle`、`preferenceTheme` 等 Material/Preference 专属条目未迁移——本项目没有对应控件。

## 没有搬的东西

* 上游的 Compose/Preference 界面逻辑（`*.kt`）——本项目 UI 只用框架 View，逻辑是重写的。
* 上游的 Shizuku/ADB 业务代码——与本项目无关。
* 多语言 `values-xx/`：只保留中文与英文两套。

上游许可全文见 <https://github.com/thejaustin/ShizukuPlus/blob/master/LICENSE>（Apache-2.0）。
