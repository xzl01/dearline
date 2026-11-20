# Linux Kernel 邮件列表（LKML）适用性检查

结论：**当前版本不适合直接用于 Linux kernel 邮件列表的日常收发与 patch 提交**。
阅读普通列表邮件（纯文本、引用、补丁正文）基本可用；但"发补丁给列表"这条工作流有 3 个硬阻塞点，另有若干体验缺口。

检查时间：2026-11-20 · 构建 `d7600f3`
样本：
- 真实内核补丁邮件：patchwork.kernel.org 上的 `[PATCH v3 2/2] PCI/ATS: Disable ATS when ACS TB is set upstream`（linux-acpi 列表，Content-Type: text/plain; charset=utf-8; 7bit，含 `List-Id` / `List-Post` / `In-Reply-To` / `References`）
- 真实列表回复：marc.info 上 linux-kernel 的 `Re: [PATCH v4] sched/fair: ...`（带 `> ` 引用与多级缩进）

![内核补丁邮件在阅读区的渲染](screenshots/lkml-patch.png)

## 可以正常处理的部分

| 能力 | 结果 |
| --- | --- |
| 补丁正文完整解析 | ✅ 真实补丁正文 2490 字节、72 行；`diff --git`、`index`、`@@` hunk、`Signed-off-by`、Tab 缩进都保留 |
| 长主题 / `[PATCH vN M/N]` | ✅ 主题显示正常（列表列会省略号截断，悬停可看完整） |
| 引用与回复排版 | ✅ `> ` 引用可正常显示 |
| 线程聚合 | ✅ 依据 `References` / `In-Reply-To` 合并会话，回复也会带 `In-Reply-To` / `References` |
| 纯文本撰写 | ✅ 写信默认就是纯文本，不会自动带 HTML（适合内核列表规范） |
| 无 HTML 的纯文本邮件 | ✅ 正常显示（另有小问题见下） |

## 硬阻塞点（不修就不能发 patch）

1. **发信正文被 base64 编码**
   现在所有外发邮件都是 `Content-Type: text/plain; charset=UTF-8` + `Content-Transfer-Encoding: base64`。
   内核列表要求补丁以 7bit/8bit 纯文本 inline 引用（`git send-email` 的默认形式）；base64 正文会让审阅者、`b4`/`git am` 和部分列表软件处理困难，属于直接会被要求重发的格式。
   实测：用 `MimeParser::build` 构造一封补丁邮件，输出头是 `Content-Transfer-Encoding: base64`。

2. **不能填 Cc / 回复全部丢 Cc**
   - 写信界面只有"收件人 / 主题 / 正文"，没有 Cc（更别说 Bcc）；`MailStore::send` 也没有 cc 参数，Agent/MCP 的 `mail.send` 同样只能给 to。
   - "回复全部"只合并原邮件的 `To`，完全忽略 `Cc`（`MailStore::reply` 里只遍历 `original.to`）。
   内核补丁的惯例是 **To 列表 + Cc 维护者/相关人**；缺 Cc 等于维护者收不到，回复全部也会漏掉所有 Cc 收件人。

3. **没有"回复列表"语义**
   解析器不读 `Reply-To`、`List-Post`、`List-Id`（代码里没有任何相关字段），"回复"永远发给原邮件 From 的个人地址。
   对 `List-Post: <mailto:linux-acpi@vger.kernel.org>` 这类邮件，正确行为应是"回复列表"，否则 patch 讨论无法回到列表。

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

| 优先级 | 改动 | 影响 |
| --- | --- | --- |
| P0 | 外发正文改为 7bit/8bit inline（纯文本模式不再 base64；HTML 模式保留 multipart/alternative） | 补丁可直接被审阅和 `git am` |
| P0 | 写信支持 Cc（可先只加 Cc）；`send`/`reply`/`replyAll`/`mail.send` 全链路带上；回复全部合并 Cc | 补齐内核列表基本礼仪 |
| P0 | 解析 `Reply-To` / `List-Post` / `List-Id`，增加"回复列表" | 让讨论回到列表 |
| P1 | 阅读区正文可选中复制；加"等宽字体 / 不折行"开关；菜单加"复制正文""导出 .eml" | 补丁可复制、可读 |
| P1 | 同步窗口可调（如 200/500 封）、加载更多、按文件夹/标签归档、IDLE（后续） | 能真正跟 LKML 流量 |
| P2 | 过滤规则（List-Id / 主题正则）、列表专有视图、`git am` 友好的补丁块高亮 | 长期使用体验 |
| P2 | 发件箱 IMAP APPEND 到 Sent、Message-ID 用账户域名、英文引用模板 | 规范性与跨客户端一致 |

## 结论

- **只收发普通纯文本列表邮件**：目前可用，但 30 封同步窗口和不可复制正文会明显受限。
- **要作为内核补丁的提交/审阅客户端**：**尚不适合**，至少要先完成 P0 的三项（inline 正文、Cc、回复列表）。

如果确认要做，我可以按 P0 → P1 的顺序实现，并在本地用真实补丁邮件样本（patchwork 取回的那封）做回归验证。
