# 设计还原说明

设计基准：**1750 × 899**（参考图：[design-reference.jpg](design-reference.jpg)）。实现截图：[screenshots/main.png](screenshots/main.png)。

## 布局

| 区域 | 尺寸 |
| --- | --- |
| 顶栏 | 高 70，横跨全宽（搜索框 790×48，居中偏右 80） |
| 侧边栏 | 宽 270；内容左右边距 20；文件夹行高 53 |
| 邮件列表 | 宽 460；列表头高 68；行高 112；首行从 y=148 开始 |
| 阅读区 | 宽度自适应（1750 时为 1020）；工具栏高 70；内容左边距 30 |
| 写邮件按钮 | 234×62，圆角 12；其下为「待办」入口（行高 53） |
| 待办视图 | 侧栏右侧全宽；标题区 96；列表最大宽 1100，行高 78 |
| 待办编辑 / 账户对话框 | 620×600 / 520×620，圆角 16 |
| 邮件账户（IMAP/SMTP） | 640×620，圆角 16；滚动内容区 + 固定底栏（左：测试连接 + 结果，右：取消 / 保存） |

阴影与圆角：`SoftShadow` 用 20 层向外渐隐的圆角矩形模拟高斯阴影，`SmoothRect` 就是 `Rectangle`。两者都不使用 Canvas —— 早期用 Canvas 画阴影时首帧要多花 6 秒。

菜单：账户菜单、视图菜单、更多菜单统一用 `AppMenu` / `AppMenuItem` / `AppMenuSeparator`（圆角 10、白色卡片、36px 行高、悬停浅蓝、勾选用品牌色），不再依赖 DTK 的 Menu 样式，两个平台表现一致。空邮箱时列表区显示「这里还没有邮件」与「添加邮箱账户」按钮。
| 阅读器头像 | 56；列表头像 44 |
| 附件卡 | 445×86，圆角 10 |
| 会话条 | 高 42（仅在会话聚合开启且多于 1 封时显示） |
| 回复 / 转发 | 142×55 / 122×55 |

关键纵向锚点（1750×899）：列表首行 148；阅读器主题 ink 172–204；发件人区 243–290；分隔线 320；正文首行 348；附件卡 572；操作按钮 706。侧栏「待办」行从 y=154 开始，文件夹列从 y=212 开始，标签分隔线 548。

## 颜色

| Token | 值 | 用途 |
| --- | --- | --- |
| `windowBg` | `#F1F4FD` | 窗口/顶栏底色 |
| `topBar` | `#F0F4FE` | 顶栏 |
| `sidebarBg` | `#EAF1FB`（顶部略亮 `#EDF3FE`） | 侧边栏 |
| `surface` | `#FDFDFF` | 列表 / 阅读区 |
| `brand` | `#1552E8` | 主色、选中态、写邮件按钮 |
| `listSelected` | `#E6EEFC` | 列表选中行 |
| `sidebarSelected` | `#DCE8FB` | 侧边栏选中项 |
| `brandSoft` | `#E4EDFF` | 标签 chip 背景 |
| `brandText` | `#2D6BFF` | 标签文字、链接 |
| `text` | `#0B0F17` | 主文字 |
| `textSecondary` | `#5A6270` | 次级文字、日期 |
| `textMuted` | `#8A93A2` | 预览、弱提示 |
| `line` | `#ECEFF4` | 分隔线 |
| `avatarBg` | `#E2E9F6` | 头像底色 |
| `dark` | `#1B1F27` | Toast |

渐变：侧边栏 `#EDF3FE → #EAF1FB → #E8F0FA`；写邮件按钮 `#2A63F2 → #114BDD`。

## 字体

系统字体：**Noto Sans CJK SC**（Linux 构建机）；macOS 回退 PingFang SC。

| 角色 | 字号 | 字重 |
| --- | --- | --- |
| 阅读器主题 | 35 | Bold |
| 正文 | 20 | Medium |
| 阅读器发件人 | 20 | DemiBold |
| 列表发件人 / 主题 | 18 | Medium / DemiBold |
| 列表标题 | 23 | Bold |
| 侧边栏项目 / 账户名 | 17 / 18 | Medium |
| 标签页 | 18 | Medium |
| 时间 / 日期 | 14 / 15 | Normal |
| 列表预览 | 14 | Normal |
| 工具栏 | 16 | Medium |

正文行高系数约 `0.95`（QML `lineHeight`），得到设计中的段间 ~56px 间距。

## 圆角与抗锯齿

- 大按钮的渐变圆角曾出现明显锯齿（软件渲染下 gradient + radius 不抗锯齿），现已改用 `Canvas` 绘制圆角渐变，边缘平滑。
- 带描边的圆角（搜索框、账户按钮、回复 / 转发、附件卡）统一使用 `SmoothRect`（现在就是 `Rectangle` + `border`）。
- 没有账户时，侧边栏账户按钮显示「添加账户」，点击直接打开添加对话框；主列表显示「这里还没有邮件」与「添加邮箱账户」。
- 首次启动的空列表除标题与按钮外，还有三步引导（① 加账户 ② 填 IMAP/SMTP 并测试连接 ③ 自动收一次信）；写信窗口标题下显示「发件：<账户名> · <邮箱>」。
- 回收站视图顶部有一条 40px 操作带（提示文字 + 「清空回收站」），列表从这里向下排；其它文件夹不占高度。
- 删除是两段式：先移入回收站，在回收站里再删才永久删除；回收站里归档 / 标为未读 / 移动到按钮自动置灰。
- 确认框 `ConfirmDialog`：440 宽、圆角 16、标题 19 DemiBold、正文 13；右侧「取消」+ 危险色主按钮（#D92D20），Esc 关闭。
- 阅读器工具栏随文件夹变化：回收站显示「恢复 / 永久删除」，垃圾邮件显示「不是垃圾邮件 / 归档 / 删除」，其他文件夹是「归档 / 标为未读 / 移动到 / 删除」；快捷键 u 恢复当前邮件到收件箱。
- 写信窗口关闭（取消 / Esc / ui.dismiss）时若 to、subject、body 或附件任一非空，自动存入草稿箱并提示；发送与手动存草稿走 closeComposeInternal(false)，不会重复存。
- 设置页存储空间显示真实占用（`MailStore::dataSizeLabel()`，统计 mail.db 及 -wal/-shm），下面是「邮件、待办与账户都存在本机 SQLite」的说明，不再有写死的百分比。
- 配置了收信的账户在设置页多一行状态：成功显示「上次收信 MM-dd HH:mm 成功」，失败显示红色「上次收信失败：<原因>」；行高从 64 变为 78。
- 收信节奏：启动 4 秒后自动收一次，之后每 5 分钟一次（只处理启用收信且填了 IMAP 的账户，同一时间只跑一个账户）；打开邮件标记已读时用 UID STORE 回写 \Seen。
- 最小窗口 1180×700：阅读区窄于 640 时工具栏自动切换为纯图标，顶栏搜索框宽度随窗口收缩；窗口尺寸/位置写入数据目录 meta 表（windowWidth/Height/X/Y），下次启动恢复。
- macOS 原生标题栏做成透明并用顶栏色填充（`src/macos/windowstyle.mm`），避免系统标题栏和 QML 顶栏之间出现色差。
- 写邮件 / 设置 / 标签 / 原文等大卡片去掉了 1px 边框，白底在遮罩上直接以抗锯齿填充呈现，减少边框锯齿。
- 弹窗卡片、Toast 与写邮件按钮使用 `SoftShadow`（Canvas 软阴影），在不依赖 GPU 特效的情况下提供层次；设置页底部加白色渐隐，滚动截断不再生硬。
- 文档截图以 **2x** 渲染后平滑缩小（`--screenshot-scale 2`），同时保留 1x 运行路径。

## Qt Quick Controls 样式

- 不再依赖 DTK / Chameleon：所有平台启动时统一 `QQuickStyle::setStyle("Fusion")`，只需要标准 Qt 6 模块即可运行（Linux 标准发行版的 Qt 包即可）。
- 菜单、开关、阴影等交互控件全部 QML 自绘：`AppMenu` / `AppMenuItem` / `AppMenuSeparator`、`AppSwitch`、`SoftShadow`；Qt Quick Controls 只用于 TextField/TextArea/ScrollBar 等基础输入与滚动。
- 这样 macOS 与 Linux 的组件样式、配色和间距保持一致，也不会因为缺少某个发行版私有样式模块而启动失败。
- 截图：`docs/screenshots/view-menu.png` 展示菜单分组；`settings.png` 展示开关。

## 待办与多账户

- 侧栏「写邮件」下方新增「待办」入口，未完成数显示为 badge；点击进入 `TodoPane`，邮件列表与阅读区隐藏，侧栏保留。
- `TodoPane` 使用与邮件列表一致的白卡片、13–17px 文字和品牌蓝勾选框；截止时间过期显示红色。
- 待办对话框沿用写邮件的卡片语言（圆角 16、软阴影、底部操作区），优先级用低/中/高三段控件，账户用下拉框。
- 账户菜单使用 `AppMenu`（勾选当前账户 + 添加账户 + 邮件同步设置/立即收信），设置里的账户列表可编辑/删除/触发 CalDAV 同步；账户对话框承载 CalDAV 配置，邮件账户对话框承载 IMAP/SMTP 服务器、端口、加密方式与凭据。

## 本轮新增控件

- 列表标题旁的视图菜单（会话分组 / 排序），选中项带勾选；
- 列表行的「N 封」会话徽标与阅读器会话条；
- 标签面板、邮件原文面板；
- 写邮件窗口的附件条、附件按钮与“忘记附件”提示。

这些控件沿用同一套 token，不改变主界面三栏的尺寸基线。

## 图标

全部为线性图标，24×24 网格、1.7px 描边、圆角端点，使用 `Icon.qml` + `IconPaths.js`（QML Shapes `PathSvg`），不依赖 QtSvg。Lucide 图标集（ISC）经过裁改，见 `NOTICE`。

## 视觉验收流程

1. 构建机离屏渲染：`scripts/dev-render.sh /tmp/ui.png`；高质量截图用 `DEARLINE_SCALE=2 scripts/dev-render.sh /tmp/ui.png`（2x 渲染后平滑缩小）。
2. 取回本地，与 `docs/design-reference.jpg` 用像素方法比较：
   - 文字行带（每行 ink 的 y 范围）；
   - 列表选中行 / 头像 / 附件卡 / 按钮边界；
   - 关键点颜色。
3. 只在数值对齐后再目检，避免“看起来差不多”。

最小验收命令（本地，Pillow 环境）：

```python
from PIL import Image
ref = Image.open("docs/design-reference.jpg").convert("RGB")
cur = Image.open("/tmp/ui.png").convert("RGB")
# 扫描某列/某行，比较文字 ink 行带与分隔线位置
```
