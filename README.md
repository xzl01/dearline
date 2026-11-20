# 见信 Dearline

一个用 **Qt 6 / QML** 实现的桌面邮件客户端，按设计稿还原三栏邮件界面；同时内置 **本地 Agent 接口**，让 Agent（以及脚本、MCP 客户端）可以读取和管理邮件、驱动界面，并且所有修改都可撤销。

> 安装、首次配置、验收清单与已知限制见 [docs/delivery.md](docs/delivery.md)。

![主界面](docs/screenshots/main.png)

## 特性

- **三栏邮件界面**：侧边栏（文件夹 / 标签 / 写邮件）、邮件列表（全部 / 未读）、阅读器（归档、标为未读、移动、删除、星标、回复 / 回复全部、转发、附件）。
- **写信格式切换**：写邮件对话框底部可在「纯文本 / HTML」之间切换；HTML 发送时用 `multipart/alternative` 同时带纯文本与 HTML 两份正文，回复/转发/草稿都保留所选格式。纯文本正文以 **7bit inline** 发送（非 ASCII 用 quoted-printable），补丁可以直接被 `git am` / 审阅者使用，不再 base64。
- **Cc 与邮件列表**：写信支持「抄送」；回复全部会带上原邮件 Cc 收件人；解析 `Reply-To` / `List-Id` / `List-Post`，阅读区「…」菜单提供「回复列表」，论坛/邮件列表讨论会正确回到列表地址。
- **阅读器**：正文可选择/复制（内核补丁可直接复制进 `git am`），「…」菜单支持「等宽字体」「不自动换行」「复制正文」；HTML 邮件默认按排版渲染，可切纯文本。
- **HTML 排版显示**：HTML 邮件优先用内嵌 **Qt WebEngine** 渲染，完整支持邮件 CSS、class、表格、远程图片和链接；不想看排版时可在阅读区「…」菜单切回纯文本，选择会被记住。构建时找不到与 Qt 同版本的 WebEngine 模块会自动退回 Qt 富文本渲染。脚本与事件属性会清洗，远程图片默认加载；Agent 可用 `settings.set {"richText": false}` 切到纯文本。（[HTML 排版截图](docs/screenshots/html-mail.png)）
- **真实交互**：文件夹切换、未读筛选、全局搜索、写邮件 / 草稿续写、归档 / 删除 / 移动、撤销、通知提示、键盘快捷键。删除是两段式：先移入**回收站**（侧边栏可查看），在回收站里再删才永久删除，也可一键「清空回收站」；永久删除与清空都会先弹确认框，确认后仍可撤销。回收站与垃圾邮件里工具栏会换成「恢复 / 不是垃圾邮件」（快捷键 u），一键移回收件箱。
- **会话聚合**：按 `threadId` 分组，列表显示「N 封」，阅读器内可在会话成员间切换；支持日期 / 发件人 / 主题排序。
- **标签体系**：自定义标签的新建、删除、勾选，侧栏动态出现；支持 `label:` 搜索。
- **搜索语法**：`from:`、`to:`、`subject:`、`body:`、`has:attachment`、`is:unread`、`is:starred`、`label:`、`folder:`，支持引号短语。
- **写信助手**：签名自动插入、添加 / 移除附件、忘记附件提醒、草稿续写（发送后转为已发送）；关掉写信窗口时如果还有内容，会自动存进草稿箱，不会丢；写信窗口顶部标出发件身份（多账户时不会发错号）
- **待办**：从邮件一键转为待办，或独立新建；支持标题 / 备注 / 截止时间 / 优先级 / 完成状态，截止提醒，完成与删除均可撤销。
- **多邮箱账户**：首次启动没有账户，侧边栏显示「添加账户」；账户的新建（可直接填 IMAP/SMTP）、切换、编辑、删除，邮件与待办按账户隔离，每个账户使用自己的发信身份。
- **IMAP / SMTP**：配置 IMAP 收件（SSL/TLS、STARTTLS 或无加密）与 SMTP 发信；配置界面自带“测试连接”（只做握手与认证，不发送不拉取）；默认同步时顶栏显示「正在收信…」，失败后顶栏变成可点击的「收信失败」，点开就是当前账户的邮件设置；默认启动后自动收一次、之后每 5 分钟收一次，多个账户时一轮里按顺序逐个收完（不并发连接；设置页「收信 · 自动收信」可关闭，失败账户自动退避 15 分钟）；账户菜单里每个账户后面会显示上次收信时间或「收信失败」，「立即收信（全部）」一次按顺序刷新所有账户并给出汇总；同步按 UID 增量拉取（一条 FETCH 取多封），本地已读、星标与归档状态不会被服务器副本覆盖；发出的邮件先进后台发件箱再投递，Message-ID 在发送前固定，重试不会变成两封不同邮件；SMTP 认证同时支持 AUTH LOGIN 与 AUTH PLAIN（服务器只给 PLAIN 时自动切换）；发送成功后会把已发送副本尽力 `APPEND` 到服务器 Sent 目录（优先特殊用途目录，失败只记日志）；Message-ID 使用账户域名；发送失败的邮件会在「已发送」里标红（侧边栏红点 + 列表标签 + 阅读区横幅），一处点击即可重发。邮件正文与标题支持 UTF-8 / GBK / GB18030 / Big5 等常见编码（Qt 没有 ICU 时用 iconv 兜底），中文附件名按 RFC 2231 / RFC 2047 收发；当前只同步 INBOX，不含 IDLE 推送、POP3 与 OAuth2；设置页会显示每个账户上次收信的时间或失败原因，并可调「每次收信数量」（30 / 100 / 200，大流量列表用）；收件箱底部「加载更早邮件」会逐步扩大窗口（每次 +100，最多 500）；本地标已读会把 \Seen、加星标会把 \Flagged 回写到服务器。
- **CalDAV 同步**：为账户配置日历集合地址、用户名与密码/令牌后，可双向同步 VTODO（拉取远端、上传本地变更，按更新时间处理冲突）。
- **原文与导出**：查看原始邮件头 + 正文，导出为 `.eml`。
- **无障碍 / 可自动化**：顶栏、侧栏、文件夹、列表行、阅读区按钮、待办面板，以及写信 / 设置 / 待办 / 账户 / 原文 / 确认等对话框的主要按钮都暴露辅助功能（AX）名称与 `AXPress` 动作，VoiceOver 或基于辅助功能的自动化可以按名称读取并操作界面。
- **本地持久化**：SQLite（`mail.db`），设置页显示真实占用大小；窗口大小与位置也会记住，下次启动恢复。首次启动是**空邮箱**，不会塞入演示邮件；需要演示数据时加 `--demo`（与设计稿一致的 6 封主邮件 + 若干其它邮件，含两个会话示例）。
- **自绘组件**：菜单（`AppMenu`）、开关（`AppSwitch`）、阴影（`SoftShadow`）等全部 QML 自绘，与设计稿保持一致；不依赖 DTK 控件，Qt Quick Controls 统一使用内置 `Fusion` 样式（macOS / Linux 表现一致）。macOS 安装包最低支持 macOS 14.4（Qt 6.12 的部署下限）。
- **Agent 原生支持**：
  - 本地 JSON-RPC 2.0（Unix socket），带能力发现（`system.capabilities`）；
  - `dearline-cli` 命令行；
  - `dearline-mcp` MCP stdio server；
  - `ui.*` 方法可以把界面切到某封邮件、执行搜索、打开写邮件窗口、截图，甚至直接发信；
  - Agent 的操作实时出现在界面，附带「撤销」，并写入 Agent 活动面板。
- **AI 助手**：阅读器「…」菜单提供「AI 起草回信」「AI 翻译来信」；设置页可填 OpenAI-compatible API 的 Base URL（可选，空则默认官方地址）、模型和 API Key，优先直连 API；未填 Key 时自动探测本机 `pi` / `hermes` / `claude`，也可填自定义 Agent 命令。结果先预览，确认后再写入回信或复制译文。
- **可测试**：Qt Test 覆盖存储层与 Agent API；离屏渲染脚本可重复产出截图做视觉回归。

## 构建与运行（dev233）

源码在本地工作区，构建机为 `dev233`（Arch Linux，Qt 6.12，Ninja，SQLite 驱动齐全）。

依赖：Qt 6（Core/Gui/Qml/Quick/QuickControls2/Sql/Network/Test）。可选 Qt WebEngine + Qt WebChannel + Qt Positioning（同 Qt version）用于 HTML 邮件渲染；缺失时自动退回 Qt 富文本。dev233 上 Qt 6.12 与 Ninja 已就绪（dev233 的 qt6-webengine 是 6.14，构建时会自动禁用该特性）。

```bash
# 1) 从本工作区同步到 dev233（在工作区根目录执行）
rsync -az --delete --exclude build --exclude .git --exclude .design ./ dev233:projects/dearline/

# 2) 在 dev233 上配置与编译
ssh dev233
cd ~/projects/dearline
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build -j20

# 3) 运行
./build/dearline
```

数据目录默认是 `~/.local/share/Dearline`；可用 `--data-dir` 指定，`--reset` 清空后重新开始。

确认自己跑的是哪个构建：设置页底部的「构建 …」，或 `dearline-cli status` 输出的括号内容（形如 `4d582cf · 11-19 16:26`；Linux 侧从源码同步构建时显示 `sync · 时间`）。

排查收发问题：加 `--log /tmp/dearline.log` 会把启动、IMAP/SMTP 命令与同步结果写进文件（LOGIN / AUTH 的凭据统一替换成 ***，可以把日志直接发给别人）。

```bash
./build/dearline --data-dir /tmp/dd            # 空邮箱，先添加账户
./build/dearline --data-dir /tmp/dd --demo     # 带演示邮件，用于看效果与截图
./build/dearline --data-dir /tmp/dd --reset    # 清空数据
```

### 无显示器环境（dev233 默认）

dev233 上没有桌面会话时，使用离屏平台渲染截图：

```bash
QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software \
  ./build/dearline --data-dir /tmp/dd --qml-dir qml \
  --size 1750x899 --screenshot /tmp/dearline.png --no-agent
```

或使用脚本（会自动编译）：

```bash
scripts/dev-render.sh /tmp/dearline.png          # 主界面
scripts/dev-render.sh /tmp/compose.png compose   # 写邮件
scripts/dev-render.sh /tmp/agent.png agent       # Agent 面板
scripts/dev-render.sh /tmp/mail-settings.png mail-settings # IMAP/SMTP 设置
```

### 测试

```bash
ctest --test-dir build --output-on-failure
# 或分别运行
./build/tst_core       # 存储 / 控制器 / Agent 分发
./build/tst_search     # 搜索语法与匹配
./build/tst_transport  # Unix socket JSON-RPC 传输
./build/tst_types      # 数据模型与序列化
./build/tst_sync       # CalDAV 同步（本地 mock 服务）
./build/tst_mime       # MIME 解析与构造
./build/tst_imap       # IMAP 收件（本地 mock 服务）
./build/tst_smtp       # SMTP 发信 / 发件箱（本地 mock 服务）
```

当前共 13 个测试目标（含 `qml_load` 的 QML 启动检查、`ui_check` 的界面组件冒烟检查、`qml_api` 的 QML→C++ 接口契约检查、`ui_states` 的全部界面状态渲染检查）、165 个用例。

界面状态检查会把 18 个界面状态（主界面、待办、写信、账户、设置、Agent 等）逐个离屏渲染，任何运行时警告 / TypeError / 非零退出都算失败。

接口契约检查会扫描 QML 与 C++ 的三类契约：`app./store.` 方法调用要在 C++ 侧用 `Q_INVOKABLE` / `public slots` 暴露，属性读取要在 `Q_PROPERTY` 里声明，`Connections { target: app/store }` 里的 `onXxxChanged` 要对应真实信号（QML 调用不存在的方法/属性运行时只报 TypeError，很容易漏）。

界面组件冒烟检查会校验关键控件是否存在、尺寸/位置是否符合设计稿（顶栏 70、侧栏 270、列表 460、写邮件按钮 234×62 位于 y=85、列表行 112 等），缺失或跑偏会以非零退出：`./build/dearline --self-check --demo --size 1750x899 --qml-dir qml --no-agent`。

应用级端到端测试会起本地假 IMAP/SMTP 服务器，通过 Agent API 让真实的应用跑完整链路，不需要真实邮箱账号。五个场景：

```bash
# 收信 + 已读回写 + 发信 + 已发送
python3 scripts/e2e-local.py --build-dir build
# SMTP 认证失败 → 界面标记失败 → 修复凭据后重试成功
python3 scripts/e2e-local.py --build-dir build --scenario smtp-auth-fail
# 两个账户：一轮自动收信按顺序把两个账户都收完，且不并发
python3 scripts/e2e-local.py --build-dir build --scenario multi-account-auto
# 关闭自动收信后，手动「全部收信」同样按顺序收完两个账户
python3 scripts/e2e-local.py --build-dir build --scenario manual-sync-all
# HTML 邮件：bodyHtml 入库、清洗脚本；settings.set richText 切换 HTML/纯文本
python3 scripts/e2e-local.py --build-dir build --scenario html-mail
```

Linux（dev233）用 `--build-dir build`，macOS 用 `--build-dir build-mac12`。

### 诊断工具

配置 `DEARLINE_BUILD_BENCH=ON` 时会额外构建两个开发工具（不参与测试、不随应用分发）：

```bash
cmake -S . -B build-bench -G Ninja -DCMAKE_BUILD_TYPE=Release -DDEARLINE_BUILD_BENCH=ON
cmake --build build-bench -j20

# 存储性能：逐条 / 批量写入、列表重建、搜索、重新打开
./build-bench/dearline-bench 3000

# 真实服务器连通性：只做 TLS 握手 + 问候 + 能力协商，不做认证
./build-bench/dearline-netcheck imap imap.gmail.com 993 ssl
./build-bench/dearline-netcheck imap imap.163.com 143 starttls
./build-bench/dearline-netcheck smtp smtp.gmail.com 587 starttls

# 用应用自己的 IMAP/SMTP 客户端跑一次真实登录（凭据只在本地使用）
./build-bench/dearline-livecheck client imap imap.163.com 143 starttls <user> <pass>
./build-bench/dearline-livecheck client smtp smtp.gmail.com 465 ssl <user> <pass>
```

编译警告默认开启（`-Wall -Wextra -Wpedantic`，可用 `-DDEARLINE_WARNINGS=OFF` 关闭）；干净构建应当是零警告。

## Agent 快速开始

启动应用后（默认会监听 `$XDG_RUNTIME_DIR/dearline/agent.sock`）：

```bash
./build/dearline-cli status          # 能力列表与连接信息
./build/dearline-cli folders         # 文件夹与计数
./build/dearline-cli list --unread   # 未读邮件
./build/dearline-cli read m-1001     # 读取一封邮件
./build/dearline-cli select m-1002   # 界面上打开它
./build/dearline-cli archive m-1002  # 归档
./build/dearline-cli undo            # 撤销
./build/dearline-cli activity        # 最近操作
./build/dearline-cli labels          # 标签与计数
./build/dearline-cli thread m-1001   # 同一会话
./build/dearline-cli view --threaded # 切换会话聚合
./build/dearline-cli source m-1001   # 原始邮件
./build/dearline-cli export m-1001 /tmp/m1001.eml
./build/dearline-cli rpc ui.screenshot '{"path":"/tmp/ui.png"}'  # 截屏
```

统一加 `--json` 获得原始 JSON。协议、全部方法与 MCP 配置见 [docs/agent-api.md](docs/agent-api.md)。

MCP（stdio）配置示例：

```json
{
  "mcpServers": {
    "dearline": { "command": "dearline-mcp" }
  }
}
```

## 键盘快捷键

| 快捷键 | 功能 |
| --- | --- |
| `⌘/Ctrl + K` 或 `/` | 聚焦搜索 |
| `c` | 写邮件 |
| `j` / `k` | 下一封 / 上一封 |
| `e` | 归档当前邮件 |
| `Delete` | 删除当前邮件（回收站里为永久删除，需确认） |
| `u` | 从回收站 / 垃圾邮件移回收件箱 |
| `s` | 加/取消星标 |
| `r` / `a` / `f` | 回复 / 回复全部 / 转发 |
| `t` | 会话聚合开关 |
| `⌘/Ctrl + R` | 立即收信（所有账户） |
| `⌘/Ctrl + ,` | 打开设置 |
| `⌘/Ctrl + Z` | 撤销最近一次操作 |
| `⌘/Ctrl + Shift + A` | Agent 活动面板 |
| `Esc` | 清空搜索 / 关闭浮层 |

## 本轮功能完善（对照 KMail）

![会话聚合](docs/screenshots/threaded.png)

![标签管理](docs/screenshots/labels.png)

![视图菜单](docs/screenshots/view-menu.png)

![待办](docs/screenshots/todo.png)

![IMAP / SMTP 设置](docs/screenshots/mail-settings.png)

![回收站](docs/screenshots/trash.png)

![收信失败提示](docs/screenshots/sync-error.png)

本轮对照 KMail 补齐了会话聚合、排序、自定义标签、搜索语法、签名、附件、草稿续写、回复全部、原文 / 导出；详细差距与后续计划见 [docs/kmail-gap.md](docs/kmail-gap.md)。

## 目录结构

```
src/
  core/      MailStore（SQLite + 内存模型 + 撤销 + 活动日志）、MailListModel、AppController
  agent/     AgentServer（JSON-RPC）、AgentClient、RuntimeInfo
  cli/       dearline-cli
  mcp/       dearline-mcp（MCP stdio）
  main.cpp   Qt Quick 应用入口（含离屏截图模式）
qml/         Theme、三栏界面、写邮件、设置、Agent 面板、图标（QML Shapes）
tests/       tst_core / tst_search / tst_transport / tst_types / tst_mime / tst_imap / tst_smtp / tst_sync（Qt Test）
docs/        设计说明、Agent 协议、交付说明（delivery.md）、截图
scripts/     离屏渲染 / Agent 演示脚本
```

## 设计还原

设计稿基准为 1750×899。颜色、字号、间距与三栏宽度记录在 [docs/design.md](docs/design.md)；`docs/screenshots/main.png` 为当前实现截图。窗口最小 1180×700：侧栏的文件夹/标签在矮窗口下可以滚动，设置与添加账户对话框会按窗口高度收缩并在内部滚动。

![Agent 面板](docs/screenshots/agent-panel.png)

## macOS 构建

![macOS 原生窗口](docs/screenshots/macos-window.png)

macOS 上使用透明标题栏并隐藏标题：窗口背景与顶栏同为 `#F0F4FE`，红绿灯直接叠在应用顶栏上，实测整块顶栏颜色差 ≤1/255，看不到接缝（截图为本机真实窗口，取自 `scripts/package-macos.sh` 产出的 `Dearline.app`）。
macOS 版使用 Qt 6.12（可用 `aqtinstall` 或 Homebrew），控件全部为应用自绘，macOS 与 Linux 使用同一套 QML（无平台差异模块）。

```bash
QT_PREFIX=/path/to/Qt/6.12.0/macos scripts/package-macos.sh
```

脚本会构建 `build-mac/Dearline.app`、部署 Qt frameworks 与 QML 模块、做 ad-hoc 签名，并输出两种安装形态（Apple Silicon / arm64，文件名带构建哈希）：

| 文件 | 用法 |
| --- | --- |
| `Dearline-<版本>-macOS-arm64-<哈希>.zip` | 解压后拖到「应用程序」，或直接双击运行 |
| `Dearline-<版本>-macOS-arm64-<哈希>.pkg` | 双击启动安装器，自动装到 `/Applications` |

包里还有 `Contents/Resources/build-info.txt`，不启动就能确认构建标记。本机开发产物放在 `dist/`，不进入 git。

## 性能

| 场景 | 数据量 | 耗时 |
| --- | --- | --- |
| 首帧（Linux，离屏软件渲染） | 演示邮箱 | ~0.29 s |
| 首帧（macOS） | 演示邮箱 | ~0.8 s |
| 批量收信入库 | 3000 封 | 0.15 s |
| 批量收信入库 | 10000 封 | 0.70 s |
| 列表重建（切换文件夹 / 搜索） | 10000 封 | 5–10 ms |
| 搜索（中文关键词） | 10000 封 | 9 ms |
| 冷启动加载 | 10000 封 | 0.10 s |

复现方式：`dearline-bench`（见“诊断工具”），首帧耗时用 `DEARLINE_TRACE=1` 观察。

早期版本首帧要 6.8 秒，原因是 13 个弹窗阴影用 `Canvas` + `ctx.shadowBlur` 做 CPU 高斯模糊；改成多层圆角矩形叠加后降到 0.29 秒。

## 已知限制

- IMAP 只同步 INBOX 最近 30 封（自动定时或手动触发），不含 IDLE 实时推送、POP3、OAuth2 和远端删除传播。附件在点击时按需下载（重新取整封邮件再抽出该附件），保存到临时目录后交给系统打开。
- SMTP 发信采用后台发件箱；失败会在界面提示并记录活动，但不会自动重试。账号密码/令牌明文保存在本地 SQLite（数据目录 0700）。
- CalDAV 待办同步为手动触发（账户设置里的「同步」或 `account.sync`），需要填写完整日历集合地址；暂不传播远端删除，密码/令牌以明文保存在本地 SQLite（数据目录已限制为当前用户可读写）。
- 待办到期提醒目前是应用内 Toast；应用关闭时不会触发系统通知。
- 附件可添加、移除并随信保存元数据；已有本地文件可打开，但没有拖放、预览与图片压缩。
- Linux 内核邮件列表：已支持纯文本 inline 发送、Cc、回复列表（`Reply-To`/`List-Post`）、正文选中复制/等宽不折行、收信数量可调+加载更早邮件、Sent 目录追加、账户域名 Message-ID、列表邮件英文引用模板；仍缺 IDLE 实时推送、列表过滤规则/归档，剩余计划见 [docs/lkml.md](docs/lkml.md)。
- 有 Qt WebEngine 时 HTML 正文按 Chromium 完整渲染（CSS/class/表格/远程图片），没有时退回 Qt 富文本子集；布局型 `role="presentation"` 表格和多层签名卡片只在回退路径拍平以避免压成竖排。远程图片默认加载（会加载跟踪像素）；脚本、事件属性、`@import` 会在入库前清洗，页面无邮件脚本，WebEngine 的 JS 仅用于测量正文高度。
- 签名为全局单份；过滤规则、地址簿、打印、系统级通知尚未实现（见 [docs/kmail-gap.md](docs/kmail-gap.md)）。
- Agent 活动日志在应用会话内保存（撤销栈同样），重启后清空。
