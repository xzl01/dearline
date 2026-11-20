# 见信 Dearline 0.1.0 交付说明

本文档面向验收/接手：怎么装、怎么配、验收到什么程度、还剩哪些已知限制。

## 1. 交付物

| 文件 | 说明 |
| --- | --- |
| `Dearline-0.1.0-macOS-arm64-<哈希>.zip` | 解压后把 `Dearline.app` 拖进「应用程序」或直接双击运行 |
| `Dearline-0.1.0-macOS-arm64-<哈希>.pkg` | 双击安装，装到 `/Applications/Dearline.app` |
| `Dearline-0.1.0-macOS-arm64.zip` / `.pkg` | 同上，稳定文件名，总是指向最近一次构建 |
| `Dearline.app` | 未压缩的应用本体，便于直接运行/调试 |

- 架构：Apple Silicon（arm64），最低 macOS 14.4（与 Qt 6.12 官方 macOS 框架的最低版本一致）。打包时会把 universal 二进制裁剪为 arm64-only，并只保留实际用到的 QML 模块/framework。带 Qt WebEngine 的安装包约 126MB（解压后约 350MB，主要是 Chromium）；如果构建时关闭 WebEngine（`-DDEARLINE_WEBENGINE=OFF`）则约 17MB/48MB。脚本会校验主程序 minos，并要求分发包在清空环境变量后通过界面自检与 TLS 后端检查。
- 签名：ad-hoc 签名、未公证。首次打开若提示“无法验证开发者”，在 Finder 里 **右键 → 打开**，或执行 `xattr -cr Dearline.app`。
- 包内 `Contents/Resources/build-info.txt` 记录构建哈希与时间，与文件名里的哈希一致。

## 2. 首次配置

1. 启动后是空邮箱，点「添加邮箱账户」。
2. 填账户名称、邮箱地址，再填服务器（可以在同一个对话框里填 IMAP/SMTP）：
   - IMAP 服务器 / 端口 / 加密：例如 `imap.gmail.com` / `993` / SSL/TLS；163 常用 `imap.163.com` / `993` / SSL/TLS。
   - SMTP 服务器 / 端口 / 加密：例如 `smtp.gmail.com` / `465` / SSL/TLS。
   - 用户名一般是完整邮箱地址；密码处填**应用专用密码 / 授权码**，不是网页登录密码：
     - Gmail：Google 账号 → 安全性 → 两步验证 → 应用专用密码。
     - 163/126：设置 → POP3/SMTP/IMAP → 开启 IMAP → 获取授权码。
     - QQ 邮箱：设置 → 账户 → 开启 IMAP/SMTP → 获取授权码。
   - 可以先点「测试连接」验证握手与认证，再保存。
3. 保存后会立刻收一次信，之后默认每 5 分钟自动收一次（可在 设置 → 收信 → 自动收信 关闭）。
4. 只填名称和邮箱、不填服务器也能保存为本地账户，稍后在「邮件同步设置」里补服务器。

## 3. Agent 接入（本机）

程序启动后会写 `$XDG_RUNTIME_DIR/dearline/agent.json`（socket / pid / dataDir），也可以直接用命令行：

```bash
./dearline-cli status                 # 连接状态
./dearline-cli caps                   # 列出全部方法与参数
./dearline-cli list --unread
./dearline-cli send --to a@b.com --subject hi --body hello
./dearline-cli rpc ui.screenshot '{"path":"/tmp/ui.png"}'
./dearline-cli rpc account.mailSyncAll '{}'
```

MCP 客户端（Claude Desktop、Codex 等）可以这样接：

```json
{
  "mcpServers": {
    "dearline": { "command": "dearline-mcp" }
  }
}
```

完整方法列表与参数见 [agent-api.md](agent-api.md)。

## 4. 验收清单

| 验收项 | 状态 | 说明 |
| --- | --- | --- |
| 冷启动 | ✅ 自动化 | `ui_check`：顶栏 70 / 侧栏 270 / 列表 460 / 关键组件齐全 |
| macOS 分发包启动 | ✅ 自动验收 | 打包脚本在清空环境变量后直接运行包内 app：界面自检通过、`--ssl-check` 报告 TLS 后端可用、主程序 minos=14.4 |
| Linux 标准 Qt 启动 | ✅ 自动验收 | 只暴露 Qt 官方 QML 模块（不含 DTK）时 `--self-check` 通过；不再依赖 Chameleon |
| 18 个界面状态 | ✅ 自动化 | `ui_states`：全部状态渲染无 QML 警告、无 TypeError |
| 空邮箱引导 | ✅ 截图 | 主界面空状态给 3 步引导与「添加邮箱账户」 |
| 添加账户 / 测试连接 | ✅ 自动化 | E2E 走 Agent API 建账户；「测试连接」有单元测试 |
| IMAP 收信 / 解析 | ✅ 自动化 | E2E 假服务器：2 封邮件、主题 MIME 解码、未读 FLAGS、正文入库 |
| 已读 / 星标回写 | ✅ 自动化 | E2E 断言服务器收到 `+FLAGS (\Seen)` / `+FLAGS (\Flagged)` |
| 中文编码邮件 | ✅ 自动化 | GBK 正文/标题、ISO-8859-1、HTML 实体与分段均有单元测试（Qt 无 ICU 时用 iconv） |
| 中文附件名 | ✅ 自动化 | RFC 2231 与 RFC 2047 两种写法的解析 + 构建往返测试 |
| HTML / 纯文本切换 | ✅ 自动化 | E2E `html-mail`：正文默认按 HTML 排版、bodyHtml 入库、脚本清洗、`settings.set richText` 切纯文本；阅读区「…」菜单同一开关 |
| 写信格式切换 | ✅ 自动化 | 写信窗口底部「纯文本 / HTML」；E2E happy 断言 SMTP 收到 `multipart/alternative` 且含 `text/plain` + `text/html` |
| 纯文本 inline 发送 | ✅ 自动化 | ASCII 以 7bit、非 ASCII 以 quoted-printable 发送，补丁无需 base64（`tst_mime` + patchwork 真实补丁样本） |
| Cc / 回复全部 Cc | ✅ 自动化 | 写信「抄送」；`tst_core` 回复全部带 Cc；E2E 断言 SMTP RCPT TO 包含 Cc 收件人 |
| 邮件列表回复 | ✅ 自动化 | 解析 Reply-To/List-Id/List-Post；「回复列表」菜单 + Agent `list:true`；E2E 断言回到 List-Post 地址 |
| 正文复制 / 等宽 / 不折行 | ✅ 自动化 | 阅读区 TextEdit 可选中复制；「等宽字体」「不自动换行」「复制正文」菜单；`tst_core` 持久化断言 + 补丁截图 |
| 收信数量可调 | ✅ 自动化 | 设置页 30/100/200；Agent `settings.set syncLimit`（10–500）；收件箱「加载更早邮件」每次 +100 至 500；`tst_core` 断言 |
| 已发送副本回写 | ✅ 自动化 | 发送成功后尽力 `APPEND` 到服务器 Sent（`tst_imap` mock LIST/APPEND + E2E 命令断言），失败只记日志 |
| 列表邮件规范 | ✅ 自动化 | Message-ID 用账户域名（E2E 断言）、列表邮件 `On … wrote:` 英文引用（`tst_core`）、无 Content-Type 默认 text/plain（`tst_mime`） |
| SMTP 认证方式 | ✅ 自动化 | AUTH LOGIN 与 AUTH PLAIN 自动选择（mock 服务器只给 PLAIN 时通过） |
| SMTP 发信 | ✅ 自动化 | E2E 假服务器收到 MIME，主题/正文/收件人/发件人正确 |
| 发送失败与重试 | ✅ 自动化 | `smtp-auth-fail` 场景：失败可见 → 修凭据 → 重试成功 |
| 多账户收信 | ✅ 自动化 | 自动收信一轮按顺序收完；手动「全部收信」同样验证 |
| 待办 / 搜索 / 标签 / 撤销 | ✅ 自动化 | `tst_core` / `tst_search` / `tst_types` |
| 键盘快捷键 | ✅ 人工核对 | 见 README「键盘快捷键」 |
| 无障碍（AX） | ✅ 真机核对 | 主要控件带名称并可 `AXPress`；真机验证打开写信/邮件 |
| 打包与签名 | ✅ 自动化 | `codesign --verify --deep --strict` 通过；zip/pkg 均生成 |
| **真实邮箱收发** | ⏳ 需账号 | 协议用法/握手/认证帧已用真实服务器验证，成功路径需要一枚应用专用密码 |

## 5. 自动化验证矩阵

```bash
ctest --test-dir build-mac12 --output-on-failure   # 12 个目标、160 个用例
python3 scripts/e2e-local.py --build-dir build-mac12
python3 scripts/e2e-local.py --build-dir build-mac12 --scenario smtp-auth-fail
python3 scripts/e2e-local.py --build-dir build-mac12 --scenario multi-account-auto
python3 scripts/e2e-local.py --build-dir build-mac12 --scenario manual-sync-all
```

| 目标 | 内容 |
| --- | --- |
| `core` / `search` / `types` / `mime` | 存储、搜索、模型、MIME 编解码 |
| `imap` / `smtp` / `sync` / `transport` | 协议帧、发件箱、CalDAV、JSON-RPC 传输 |
| `qml_load` | QML 能加载并出图 |
| `ui_check` | 关键组件存在且尺寸/位置符合设计稿（写邮件按钮、侧栏、列表、阅读区） |
| `qml_api` | QML→C++ 方法/属性/信号契约检查 |
| `ui_states` | 18 个界面状态渲染无警告 |

另外用 ASAN+UBSAN 构建跑过单元测试与 E2E，无报告（见 `docs/` 与提交记录）。

## 6. 已知限制

- IMAP 只同步 INBOX 最近 30 封；不含 IDLE 实时推送、POP3、OAuth2（只支持密码/应用专用密码）。
- 本地删除/归档/移动/星标中，已读与星标会回写服务器；**删除与移动不会传播到服务器**（服务器上仍保留原邮件，本地会记录删除墓碑避免重新下载）。
- SMTP 失败不会自动重试，UI 提供「重试发送」（Message-ID 固定，重试不会产生重复邮件）。发件箱只投递 `smtpStatus=pending` 且仍在「已发送」文件夹、且投递版本匹配的邮件；发送前会写数据目录的 `smtp-inflight.log`，若进程在等待服务器结果时退出，重启会把该邮件标为“结果未知，请确认后重试”，而不是自动重发；SMTP 已接收但本地状态写盘失败时写 `smtp-accepted.log`，重启后补记 sent。
- 账号密码/授权码以明文保存在本地 SQLite，数据目录权限 0700；请自行评估本机安全。
- 待办提醒为应用内 Toast，应用关闭时不会发系统通知。
- macOS 包为 ad-hoc 签名、未公证。
- HTML 正文优先用 Qt WebEngine（Chromium）渲染，完整支持邮件 CSS/class/表格/远程图片/链接；构建时没有同版本 WebEngine 模块则退回 Qt 富文本。远程图片默认加载（会加载跟踪像素）；脚本、事件属性、CSS `@import` 会在入库前清洗；页面没有邮件脚本，WebEngine 的 JS 仅用于测量正文高度。AI 助手优先使用设置中的 OpenAI-compatible API（Base URL 可空、默认 OpenAI；Key 仅保存在本机 SQLite，界面掩码显示），未配置 Key 时回退到外部 `pi` / `hermes` / `claude` 命令；Pi 默认不带工具（`--no-tools`），Hermes 保留用户模型配置，结果只预览，用户确认后才写入回信或复制。没有安装 Agent 时可在启动环境设置 `DEARLINE_ASSISTANT_CMD`。

ad-hoc 分发的 Chromium helper 无法启用 macOS sandbox，因此 WebEngine 以 `QTWEBENGINE_DISABLE_SANDBOX=1` 运行（这是无 Developer ID 签名下的限制，内容仍经过清洗）。长回复/多层引用的 HTML 会保留到 16MB（Qt 富文本回退仍限制 256KB），超过 1.5MB 时写入临时 HTML 文件交给 `file://` 加载，避免 WebEngine `loadHtml` 的约 2MB 限制；多层 `blockquote` 的缩进和边框会拍平，WebEngine 正文高度超过可视区时改为内部滚动，避免 Chromium 的 16k 表面高度限制。
- HTML 发送由纯文本生成简单 HTML（段落、换行、自动链接），不是富文本编辑器。
- 只支持手动配置的 IMAP/SMTP；Outlook/Microsoft 365 的 OAuth 登录不在范围内。
- Linux kernel 列表：已支持 inline 纯文本、Cc、回复列表、正文复制/等宽不折行、收信数量可调/加载更早邮件、Sent 目录追加、账户域名 Message-ID、英文引用模板；仍缺 IDLE 实时推送、列表过滤规则/归档，见 [docs/lkml.md](lkml.md)。

## 7. 故障排查

| 现象 | 处理 |
| --- | --- |
| 收信失败 | 顶栏「收信失败」点开当前账户的邮件设置；设置页会显示上次失败原因 |
| 认证被拒 | Gmail/163/QQ 需要应用专用密码或授权码；确认服务商后台已开启 IMAP/SMTP |
| 想看协议细节 | 用 `--log /tmp/dearline.log` 启动；日志会打印 IMAP/SMTP 命令与结果，账号密码已脱敏成 `***` |
| 发件箱提示“上次发送结果未知” | 上次进程在等待 SMTP 确认时退出；邮件可能已被服务器接收，请先检查收件人是否收到，再决定是否在界面重试 |
| 数据在哪 | 默认 `~/Library/Application Support/Dearline`（macOS）或 `~/.local/share/Dearline`（Linux），库文件 `mail.db` |
| 想清空重来 | 启动加 `--reset`，或直接删除数据目录（会删掉全部本地邮件与账户） |
| Agent 连不上 | 看程序启动日志里的 `agent socket: ...`，或检查 `$XDG_RUNTIME_DIR/dearline/agent.json` |
