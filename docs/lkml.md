# Linux Kernel 邮件列表（LKML）适用性检查

结论：**当前版本不适合直接用于 Linux kernel 邮件列表的日常收发与 patch 提交**。
阅读普通列表邮件（纯文本、引用、补丁正文）基本可用；但"发补丁给列表"这条工作流有 3 个硬阻塞点，另有若干体验缺口。

检查时间：2026-11-20 · 构建 `d7600f3`
样本：
- 真实内核补丁邮件：patchwork.kernel.org 上的 `[PATCH v3 2/2] PCI/ATS: Disable ATS when ACS TB is set upstream`（linux-acpi 列表，Content-Type: text/plain; charset=utf-8; 7bit，含 `List-Id` / `List-Post` / `In-Reply-To` / `References`）
- 真实列表回复：marc.info 上 linux-kernel 的 `Re: [PATCH v4] sched/fair: ...`（带 `> ` 引用与多级缩进）

![内核补丁邮件在阅读区的渲染](screenshots/lkml-patch.png)

## 修复进展（2026-11-20）

初检的三个硬阻塞点（P0）已经修复，构建 `156 用例` 全部通过：

| P0 项 | 状态 | 实现 |
| --- | --- | --- |
| 外发正文 base64 | ✅ 已修复 | 纯文本以 7bit inline 发送（全 ASCII）；非 ASCII 自动 quoted-printable；只有 >998 字符的极端长行才退回 base64；HTML 模式仍是 multipart/alternative |
| 无 Cc / 回复全部丢 Cc | ✅ 已修复 | 写信增加「抄送」输入；`MailStore::send/sendDraft/saveDraft`、Agent `mail.send`/`draft.save`、MCP `send_mail` 全链路支持 cc；回复全部保留原 Cc；SMTP 信封收件人包含 Cc |
| 无回复列表 | ✅ 已修复 | 解析 `Reply-To` / `List-Id` / `List-Post`；普通回复优先 Reply-To；阅读区「…」菜单新增「回复列表」（List-Post 优先）；Agent `mail.reply` 支持 `list: true` |

回归：`tst_mime` 新增 inline 7bit / quoted-printable / 列表头 / Cc 头用例；`tst_core` 新增回复目标、回复全部 Cc、列表回复、Cc 持久化用例；E2E happy 场景断言 SMTP 收到 inline 正文、Cc RCPT TO、回复列表地址。

## 可以正常处理的部分

| 能力 | 结果 |
| --- | --- |
| 补丁正文完整解析 | ✅ 真实补丁正文 2490 字节、72 行；`diff --git`、`index`、`@@` hunk、`Signed-off-by`、Tab 缩进都保留 |
| 长主题 / `[PATCH vN M/N]` | ✅ 主题显示正常（列表列会省略号截断，悬停可看完整） |
| 引用与回复排版 | ✅ `> ` 引用可正常显示 |
| 线程聚合 | ✅ 依据 `References` / `In-Reply-To` 合并会话，回复也会带 `In-Reply-To` / `References` |
| 纯文本撰写 | ✅ 写信默认就是纯文本，不会自动带 HTML（适合内核列表规范） |
| 无 HTML 的纯文本邮件 | ✅ 正常显示（另有小问题见下） |

## 初检的硬阻塞点（已修复，保留记录）

1. ~~发信正文被 base64 编码~~ → 纯文本改为 inline（见上方修复进展）。
2. ~~不能填 Cc / 回复全部丢 Cc~~ → 写信 Cc + 回复全部保留 Cc + SMTP 信封 Cc。
3. ~~没有"回复列表"语义~~ → 解析 Reply-To/List-Post/List-Id，菜单「回复列表」与 Agent `list: true`。

## 高优先级体验缺口（影响日常跟进列表）

- ~~补丁不可复制~~ → 阅读区改为可选中 TextEdit，菜单「复制正文」，可直接复制进 git am。
- ~~没有等宽字体 / 不换行选项~~ → 「…」菜单新增「等宽字体」「不自动换行」，补丁按等宽显示、长行不再折行（见截图）。
- **同步容量仍偏小**：默认 30 封，设置页可调 30/100/200（Agent settings.set syncLimit 支持 10–500），收件箱底部「加载更早邮件」每次 +100 至 500；仍无 IDLE 实时推送、服务器端搜索。
- **没有过滤规则 / 列表归档**：不能按 `List-Id`、`[PATCH]` 自动分流到文件夹；IMAP 侧只有单文件夹（`imapFolder`），不能像 KMail/Thunderbird 那样为每个列表建归档目录。⏳ 待做
- ~~发件箱不追加到 IMAP Sent~~ → 发送成功后已尽力 `APPEND` 到服务器 Sent（优先 `\Sent` 特殊用途目录），失败只记日志。
- ~~Message-ID 域是 `@dearline.local`~~ → 改用账户邮箱域名（如 `...@example.com`），与 `git send-email` 一致；没有域名才退回 dearl.local。
- ~~引用风格是中文~~ → 列表邮件（有 `List-Id`/`List-Post`）自动使用内核惯例 `On <date>, <author> wrote:`；普通邮件保持中文模板。
- ~~解析小缺口：无 Content-Type~~ → 按 RFC 2045 默认当 `text/plain` 解析。

## 建议的修复顺序

| 优先级 | 改动 | 状态 |
| --- | --- | --- |
| P0 | 外发正文改为 7bit/8bit inline（纯文本模式不再 base64；HTML 模式保留 multipart/alternative） | ✅ 已完成 |
| P0 | 写信支持 Cc；`send`/`reply`/`replyAll`/`mail.send` 全链路带上；回复全部合并 Cc | ✅ 已完成 |
| P0 | 解析 `Reply-To` / `List-Post` / `List-Id`，增加"回复列表" | ✅ 已完成 |
| P1 | 阅读区正文可选中复制；加"等宽字体 / 不折行"开关；菜单加"复制正文" | ✅ 已完成 |
| P1 | 同步窗口可调（30/100/200，Agent 可设 10–500）；加载更多、IDLE（后续） | ✅ 可调 + 加载更早 / ⏳ IDLE 待做 |
| P2 | 过滤规则（List-Id / 主题正则）、列表专有视图、补丁块高亮 | ⏳ 待做 |
| P2 | 发件箱 IMAP APPEND 到 Sent、Message-ID 用账户域名、英文引用模板 | ✅ 已完成（APPEND 为尽力而为，失败记日志） |

## 结论（P0 修复后）

- **收发普通纯文本列表邮件**：可用；正文可选择复制、等宽/不折行、收信数量可调。
- **作为内核补丁的提交/审阅客户端**：P0 三项 + P1 阅读器与同步数量已修复，**发补丁与审阅补丁的主流程已可用**；剩余：IDLE/加载更多、列表过滤规则、Sent 目录 APPEND 等 P2 体验项。

下一步按 P1 → P2 继续；每项都会补充单元测试/端到端断言，并用 patchwork 取回的真实补丁邮件做回归。

