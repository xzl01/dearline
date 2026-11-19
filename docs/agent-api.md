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
| `system.capabilities` | — | 方法、参数、示例、socket、agent 指引 |
| `folder.list` | — | 文件夹/标签、计数、未读数 |
| `mail.list` | `folder`, `unread`, `query`, `limit`, `offset` | 列表（不含正文；每行带 `threadCount` / `threadUnread`） |
| `mail.get` | `id` | 单封邮件（含正文、附件元数据） |
| `mail.thread` | `id` | 同一会话的全部邮件 |
| `mail.source` | `id` | 原始邮件（头信息 + 正文） |
| `mail.export` | `id`, `path` | 导出 `.eml` |
| `mail.search` | `query`, `limit` | 全局搜索（支持语法，见下） |
| `mail.send` | `to`, `subject`, `body`, `attachments` | 发信；附件为 `[{name,mime,size,path}]` 或路径数组 |
| `mail.reply` | `id`, `body`, `all` | 回复，原邮件会标为已读 |
| `mail.forward` | `id`, `to`, `body` | 转发 |
| `mail.archive` | `ids` | 归档 |
| `mail.trash` | `ids` | 移入垃圾邮件 |
| `mail.delete` | `ids` | 永久删除 |
| `mail.move` | `ids`, `folder` | 移动到 inbox/drafts/sent/archive/trash/spam |
| `mail.star` | `ids`, `starred` | 星标 |
| `mail.markRead` | `ids`, `read` | 已读/未读 |
| `mail.label` | `id`, `label`, `add` | 增删标签（内置或自定义 id）；未知邮件或标签返回 404 |
| `label.list` | — | 标签与使用数量 |
| `label.create` | `name` | 新建标签，返回 `id` |
| `label.delete` | `id` | 删除标签并从邮件移除 |
| `draft.save` | `id?`, `to`, `subject`, `body`, `attachments` | 新建或更新草稿 |
| `settings.get` | — | 签名、会话视图、排序、标签 |
| `settings.set` | `signature?`, `threaded?`, `sort?` | 修改设置 |
| `ui.state` | — | 当前文件夹、搜索、选中邮件、会话、浮层状态 |
| `ui.select` | `id` | 在界面中展示邮件（不标已读） |
| `ui.folder` | `folder` | 切换文件夹（会清空搜索） |
| `ui.search` | `query` | 在界面中搜索 |
| `ui.view` | `threaded?`, `sort?` | 会话聚合与排序（0 日期↓ / 1 日期↑ / 2 发件人 / 3 主题） |
| `ui.compose` | `to`, `subject`, `body` | 打开写邮件窗口并预填 |
| `ui.attachCompose` | `path` | 给当前写邮件窗口添加附件 |
| `ui.openDraft` | `id` | 在写邮件窗口续写草稿 |
| `ui.labels` | `open` | 打开/关闭标签面板 |
| `ui.sendCompose` | — | 发送当前写邮件窗口中预填的内容 |
| `ui.dismiss` | — | 关闭所有浮层 |
| `ui.agentPanel` | `open` | 打开/关闭 Agent 活动面板 |
| `ui.settings` | `open` | 打开/关闭设置 |
| `ui.toast` | `text` | 界面提示 |
| `ui.screenshot` | `path?` | 把当前窗口写成 PNG，返回路径/尺寸 |
| `activity.list` | `limit` | 最近操作（含 actor） |
| `activity.subscribe` | — | 订阅事件通知 |
| `undo` | — | 撤销最近一次修改 |

`to`/`ids` 既接受数组也接受逗号分隔字符串。所有写操作都会产生活动记录，`actor` 为 `agent`。标签 CRUD 不进入撤销栈（活动记录 `undoable=false`），给邮件加/删标签仍可撤销。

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
- 搜索默认排除垃圾邮件与已删除；`folder:` 可显式指定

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

工具：`list_folders`, `list_mail`, `read_mail`, `search_mail`, `send_mail`, `reply_mail`, `forward_mail`, `archive_mail`, `trash_mail`, `star_mail`, `mark_read`, `move_mail`, `label_mail`, `list_labels`, `create_label`, `thread`, `get_source`, `set_signature`, `select_mail`, `get_state`, `open_compose`, `screenshot`, `undo`。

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
- Agent 的修改与人工操作等价，都会写入活动日志并进入撤销栈。
