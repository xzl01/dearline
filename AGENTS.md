# AGENTS.md — 给自动化协作者的说明

这个仓库是一个 **Qt 6 / QML 邮件客户端**（品牌名「见信」，工程名 Dearline），带有本地 Agent 接口。构建机为 `dev233`。本文件说明如何安全地修改、验证与交付。

## 先读什么

1. `README.md` — 功能、构建、运行。
2. `docs/agent-api.md` — 程序对外的 JSON-RPC / CLI / MCP 契约。
3. `docs/design.md` — 设计 token、布局尺寸、视觉验收流程。
4. `docs/kmail-gap.md` — 与 KMail 的功能对照与本轮补齐范围。
5. `docs/delivery.md` — 交付物、安装与首次配置、验收清单、已知限制。

## 铁律

- **所有邮件/待办/账户修改必须经过 `MailStore`**（邮件写操作、任务 CRUD、账户 CRUD、undo）。不要直接改 QML 数据，否则会丢失撤销、活动日志和持久化。
- **界面状态只放在 `AppController`**（选中邮件、搜索、浮层、toast、todoVisible、当前账户）。Agent 的 `ui.*` 方法也走这里。
- **不要引入新的第三方依赖**。构建机有 Qt 6.12 基础模块（Core/Gui/Qml/Quick/QuickControls2/Sql/Network/Test）和已批准的 `dtk6declarative`（`org.deepin.dtk` 1.0 / Chameleon 样式）。DTK 仅用于视图/更多/移动菜单与设置开关，新增用法前先确认视觉一致性；不要引入其它依赖。图标仍用 QML Shapes 手绘（`qml/IconPaths.js`）。
- **中文 UI 文案**，代码注释可用中文或英文，保持简洁。
- **菜单用 `AppMenu`**（`qml/AppMenu.qml` + `AppMenuItem` / `AppMenuSeparator`），不要再用 `Dtk.Menu`：DTK 的菜单样式与设计稿不一致，且 macOS 上没有 DTK 只能用兜底模块。
- **默认是空邮箱**：演示邮件只有加 `--demo` 才写入。测试与截图脚本要显式打开（`MailStore::setDemoSeed(true)` / `--demo`）。
- QML 中 **Column/Row 会忽略子项的 `y`/`x`**，用 spacer Item 或嵌套布局，不要靠坐标硬塞。
- **不要用 Canvas 画阴影或圆角**：`ctx.shadowBlur` 是 CPU 高斯模糊，13 个弹窗阴影会让首帧卡 6 秒以上（实测 6.8s → 0.29s）。阴影用多层 `Rectangle` 叠加（见 `qml/SoftShadow.qml`），圆角直接用 `Rectangle { radius }`。
- 首帧耗时可复现：`DEARLINE_TRACE=1 ./build/dearline ...` 会打印各阶段与首帧时间。
- 收发问题排查：`--log /tmp/dearline.log` 记录启动、IMAP/SMTP 命令与同步结果；`AppLog::maskSecrets` 会把 LOGIN / AUTHENTICATE 的凭据替换成 `***`，不要把未脱敏内容写进日志。
- 不要提交 `build/`、`.design/`、本地数据目录。

## 构建与运行（dev233）

本地工作区（源码） → dev233（编译）：

```bash
rsync -az --delete --exclude build --exclude .git --exclude .design ./ dev233:projects/dearline/
ssh dev233 'cd ~/projects/dearline && cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build -j20'
```

启动（需要持久运行的 agent 时不要加 `--no-agent`）：

```bash
ssh dev233 'cd ~/projects/dearline && QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ./build/dearline --data-dir /tmp/dd'
```

纯 QML 改动可以用 `--qml-dir qml` 热加载，无需重新编译：

```bash
ssh dev233 'cd ~/projects/dearline && QT_QPA_PLATFORM=offscreen QT_QUICK_BACKEND=software ./build/dearline --data-dir /tmp/dd --qml-dir qml'
```

## 验证清单

1. `cmake --build build -j20` 无错误（QML 也会被 `rcc` 打包，语法错误会在这里暴露）。
2. `ctest --test-dir build --output-on-failure` 全绿（core / search / transport / types / mime / imap / smtp / sync）。
3. `scripts/dev-render.sh /tmp/ui.png` 能生成截图且无 QML 运行时警告；需要高质量截图时用 `DEARLINE_SCALE=2`（2x 渲染后平滑缩小）。
   - UI 组件冒烟：`ctest --test-dir build -R ui_check`（等价于 `dearline --self-check --demo --size 1750x899 --qml-dir qml --no-agent`）会检查写邮件按钮、侧栏行、列表行、对话框等关键组件是否存在且尺寸符合设计稿——改 QML 结构后先跑它。
   - QML→C++ 接口：`ctest --test-dir build -R qml_api`（`python3 scripts/check-qml-api.py`）会扫描 QML 里的 `app.*` / `store.*` 调用与 `Connections` 处理器，确认方法、属性、信号在 C++ 侧都存在；改动 QML/C++ 接口后先跑它。
   - 界面状态渲染：`ctest --test-dir build -R ui_states`（`python3 scripts/check-ui-states.py build/dearline`）把 18 个界面状态各渲染一次，捕获 QML 运行时警告 / TypeError / 非零退出。
4. Agent 链路：
   ```bash
   ./build/dearline-cli status
   ./build/dearline-cli list --unread
   ./build/dearline-cli archive m-1004 && ./build/dearline-cli undo
   ./build/dearline-cli rpc ui.screenshot '{"path":"/tmp/ui-agent.png"}'
   ```
5. 视觉回归：与 `docs/design-reference.jpg` 对比（见下）。
6. 需要更强检测时：
   - 警告构建：`cmake -S . -B build-warn -DCMAKE_BUILD_TYPE=Debug -DCMAKE_CXX_FLAGS="-Wall -Wextra -Wpedantic"`，应当零警告；
   - 内存/未定义行为：`-fsanitize=address,undefined` 构建后跑 `ctest`；
   - 性能：`-DDEARLINE_BUILD_BENCH=ON` 构建 `dearline-bench`（存储）与 `dearline-netcheck`（真实 IMAP/SMTP TLS 握手，不需要凭据）；
   - 无障碍：macOS 上可以用 AX/CUA 工具读取窗口的辅助功能树，主要控件应带名称且能被 `AXPress` 触发。
7. 端到端（不需要真实账号）：`python3 scripts/e2e-local.py --build-dir build` —— 本地假 IMAP/SMTP 服务器，覆盖「配置账户 → 收信 → 主题/正文/未读解析 → 已读回写 → 发信 → 已发送」全链路；另有场景 `--scenario smtp-auth-fail`（发信失败后修复重试）、`--scenario multi-account-auto`（多账户一轮按顺序收完、不并发）、`--scenario manual-sync-all`（手动全部收信按顺序收完）、`--scenario html-mail`（HTML 邮件入库/清洗与阅读格式切换）。

## 视觉回归

设计基准为 **1750×899**。不要用“看起来差不多”下结论，按下面的方式量化：

```bash
# 生成截图
scripts/dev-render.sh /tmp/ui.png main
# 取回本地后，用 Python/Pillow 比较文字行带（y 范围）、边界、颜色
```

关键不变量：

- 顶栏 70、侧边栏 270、列表 460，阅读区为剩余宽度；
- 列表头 68，列表行 112，第一行从 y=148 开始；
- 阅读器工具栏 70，正文首行 ink 约 y=348，附件卡顶部约 y=572，按钮约 y=706；
- 字号：正文 20、主题 35、列表发件人/主题 18、预览 14、侧栏 17。

改动布局后，至少检查：列表文字行带、正文行带、附件卡与按钮位置、侧边栏选中态。

## Agent API 约定

- 程序启动后写 `$XDG_RUNTIME_DIR/dearline/agent.json`（socket / pid / dataDir）。
- 先调 `system.capabilities` 拿到方法、参数和示例，再操作。
- `ui.select` 只展示邮件，**不**标记已读；需要已读请调 `mail.markRead`。
- **会话聚合**：threadId 相同的邮件在列表中合并为一行；列表模型带 threadCount/threadUnread，阅读器用 ui.state.threadMails 或 mail.thread 取会话成员。
- **标签**：内置 project/subscription，自定义标签 id 形如 l-xxxxxxxx；mail.label 接受标签 id，搜索 label: 同时接受 id 与显示名。标签 CRUD 不进入撤销栈。
- **附件**：mail.send / draft.save 的 attachments 支持元数据数组或路径数组；ui.attachCompose 可给当前写信窗口加附件。
- **账户**：邮件与待办按 `accountId` 隔离；`account.switch` 切换当前账户；账户可配置 IMAP/SMTP，未配置时仍是本地账户。
- **待办**：邮件转待办保留 mailId/threadId；截止提醒由 `MailStore::checkReminders` 触发；CalDAV 同步在 `TaskSync`，mock 测试在 `tst_sync`。
- **邮件网络**：IMAP 收件在 `ImapClient` + `MailSyncService`；SMTP 发信在 `SmtpClient` + `OutboxService`，MIME 编解码在 `MimeParser`；测试用本地 mock 服务。
- **发件箱**：配置 SMTP 的账户发信先标 `smtpStatus=pending`，OutboxService 后台发送后改为 `sent/failed`；不要绕过发件箱直接调用 SMTP。发送前会固定 Message-ID，重试不会产生两封不同邮件。
- **批量收信**：同步一律走 `MailStore::upsertRemoteMails`（批量、单事务、单次 rebuild）；`upsertRemoteMail` 只适合单封。合并时本地已读/星标/归档优先，服务器副本不要覆盖用户状态。
- 所有邮件写操作都会记录活动（actor=`agent`），并可通过 `undo` 撤销最近一次。
- `ui.screenshot` 可以把当前窗口写成 PNG，适合做界面自查（不要把它当唯一验收手段）。

## 目录速查

| 路径 | 作用 |
| --- | --- |
| `src/core/MailStore.*` | 数据、SQLite、过滤、撤销、活动 |
| `src/core/AppController.*` | 选中、搜索、浮层、toast、Agent 的 ui.* |
| `src/agent/AgentServer.*` | JSON-RPC 分发、socket、事件广播 |
| `src/agent/AgentClient.*` | CLI/MCP 的客户端 |
| `src/core/TaskSync.*` | CalDAV VTODO 同步 |
| `src/core/ImapClient.*` / `SmtpClient.*` | IMAP 收件 / SMTP 发信 |
| `src/core/MimeParser.*` | MIME 解析与构造 |
| `src/core/MailSyncService.*` / `OutboxService.*` | 邮件同步 / 发件箱 |
| `qml/TodoPane.qml` / `TodoDialog.qml` | 待办视图与编辑器 |
| `qml/AccountDialog.qml` | 本地账户 / CalDAV 配置 |
| `src/cli/main.cpp` | `dearline-cli` |
| `src/mcp/main.cpp` | MCP stdio server |
| `qml/Main.qml` | 窗口、快捷键、浮层装配 |
| `qml/MailReader.qml` | 阅读区（工具栏 / 头部 / 正文 / 附件 / 按钮） |
| `qml/Theme.qml` | 颜色与尺寸 token |

## 提交前

- 不要提交生成物；截图放 `docs/screenshots/` 时才提交。
- 更新 `docs/agent-api.md` 当方法有变更；更新 `README.md` 当使用方式有变更。
- 保持 `--no-agent` 截图干净：主界面截图里不应出现 Agent 状态浮标。
