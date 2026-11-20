# Agent API

见信内置一个 **本地 JSON-RPC 2.0** 服务，Agent 与界面共享同一套数据和撤销栈。三种接入方式：

1. 直接连 Unix socket（newline-delimited JSON）；
2. `dearline-cli`（推荐，自动发现 socket，支持 `--json`）；
3. `dearline-mcp`（MCP stdio，供支持 MCP 的 Agent 使用）。

## 传输与发现

- Socket：`$XDG_RUNTIME_DIR/dearline/agent.sock`（目录权限 0700，仅本用户可访问）。
- 运行时信息：`$XDG_RUNTIME_DIR/dearline/agent.json`

```json
{
  "app": "dearline",
  "version": "0.1.0",
  "apiVersion": 1,
  "pid": 12345,
  "socket": "/run/user/1000/dearline/agent.sock",
  "dataDir": "/home/xzl/.local/share/Dearline",
  "startedAt": "2026-11-19T11:30:00+08:00"
}
```

- 请求/响应：一行一个 JSON 对象，`\n` 分隔。
- 也可用 `--socket <path>` 启动到自定义路径；CLI 支持 `DEARLINE_SOCKET` 环境变量。

## 协议

请求：

```json
{"jsonrpc":"2.0","id":1,"method":"mail.list","params":{"folder":"inbox","unread":true,"limit":20}}
```

成功：

```json
{"jsonrpc":"2.0","id":1,"result":{"mails":[],"count":0,"folder":"inbox"}}
```

失败：

```json
{"jsonrpc":"2.0","id":1,"error":{"code":404,"message":"找不到邮件: xxx"}}
```

错误码：`-32700` JSON 解析失败、`-32600` 非法请求、`-32601` 未知方法、`-32602` 参数错误、`404` 找不到邮件、`409` 无可撤销操作、`500/503` 内部或界面未就绪。

### 事件

`activity.subscribe` 之后，该连接会收到通知（无 `id`）：

```json
{"jsonrpc":"2.0","method":"activity","params":{"id":"a-12","time":"11:36","actor":"agent","action":"archive","summary":"已归档 1 封邮件","undoable":true}}
```

`dearline-cli watch` 即基于此实现。

## 方法

| 方法 | 参数 | 说明 |
| --- | --- | --- |
| `system.ping` | — | 健康检查 |
| `system.capabilities` | — | 方法、参数、示例、socket、agent 指引；`build` 为构建标记（git 短哈希 + 构建时间），用于确认当前运行的构建 |
| `folder.list` | — | 文件夹/标签、计数、未读数 |
| `mail.list` | `folder`, `unread`, `query`, `limit`, `offset`, `account` | 列表（不含正文；每行带 `threadCount` / `threadUnread`；`account` 省略为当前账户） |
| `mail.get` | `id` | 单封邮件（含正文、附件元数据） |
| `mail.thread` | `id` | 同一会话的全部邮件 |
| `mail.source` | `id` | 查看原文：优先返回收取时保存的完整原始 MIME（保留真实邮件头），历史邮件缺少原文时才由本地数据重建 |
| `mail.export` | `id`, `path` | 导出 `.eml` |
| `mail.search` | `query`, `limit`, `account` | 全局搜索（支持语法，见下） |
| `mail.send` | `to`, `subject`, `body`, `attachments`, `html?`, `cc?` | 发信；附件为 `[{name,mime,size,path}]` 或路径数组，**每个附件必须有可读的 `path`**（缺路径/读不到会返回错误、不进入 SMTP，避免发出同名 0 字节文件）；`html:true` 时用 multipart/alternative 同时发送 HTML 版本；`cc` 支持字符串或数组；纯文本正文以 inline 7bit/quoted-printable 发送；配置 SMTP 时进入后台发件箱 |
| `mail.retrySend` | `id?` | 重新发送发送失败的邮件（`id` 省略则重试全部），返回 `requeued` 数量 |
| `mail.reply` | `id`, `body`, `all?`, `list?` | 回复，原邮件会标为已读；`all:true` 带上原 Cc；`list:true` 用 `List-Post`/`Reply-To` 回复列表 |
| `mail.forward` | `id`, `to`, `body` | 转发；收到的邮件会从本地保存的原始 MIME 中取出附件内容再转发 |
| `mail.archive` | `ids` | 归档 |
| `mail.trash` | `ids` | 移入回收站（可撤销） |
| `mail.delete` | `ids` | 永久删除（可撤销） |
| `mail.emptyTrash` | — | 清空当前账户回收站，返回删除数量（可撤销） |
| `mail.move` | `ids`, `folder` | 移动到 inbox/drafts/sent/archive/trash/spam |
| `mail.star` | `ids`, `starred` | 加/取消星标；IMAP 账户会把 `\Flagged` 回写服务器 |
| `mail.markRead` | `ids`, `read` | 已读/未读；IMAP 账户会回写服务器（单次最多 20 封） |
| `mail.label` | `id`, `label`, `add` | 增删标签（内置或自定义 id）；未知邮件或标签返回 404 |
| `label.list` | — | 标签与使用数量 |
| `label.create` | `name` | 新建标签，返回 `id` |
| `label.delete` | `id` | 删除标签并从邮件移除 |
| `account.list` | — | 账户列表、当前账户与邮件/待办计数 |
| `account.create` | `name`, `email`, `color?`, `switch?` | 新建本地账户 |
| `account.update` | `id`, `name?`, `email?`, `color?`, CalDAV 字段, `imapHost?`, `imapPort?`, `imapSecurity?`, `imapFolder?`, `smtpHost?`, `smtpPort?`, `smtpSecurity?`, `username?`, `password?`, `mailSyncEnabled?` | 修改账户、CalDAV 与 IMAP/SMTP 配置 |
| `account.delete` | `id` | 删除空账户（仍有邮件/待办时拒绝） |
| `account.switch` | `id` | 切换当前账户 |
| `account.sync` | `id` | 触发该账户的 CalDAV 待办同步（异步，结果通过 Toast/活动反馈） |
| `account.mailSync` | `id` | 通过 IMAP 拉取该账户收件箱（异步） |
| `account.mailSyncAll` | — | 按顺序把全部启用 IMAP 的账户收一遍（异步，不并发；结束后汇总提示） |
| `todo.list` | `account?`, `completed?` | 列出待办，省略 `completed` 为全部 |
| `todo.get` | `id` | 读取单个待办 |
| `todo.create` | `title`, `due?`, `notes?`, `mailId?`, `priority?`, `account?` | 新建待办；`mailId` 可从邮件派生 |
| `todo.update` | `id`, `title?`, `due?`, `notes?`, `priority?`, `completed?`, `mailId?`, `account?` | 修改待办 |
| `todo.complete` | `id`, `completed?` | 完成 / 重新打开 |
| `todo.delete` | `id` | 删除待办 |
| `draft.save` | `id?`, `to`, `subject`, `body`, `attachments`, `html?`, `cc?` | 新建或更新草稿；`html:true` 保存 HTML 格式草稿；`cc` 支持字符串或数组；数据库写入失败时返回 JSON-RPC 错误而不是成功 + 空 id |
| `settings.get` | — | 签名、会话视图、排序、自动收信、`richText`/`monospace`/`noWrap`（阅读区选项）、`syncLimit`（每次收信数量）、标签、`assistantCommand`、`aiBaseUrl`、`aiModel`、`aiApiKeyConfigured`（不返回 Key 明文） |
| `settings.set` | `signature?`, `threaded?`, `sort?`, `autoSync?`, `richText?`, `monospace?`, `noWrap?`, `syncLimit?`, `assistantCommand?`, `aiApiKey?`, `aiBaseUrl?`, `aiModel?` | 修改设置；`aiApiKey` 留空保持现有 Key，`aiBaseUrl` 可空（默认 OpenAI 官方地址），填好 Key 后 AI 优先直连 `/chat/completions` |
| `ui.state` | — | 当前文件夹、搜索、选中邮件、会话、浮层状态；含 `mailAutoSync`、`mailRichText`、`mailSyncing`、`mailSyncError`、`smtpSending`、`pendingOutbox`、`failedSends` 便于判断收发是否在进行 |
| `ui.select` | `id` | 在界面中展示邮件（不标已读） |
| `ui.folder` | `folder` | 切换文件夹（会清空搜索） |
| `ui.search` | `query` | 在界面中搜索 |
| `ui.view` | `threaded?`, `sort?` | 会话聚合与排序（0 日期↓ / 1 日期↑ / 2 发件人 / 3 主题） |
| `ui.compose` | `to`, `subject`, `body` | 打开写邮件窗口并预填 |
| `ui.attachCompose` | `path` | 给当前写邮件窗口添加附件 |
| `ui.openDraft` | `id` | 在写邮件窗口续写草稿；只能打开 `drafts` 文件夹里的邮件，收件箱等原件会被拒绝（防止 Agent 把原件原地发送） |
| `ui.labels` | `open` | 打开/关闭标签面板 |
| `ui.sendCompose` | — | 发送当前写邮件窗口中预填的内容 |
| `ui.dismiss` | — | 关闭所有浮层 |
| `ui.agentPanel` | `open` | 打开/关闭 Agent 活动面板 |
| `ui.settings` | `open` | 打开/关闭设置 |
| `ui.todo` | `open` | 打开/关闭待办视图 |
| `ui.convertToTodo` | — | 把当前选中邮件转为待办 |
| `ui.toast` | `text` | 界面提示 |
| `ui.screenshot` | `path?` | 把当前窗口写成 PNG，返回路径/尺寸 |
| `assistant.draftReply` | `id?` | 调用本机 Agent 为当前/指定邮件起草回信（异步，返回 accepted） |
| `assistant.translate` | `id?` | 调用本机 Agent 翻译当前/指定邮件（异步） |
| `assistant.result` | — | 读取 AI 助手状态：visible/busy/title/status/result/action/command |
| `assistant.apply` | — | 把 AI 草稿写入回复编辑器，或复制译文 |
| `assistant.close` | — | 关闭 AI 结果窗口 |
| `activity.list` | `limit` | 最近操作（含 actor） |
| `activity.subscribe` | — | 订阅事件通知 |
| `undo` | — | 撤销最近一次修改 |

`assistant.*` 优先使用设置中的 OpenAI-compatible API（`aiApiKey` + `aiBaseUrl`（可空）+ `aiModel`）；未配置 API Key 时才通过本机外部 Agent 生成：默认自动探测 `pi`（`--print --no-tools`）、`hermes`（`-z --ignore-rules`）或 `claude`，也可用 `DEARLINE_ASSISTANT_CMD` 指定命令模板。API Key 只保存在本机数据目录（界面掩码、不写日志）；生成结果先进入预览窗口，不会自动发送。

`to`/`ids` 既接受数组也接受逗号分隔字符串。所有写操作都会产生活动记录，`actor` 为 `agent`。标签 CRUD 不进入撤销栈（活动记录 `undoable=false`），给邮件加/删标签仍可撤销。



### IMAP / SMTP

账户可同时配置收信与发信：

```json
{"jsonrpc":"2.0","id":1,"method":"account.update","params":{
  "id":"a-xxxxxxxx",
  "imapHost":"imap.example.com",
  "imapPort":993,
  "imapSecurity":"ssl",
  "imapFolder":"INBOX",
  "smtpHost":"smtp.example.com",
  "smtpPort":465,
  "smtpSecurity":"ssl",
  "username":"me@example.com",
  "password":"app-token",
  "mailSyncEnabled":true
}}
```

然后调用 `account.mailSync` 拉取收件箱。安全选项为 `ssl`（隐式 TLS）、`starttls`、`none`。

`account.mailSync` 是异步的：返回 `{"syncing":true}` 即已开始，结果通过 Toast 与 `ui.state.mailSyncing` 反映。只拉取最近 30 封、且跳过本地已存在的 UID。`account.mailSyncAll` 会把全部启用 IMAP 的账户按顺序各收一次（不并发），界面上的「立即收信（全部）」走同一路径。

- 收件：只拉取 INBOX 最近 30 封，按 IMAP UID / Message-ID 去重；解析 MIME 纯文本/HTML/附件元数据。
- 发信：`mail.send` / 回复 / 转发会先写入已发送并发件箱；后台 SMTP 投递后把 `smtpStatus` 从 `pending` 改为 `sent` 或 `failed`，失败原因写在 `smtpError`。
- 重试：`mail.retrySend` 把 `failed` 的邮件改回 `pending` 并立即触发发件箱；界面里「已发送」的失败条/阅读区横幅也调用同一路径。
- 当前不包含 IDLE 推送、POP3、OAuth2、远端删除传播；附件不落盘。
- 密码/令牌明文保存在本地 SQLite，数据目录权限 0700。

### 待办与账户

待办按账户隔离；`todo.list` 省略 `account` 时使用当前账户。`todo.create` 传 `mailId` 时自动继承该邮件的账户与 `threadId`；也可以用 `ui.convertToTodo` 直接转换当前选中的邮件。

```json
{"jsonrpc":"2.0","id":1,"method":"todo.create","params":{
  "title":"整理评审纪要",
  "due":"2026-11-21T18:00:00+08:00",
  "priority":2,
  "mailId":"m-1001"
}}
```

首次使用 CalDAV 同步时，先创建账户并写入日历集合地址（需要包含具体日历，暂不做 PROPFIND 发现）：

```json
{"jsonrpc":"2.0","id":1,"method":"account.update","params":{
  "id":"a-xxxxxxxx",
  "syncUrl":"https://caldav.example.com/user/calendar/",
  "syncUser":"user",
  "syncPassword":"app-token",
  "syncEnabled":true
}}
```

然后调用 `account.sync`。同步语义：

- REPORT 拉取远端 VTODO，按 UID 合并；
- 本地 `dirty` 且更新时间不早于远端时保留本地，否则采用远端；
- 本地有变更的任务逐个 PUT，成功后在任务上记录 `etag` / `href`；
- 目前不传播远端删除，也不做后台自动轮询；
- 密码/令牌明文保存在本地 SQLite，数据目录权限为 0700。

### 搜索语法

```text
from:张璐
subject:"设计评审"
has:attachment
is:unread is:starred
label:项目
folder:archive
```

- 支持 `from:` `to:` `subject:` `body:` `label:` `folder:`
- `has:attachment`、`is:unread`、`is:read`、`is:starred`
- 引号包住含空格的短语；剩余文本按全文匹配（主题/正文/发件人/收件人）
- `label:` 同时接受标签 id 与显示名
- 搜索默认排除垃圾邮件与回收站；`folder:` 可显式指定
- 删除是两段式：`mail.trash` 移入回收站（侧边栏「回收站」可查看），在回收站里再删才永久删除（`mail.delete`），两步都可 `undo`
- 界面对 `mail.emptyTrash` 与回收站内的永久删除会先弹确认框；agent 调用不弹框，直接执行（仍可 undo）

## CLI 示例

```bash
dearline-cli status
dearline-cli folders
dearline-cli list --folder inbox --unread --limit 10
dearline-cli search 评审
dearline-cli read m-1001 --json
dearline-cli select m-1002
dearline-cli star m-1003
dearline-cli archive m-1004
dearline-cli move archive m-1005
dearline-cli reply m-1001 --body "收到，周五见。"
dearline-cli send --to a@b.com --subject "Hi" --body "正文，或从 stdin 读入"
dearline-cli ui-search 设计
dearline-cli labels
dearline-cli label-create 待办
dearline-cli label l-xxxx m-1002
dearline-cli thread m-1001
dearline-cli view --threaded --sort 2
dearline-cli source m-1001
dearline-cli export m-1001 /tmp/m1001.eml
dearline-cli draft m-1009
dearline-cli compose --to a@b.com --subject Hi --attach /tmp/spec.txt
dearline-cli rpc ui.screenshot '{"path":"/tmp/ui.png"}'
dearline-cli todo
dearline-cli todo-add "整理评审纪要" --due 2026-11-21T18:00:00+08:00 --priority 2
dearline-cli todo-done t-xxxxxxxx
dearline-cli todo-delete t-xxxxxxxx
dearline-cli accounts
dearline-cli account-add 工作室 work@studio.design
dearline-cli account-use a-xxxxxxxx
dearline-cli account-sync a-xxxxxxxx
dearline-cli mail-sync a-xxxxxxxx
dearline-cli activity --count 10
dearline-cli undo
dearline-cli watch
```

`send`/`reply`/`forward` 省略 `--body` 时从 stdin 读取，便于管道：

```bash
echo "正文" | dearline-cli send --to a@b.com --subject "Hi"
```

## MCP

`dearline-mcp` 从 stdin 读取 MCP 消息，把工具调用转发给正在运行的见信：

```json
{
  "mcpServers": {
    "dearline": { "command": "dearline-mcp" }
  }
}
```

工具：`list_folders`, `list_mail`, `read_mail`, `search_mail`, `send_mail`, `reply_mail`, `forward_mail`, `archive_mail`, `trash_mail`, `empty_trash`, `star_mail`, `mark_read`, `move_mail`, `label_mail`, `list_labels`, `create_label`, `thread`, `get_source`, `set_signature`, `get_settings`, `set_view`, `set_auto_sync`, `retry_send`, `select_mail`, `get_state`, `open_compose`, `screenshot`, `list_accounts`, `list_todos`, `create_todo`, `complete_todo`, `delete_todo`, `sync_account`, `sync_mail`, `sync_all_mail`, `convert_to_todo`, `undo`。

## Agent 建议流程

1. `system.capabilities` → 确认方法与参数。
2. `folder.list` + `mail.list` → 了解邮箱现状（不要猜 id）。
3. `mail.get` → 读取正文后再决定回复内容。
4. 修改类操作一次只做一件事，观察返回与 `activity.list`。
5. 需要用户确认时，用 `ui.select` / `ui.compose` 把上下文展示到界面。
6. 误操作立即 `undo`。

## 安全

- Socket 位于 0700 的运行时目录，仅当前用户可读写；服务不监听 TCP。
- 附件不会被执行；`ui.screenshot` 只写本地路径。
- CalDAV 密码/令牌只能通过本地账户设置或 `account.update` 写入，保存在本地 SQLite；数据目录限制为当前用户读写，但没有系统钥匙串加密。
- Agent 的修改与人工操作等价，都会写入活动日志并进入撤销栈。
