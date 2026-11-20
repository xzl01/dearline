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

- **补丁不可复制**：阅读区正文是静态 `Text`，不能选中/复制，也没有"复制正文""另存为 .eml/.mbox""复制补丁"操作。内核工作流里最常见的动作就是把补丁从邮件复制到 `git am` / `git apply`，现在做不到。
- **没有等宽字体 / 不换行选项**：正文用主题字体（比例字体）渲染，`diff` 行和长行会被折行，补丁的可读性和复制准确性都受影响（见截图）。
- **同步容量太小**：每次只拉 INBOX 最近 30 封，无 IDLE 实时推送、无分页加载、无服务器端搜索；LKML 每天上千封，30 封窗口几分钟就滚过去了。
- **没有过滤规则 / 列表归档**：不能按 `List-Id`、`[PATCH]` 自动分流到文件夹；IMAP 侧只有单文件夹（`imapFolder`），不能像 KMail/Thunderbird 那样为每个列表建归档目录。
- **发件箱不追加到 IMAP Sent**：只有本地区已发送副本，换客户端看不到自己发出的补丁（对核对 Message-ID / 线程有影响）。
- **Message-ID 域是 `@dearline.local`**：多数列表能接受，但规范做法是用自己域名的 Message-ID；对 patchwork 追踪也不够友好。
- **引用风格是中文**："在 <时间>，<人> 写道：" 而不是内核惯例的 `On <date>, <author> wrote:`，英文列表上略显突兀。
- **解析小缺口**：无 `Content-Type` 头的纯文本邮件（少数列表归档/老邮件）被当成"没有正文"；RFC 2045 的默认值应是 `text/plain`。

## 建议的修复顺序

| 优先级 | 改动 | 状态 |
| --- | --- | --- |
| P0 | 外发正文改为 7bit/8bit inline（纯文本模式不再 base64；HTML 模式保留 multipart/alternative） | ✅ 已完成 |
| P0 | 写信支持 Cc；`send`/`reply`/`replyAll`/`mail.send` 全链路带上；回复全部合并 Cc | ✅ 已完成 |
| P0 | 解析 `Reply-To` / `List-Post` / `List-Id`，增加"回复列表" | ✅ 已完成 |
| P1 | 阅读区正文可选中复制；加"等宽字体 / 不折行"开关；菜单加"复制正文" | ⏳ 待做 |
| P1 | 同步窗口可调（如 200/500 封）、加载更多、IDLE（后续） | ⏳ 待做 |
| P2 | 过滤规则（List-Id / 主题正则）、列表专有视图、补丁块高亮 | ⏳ 待做 |
| P2 | 发件箱 IMAP APPEND 到 Sent、Message-ID 用账户域名、英文引用模板 | ⏳ 待做 |

## 结论（P0 修复后）

- **收发普通纯文本列表邮件**：可用；30 封同步窗口、正文不可复制仍是明显限制。
- **作为内核补丁的提交/审阅客户端**：P0 的三项已修复（inline 正文、Cc、回复列表），**发补丁的基本格式与收件人语义已符合列表要求**；但正文可复制/等宽显示、大流量同步、过滤规则、Sent APPEND 等 P1/P2 项仍待完成，日常重度跟 LKML 还不算顺手。

下一步按 P1 → P2 继续；每项都会补充单元测试/端到端断言，并用 patchwork 取回的真实补丁邮件做回归。

