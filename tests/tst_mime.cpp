#include "core/MimeParser.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using namespace Dearline;

class MimeTest : public QObject
{
    Q_OBJECT

private slots:
    void plainMessage()
    {
        const QByteArray raw =
            "From: =?UTF-8?B?5p6X5r+A?= <lin.ji@example.com>\r\n"
            "To: Me <me@dearline.app>\r\n"
            "Subject: =?UTF-8?B?5pys5ZGo6K6+6K6h6K+E5a6h?=\r\n"
            "Date: Wed, 19 Nov 2026 10:42:00 +0800\r\n"
            "Message-ID: <abc@example.com>\r\n"
            "Content-Type: text/plain; charset=UTF-8\r\n"
            "Content-Transfer-Encoding: 8bit\r\n\r\n"
            "大家好，评审见。\r\n";
        QString error;
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"), &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(mail.fromName, QStringLiteral("林激"));
        QCOMPARE(mail.fromEmail, QStringLiteral("lin.ji@example.com"));
        QCOMPARE(mail.subject, QStringLiteral("本周设计评审"));
        QCOMPARE(mail.to.size(), 1);
        QVERIFY(mail.to.first().contains(QStringLiteral("me@dearline.app")));
        QVERIFY(mail.body.contains(QStringLiteral("评审见")));
        QCOMPARE(mail.messageId, QStringLiteral("abc@example.com"));
        QCOMPARE(mail.threadId, QStringLiteral("abc@example.com"));
        QCOMPARE(mail.accountId, QStringLiteral("team"));
        QCOMPARE(mail.folder, QStringLiteral("inbox"));
        QVERIFY(mail.date.isValid());
    }

    void rfc2231AttachmentName()
    {
        // 中文附件名用 RFC 2231（filename*=UTF-8''...）编码，很多中文邮件就是这样。
        const QByteArray raw =
            "Subject: 附件\r\n"
            "MIME-Version: 1.0\r\n"
            "Content-Type: multipart/mixed; boundary=\"B\"\r\n\r\n"
            "--B\r\n"
            "Content-Type: text/plain; charset=UTF-8\r\n\r\n"
            "see attachment\r\n"
            "--B\r\n"
            "Content-Type: application/pdf\r\n"
            "Content-Disposition: attachment; filename*=UTF-8''%E4%B8%AD%E6%96%87%E6%8A%A5%E5%91%8A.pdf\r\n"
            "Content-Transfer-Encoding: base64\r\n\r\n"
            "aGVsbG8=\r\n"
            "--B--\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QCOMPARE(mail.attachments.size(), 1);
        QCOMPARE(mail.attachments.first().name, QStringLiteral("中文报告.pdf"));
        QByteArray data;
        QString mime;
        QVERIFY(MimeParser::extractAttachment(raw, QStringLiteral("中文报告.pdf"), &data, &mime));
        QCOMPARE(data, QByteArray("hello"));
    }

    void rfc2047AttachmentName()
    {
        // 另一种常见写法：filename 参数里塞 RFC 2047 编码字。
        const QByteArray raw =
            "Subject: 附件\r\n"
            "MIME-Version: 1.0\r\n"
            "Content-Type: multipart/mixed; boundary=\"B2\"\r\n\r\n"
            "--B2\r\n"
            "Content-Type: text/plain; charset=UTF-8\r\n\r\n"
            "body\r\n"
            "--B2\r\n"
            "Content-Type: application/octet-stream; name=\"=?UTF-8?B?5Lit5paH5oql5ZGKLnBkZg==?=\"\r\n"
            "Content-Disposition: attachment; filename=\"=?UTF-8?B?5Lit5paH5oql5ZGKLnBkZg==?=\"\r\n"
            "Content-Transfer-Encoding: base64\r\n\r\n"
            "aGVsbG8=\r\n"
            "--B2--\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QCOMPARE(mail.attachments.size(), 1);
        QCOMPARE(mail.attachments.first().name, QStringLiteral("中文报告.pdf"));
    }

    void buildProducesMultipartAlternativeForHtml()
    {
        Mail mail;
        mail.to << QStringLiteral("bob@example.com");
        mail.subject = QStringLiteral("HTML 发送");
        mail.body = QStringLiteral("纯文本正文");
        mail.bodyHtml = MimeParser::textToHtml(mail.body);
        const QByteArray built = MimeParser::build(mail, QStringLiteral("我"),
                                                   QStringLiteral("me@example.com"));
        QVERIFY2(built.contains("multipart/alternative"), built.left(500).constData());
        QVERIFY(built.contains("text/plain"));
        QVERIFY(built.contains("text/html"));
        const Mail parsed = MimeParser::parse(built, QStringLiteral("team"), QStringLiteral("sent"));
        QCOMPARE(parsed.body.trimmed(), QStringLiteral("纯文本正文"));
        QVERIFY(parsed.bodyHtml.contains(QStringLiteral("纯文本正文")));
    }

    void buildHtmlWithAttachmentNestsAlternative()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("note.txt"));
        {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("html attachment");
        }
        Mail mail;
        mail.to << QStringLiteral("bob@example.com");
        mail.subject = QStringLiteral("HTML + 附件");
        mail.body = QStringLiteral("正文");
        mail.bodyHtml = MimeParser::textToHtml(mail.body);
        Attachment a;
        a.name = QStringLiteral("说明.txt");
        a.mime = QStringLiteral("text/plain");
        a.size = 14;
        a.localPath = path;
        mail.attachments << a;
        const QByteArray built = MimeParser::build(mail, QStringLiteral("我"),
                                                   QStringLiteral("me@example.com"));
        QVERIFY(built.contains("multipart/mixed"));
        QVERIFY(built.contains("multipart/alternative"));
        const Mail parsed = MimeParser::parse(built, QStringLiteral("team"), QStringLiteral("sent"));
        QCOMPARE(parsed.attachments.size(), 1);
        QCOMPARE(parsed.attachments.first().name, QStringLiteral("说明.txt"));
        QVERIFY(parsed.bodyHtml.contains(QStringLiteral("正文")));
    }

    void textToHtmlEscapesAndLinks()
    {
        const QString html =
            MimeParser::textToHtml(QStringLiteral("a & b\n\n<x> https://example.com/x"));
        QVERIFY(html.contains(QStringLiteral("&amp;")));
        QVERIFY(html.contains(QStringLiteral("&lt;x&gt;")));
        QVERIFY(html.contains(QStringLiteral("<a href=\"https://example.com/x\">")));
        QVERIFY(html.contains(QStringLiteral("<p>")));
    }

    void buildPlainTextIsInlineNotBase64()
    {
        // 内核列表要求补丁以 inline 纯文本出现，不能 base64。
        const QString patch = QStringLiteral(
            "Fix foo.\n\n"
            "diff --git a/foo.c b/foo.c\n"
            "index 1111111..2222222 100644\n"
            "--- a/foo.c\n"
            "+++ b/foo.c\n"
            "@@ -1,3 +1,3 @@\n"
            "-\told\tvalue\n"
            "+\tnew\tvalue\n"
            " \tcontext\n"
            "\n"
            "Signed-off-by: Tester <t@example.com>\n");
        Mail mail;
        mail.to << QStringLiteral("linux-kernel@vger.kernel.org");
        mail.subject = QStringLiteral("[PATCH] foo: fix bar");
        mail.body = patch;
        const QByteArray built = MimeParser::build(mail, QStringLiteral("Tester"),
                                                   QStringLiteral("t@example.com"));
        QVERIFY2(built.contains("Content-Transfer-Encoding: 7bit"),
                 built.left(400).constData());
        QVERIFY(!built.contains("Content-Transfer-Encoding: base64"));
        QVERIFY(built.contains("diff --git a/foo.c b/foo.c"));
        QVERIFY(built.contains("\told\tvalue"));
        const Mail parsed = MimeParser::parse(built, QStringLiteral("team"), QStringLiteral("sent"));
        QString roundTripped = parsed.body.trimmed();
        roundTripped.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
        QCOMPARE(roundTripped, patch.trimmed());
    }

    void buildNonAsciiUsesQuotedPrintable()
    {
        Mail mail;
        mail.to << QStringLiteral("a@example.com");
        mail.subject = QStringLiteral("中文正文");
        mail.body = QStringLiteral("你好，世界。\n第二行有空格  \n");
        const QByteArray built = MimeParser::build(mail, QStringLiteral("我"),
                                                   QStringLiteral("me@example.com"));
        QVERIFY(built.contains("Content-Transfer-Encoding: quoted-printable"));
        QVERIFY(built.contains("=E4=BD=A0")); // 你
        const Mail parsed = MimeParser::parse(built, QStringLiteral("team"), QStringLiteral("sent"));
        QVERIFY2(parsed.body.contains(QStringLiteral("你好，世界")), qPrintable(parsed.body));
        QVERIFY2(parsed.body.contains(QStringLiteral("第二行有空格")), qPrintable(parsed.body));
    }

    void buildLongLineFallsBackToBase64()
    {
        Mail mail;
        mail.to << QStringLiteral("a@example.com");
        mail.subject = QStringLiteral("long line");
        mail.body = QString(1200, QLatin1Char('x'));
        const QByteArray built = MimeParser::build(mail, QStringLiteral("我"),
                                                   QStringLiteral("me@example.com"));
        QVERIFY(built.contains("Content-Transfer-Encoding: base64"));
        const Mail parsed = MimeParser::parse(built, QStringLiteral("team"), QStringLiteral("sent"));
        QCOMPARE(parsed.body.trimmed(), mail.body);
    }

    void longSenderAvatarDoesNotBecomeFullName()
    {
        const QByteArray raw =
            "From: Radxa Community <community@radxa.com>\r\n"
            "Subject: [Radxa Community] update available\r\n"
            "Content-Type: text/plain; charset=UTF-8\r\n\r\n"
            "body\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QCOMPARE(mail.avatarText(), QStringLiteral("RC"));
        QVERIFY2(mail.avatar.size() <= 2, qPrintable(mail.avatar));
    }

    void missingContentTypeDefaultsToPlainText()
    {
        // RFC 2045：没有 Content-Type 时默认 text/plain（一些列表归档/老邮件会这样）。
        const QByteArray raw =
            "From: dev@example.com\n"
            "Subject: legacy mail\n"
            "\n"
            "这是没有 Content-Type 的纯文本邮件。\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QVERIFY2(mail.body.contains(QStringLiteral("没有 Content-Type")), qPrintable(mail.body));
    }

    void mailingListHeaders()
    {
        const QByteArray raw =
            "From: Dev <dev@example.com>\r\n"
            "To: linux-acpi@vger.kernel.org\r\n"
            "Cc: \"Rafael J . Wysocki\" <rafael@kernel.org>, lenb@kernel.org\r\n"
            "Reply-To: linux-acpi@vger.kernel.org\r\n"
            "List-Id: <linux-acpi.vger.kernel.org>\r\n"
            "List-Post: <mailto:linux-acpi@vger.kernel.org>\r\n"
            "Subject: [PATCH] test\r\n"
            "Content-Type: text/plain; charset=UTF-8\r\n\r\n"
            "body\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QCOMPARE(mail.replyTo, QStringLiteral("linux-acpi@vger.kernel.org"));
        QCOMPARE(mail.listId, QStringLiteral("linux-acpi.vger.kernel.org"));
        QCOMPARE(mail.listPost, QStringLiteral("linux-acpi@vger.kernel.org"));
        QCOMPARE(mail.cc.size(), 2);
    }

    void buildEmitsCcHeader()
    {
        Mail mail;
        mail.to << QStringLiteral("list@vger.kernel.org");
        mail.cc << QStringLiteral("Cc Person <cc@example.com>");
        mail.subject = QStringLiteral("Cc 测试");
        mail.body = QStringLiteral("正文");
        const QByteArray built = MimeParser::build(mail, QStringLiteral("我"),
                                                   QStringLiteral("me@example.com"));
        QVERIFY2(built.contains("Cc: Cc Person <cc@example.com>"), built.left(600).constData());
        const Mail parsed = MimeParser::parse(built, QStringLiteral("team"), QStringLiteral("sent"));
        QCOMPARE(parsed.cc.size(), 1);
        QVERIFY(parsed.cc.first().contains(QStringLiteral("cc@example.com")));
    }

    void buildRoundTripsChineseAttachmentName()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.filePath(QStringLiteral("note.txt"));
        {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("hello attachment");
        }
        Mail mail;
        mail.to << QStringLiteral("bob@example.com");
        mail.subject = QStringLiteral("带附件");
        mail.body = QStringLiteral("正文");
        Attachment a;
        a.name = QStringLiteral("中文报告.pdf");
        a.mime = QStringLiteral("application/pdf");
        a.size = 16;
        a.localPath = path;
        mail.attachments << a;

        const QByteArray built = MimeParser::build(mail, QStringLiteral("我"), QStringLiteral("me@example.com"));
        QVERIFY2(built.contains("filename*="), "构建时中文附件名应使用 RFC 2231");
        const Mail parsed = MimeParser::parse(built, QStringLiteral("team"), QStringLiteral("sent"));
        QCOMPARE(parsed.attachments.size(), 1);
        QCOMPARE(parsed.attachments.first().name, QStringLiteral("中文报告.pdf"));
        QByteArray data;
        QVERIFY(MimeParser::extractAttachment(built, QStringLiteral("中文报告.pdf"), &data, nullptr));
        QCOMPARE(QString::fromUtf8(data), QStringLiteral("hello attachment"));
    }

    void htmlBodyIsStoredAndSanitized()
    {
        const QByteArray raw =
            "Subject: html\r\n"
            "Content-Type: text/html; charset=UTF-8\r\n"
            "Content-Transfer-Encoding: 8bit\r\n\r\n"
            "<html><head><title>x</title><style>p{color:red}</style></head><body>"
            "<p onclick=\"evil()\">Hello <b>bold</b></p>"
            "<script>alert(1)</script>"
            "<a href=\"javascript:evil()\">bad</a>"
            "<a href=\"https://example.com/doc\">good</a>"
            "<img src=\"https://tracker.example/x.png\">"
            "<iframe src=\"https://evil\"></iframe>"
            "</body></html>\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QVERIFY(!mail.bodyHtml.isEmpty());
        QVERIFY(!mail.bodyHtml.contains(QStringLiteral("script"), Qt::CaseInsensitive));
        QVERIFY(!mail.bodyHtml.contains(QStringLiteral("onclick"), Qt::CaseInsensitive));
        QVERIFY(!mail.bodyHtml.contains(QStringLiteral("javascript"), Qt::CaseInsensitive));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("<img"), Qt::CaseInsensitive));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("https://tracker.example/x.png")));
        QVERIFY(!mail.bodyHtml.contains(QStringLiteral("iframe"), Qt::CaseInsensitive));
        // CSS 保留下来给 WebEngine 用；Qt TextEdit 会忽略 <style>。
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("<style")));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("p{color:red}")));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("Hello")));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("https://example.com/doc")));
        QVERIFY(mail.body.contains(QStringLiteral("Hello"))); // 纯文本回退仍然可用
    }

    void htmlRenderingFixes()
    {
        const QByteArray raw =
            "Subject: render fixes\r\n"
            "Content-Type: text/html; charset=UTF-8\r\n"
            "Content-Transfer-Encoding: 8bit\r\n\r\n"
            "<html><body bgcolor=\"#1B1B1B\" text=\"#FFFFFF\">"
            "<pre>int main() {\n  return 0;\n}</pre>"
            "<p><code>inline_code()</code></p>"
            "<p><mark>highlight</mark> <ins>inserted</ins></p>"
            "<img src=\"https://tracker.example/x.png\" alt=\"架构图\">"
            "</body></html>\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        // 深色 body：保留背景并打标记，阅读器据此使用白色文字。
        QVERIFY2(mail.bodyHtml.contains(QStringLiteral("data-dearline-dark=\"1\"")),
                 qPrintable(mail.bodyHtml));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("bgcolor=\"#1b1b1b\"")));
        QVERIFY(!mail.bodyHtml.contains(QStringLiteral("text=\"#FFFFFF\"")));
        // pre/code 显式等宽
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("font-family:Menlo")));
        // 图片默认加载：保留安全图片标签与 alt
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("<img"), Qt::CaseInsensitive));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("架构图")));
        QVERIFY(!mail.bodyHtml.contains(QStringLiteral("[图片]")));
        // mark/ins 的基础样式
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("background-color:#FFF3CD")));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("<u>")));
    }

    void wecomSignatureCardIsFlattened()
    {
        const QByteArray raw =
            "Subject: signature\r\n"
            "Content-Type: text/html; charset=UTF-8\r\n"
            "Content-Transfer-Encoding: 8bit\r\n\r\n"
            "<div class=\"content\"><p>hello</p>"
            "<div class=\"qqmail_sign\" id=\"wemailsigcontent\">"
            "<table class=\"wecomOutCardWrap\"><tbody><tr><td>"
            "<hr width=\"100%\">"
            "<a href=\"https://work.weixin.qq.com/\"><table class=\"wecom_custom_card_table_main\">"
            "<tbody><tr><td><span>万莫斯</span></td><td></td><td></td></tr></tbody></table></a>"
            "<a href=\"https://work.weixin.qq.com/\"><table class=\"wecom_custom_card_table_sub\">"
            "<tbody><tr><td><span>张宇</span></td><td></td><td></td></tr></tbody></table></a>"
            "</td></tr></tbody></table></div>"
            "<table class=\"normal\"><tr><td>普通表格</td></tr></table>"
            "</div>\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QVERIFY2(mail.bodyHtml.contains(QStringLiteral("万莫斯")), qPrintable(mail.bodyHtml));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("张宇")));
        // 签名卡片表格被拍平，不再出现多层 table；普通表格保持原样。
        QVERIFY(!mail.bodyHtml.contains(QStringLiteral("wecomOutCardWrap")));
        QVERIFY(!mail.bodyHtml.contains(QStringLiteral("wecom_custom_card_table_main")));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("普通表格")));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("<table"), Qt::CaseInsensitive));
    }

    void presentationTablesAreFlattened()
    {
        const QByteArray raw =
            "Subject: apple layout\r\n"
            "Content-Type: text/html; charset=UTF-8\r\n"
            "Content-Transfer-Encoding: 8bit\r\n\r\n"
            "<table role=\"presentation\" width=\"600\"><tr><td>"
            "<table role=\"presentation\"><tr><td>"
            "<p>Hello zelong, welcome.</p></td></tr></table>"
            "</td></tr></table>"
            "<table><tr><td>普通数据表格</td></tr></table>\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("Hello zelong, welcome.")));
        QVERIFY(!mail.bodyHtml.contains(QStringLiteral("role=\"presentation\"")));
        // 普通数据表格不应被拍平。
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("<table"), Qt::CaseInsensitive));
    }

    void multipleSignatureCardsAndLinks()
    {
        const QByteArray raw =
            "Subject: signatures\r\n"
            "Content-Type: text/html; charset=UTF-8\r\n"
            "Content-Transfer-Encoding: 8bit\r\n\r\n"
            "<div class='qqmail_sign' id='wemailsigcontent'>"
            "<table class=\"wecomOutCardWrap\"><tr><td>"
            "<table class=\"wecom_custom_card_table_main\"><tr><td>公司甲</td></tr></table>"
            "</td></tr></table></div>"
            "<div class=\"qqmail_sign\" id=\"wemailsigcontent\">"
            "<table class=\"wecomOutCardWrap\"><tr><td>"
            "<table class=\"wecom_custom_card_table_sub\"><tr><td>"
            "<a href=\"mailto:person@example.com\">联系人乙</a></td></tr></table>"
            "</td></tr></table></div>\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("公司甲")));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("联系人乙")));
        QVERIFY(!mail.bodyHtml.contains(QStringLiteral("wecomOutCardWrap")));
        QVERIFY(!mail.bodyHtml.contains(QStringLiteral("wecom_custom_card_table_main")));
        QVERIFY(!mail.bodyHtml.contains(QStringLiteral("wecom_custom_card_table_sub")));
        QVERIFY2(mail.bodyHtml.contains(QStringLiteral("mailto:person@example.com")),
                 qPrintable(mail.bodyHtml));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("<a ")));
    }

    void multipartAlternativeKeepsHtmlBody()
    {
        const QByteArray raw =
            "Subject: both\r\n"
            "MIME-Version: 1.0\r\n"
            "Content-Type: multipart/alternative; boundary=\"ALT2\"\r\n\r\n"
            "--ALT2\r\n"
            "Content-Type: text/plain; charset=UTF-8\r\n\r\n"
            "纯文本正文\r\n"
            "--ALT2\r\n"
            "Content-Type: text/html; charset=UTF-8\r\n\r\n"
            "<p><b>HTML 正文</b></p>\r\n"
            "--ALT2--\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QCOMPARE(mail.body.trimmed(), QStringLiteral("纯文本正文"));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("HTML 正文")));
        QVERIFY(mail.bodyHtml.contains(QStringLiteral("<b>")));
    }

    void gbkHtmlBodyDecoded()
    {
        // charset=GBK 的 HTML：中文段落（GBK 字节 d6d0 cec4 b6ce c2e4）
        QByteArray raw =
            "Subject: gbk html\r\n"
            "Content-Type: text/html; charset=GBK\r\n"
            "Content-Transfer-Encoding: 8bit\r\n\r\n"
            "<p>";
        raw += QByteArray::fromHex("d6d0cec4b6cec2e4");
        raw += "</p>\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QVERIFY2(mail.bodyHtml.contains(QStringLiteral("中文段落")), qPrintable(mail.bodyHtml));
    }

    void gbkCharsetBodyAndSubject()
    {
        // 163/QQ 等中文邮件的常见编码：GBK（Qt 官方包没有 ICU，需要 iconv 兜底）
        const QByteArray raw =
            "From: =?GBK?B?1tDOxNb3zOI=?= <c@example.com>\r\n"
            "Subject: =?GBK?B?1tDOxNb3zOI=?=\r\n"
            "Content-Type: text/plain; charset=GBK\r\n"
            "Content-Transfer-Encoding: base64\r\n\r\n"
            "xOO6w6OsysC95w==\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QCOMPARE(mail.subject, QStringLiteral("中文主题"));
        QCOMPARE(mail.fromName, QStringLiteral("中文主题"));
        QVERIFY2(mail.body.contains(QStringLiteral("你好，世界")), qPrintable(mail.body));
    }

    void gbkQuotedPrintableBody()
    {
        const QByteArray raw =
            "Subject: QP GBK\r\n"
            "Content-Type: text/plain; charset=GBK\r\n"
            "Content-Transfer-Encoding: quoted-printable\r\n\r\n"
            "=C4=E3=BA=C3=A3=AC=CA=C0=BD=E7\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QVERIFY2(mail.body.contains(QStringLiteral("你好，世界")), qPrintable(mail.body));
    }

    void isoLatin1Body()
    {
        const QByteArray raw =
            "Subject: Cafe\r\n"
            "Content-Type: text/plain; charset=ISO-8859-1\r\n"
            "Content-Transfer-Encoding: quoted-printable\r\n\r\n"
            "caf=E9 au lait\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QVERIFY2(mail.body.contains(QStringLiteral("café au lait")), qPrintable(mail.body));
    }

    void htmlEntitiesAndBlocks()
    {
        const QByteArray raw =
            "Subject: HTML\r\n"
            "Content-Type: text/html; charset=UTF-8\r\n"
            "Content-Transfer-Encoding: 8bit\r\n\r\n"
            "<html><body><p>Hello &amp; welcome</p><p>World &#33;</p>"
            "<div>第三行 &#x4E2D;&#x6587;</div><script>var x = 1;</script>"
            "</body></html>\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QVERIFY2(mail.body.contains(QStringLiteral("Hello & welcome")), qPrintable(mail.body));
        QVERIFY2(mail.body.contains(QStringLiteral("World !")), qPrintable(mail.body));
        QVERIFY2(mail.body.contains(QStringLiteral("第三行 中文")), qPrintable(mail.body));
        QVERIFY(!mail.body.contains(QStringLiteral("var x")));
        QVERIFY(!mail.body.contains(QStringLiteral("<p>")));
    }

    void multipartAlternativeWithAttachment()
    {
        const QByteArray raw =
            "From: Alice <alice@example.com>\r\n"
            "To: Bob <bob@example.com>\r\n"
            "Subject: Agenda\r\n"
            "Date: Wed, 19 Nov 2026 09:00:00 +0000\r\n"
            "Message-ID: <m2@example.com>\r\n"
            "MIME-Version: 1.0\r\n"
            "Content-Type: multipart/mixed; boundary=\"BOUND\"\r\n\r\n"
            "--BOUND\r\n"
            "Content-Type: multipart/alternative; boundary=\"ALT\"\r\n\r\n"
            "--ALT\r\n"
            "Content-Type: text/plain; charset=UTF-8\r\n"
            "Content-Transfer-Encoding: 8bit\r\n\r\n"
            "Plain body\r\n"
            "--ALT\r\n"
            "Content-Type: text/html; charset=UTF-8\r\n\r\n"
            "<p>HTML body</p>\r\n"
            "--ALT--\r\n"
            "--BOUND\r\n"
            "Content-Type: application/pdf; name=\"agenda.pdf\"\r\n"
            "Content-Disposition: attachment; filename=\"agenda.pdf\"\r\n"
            "Content-Transfer-Encoding: base64\r\n\r\n"
            "JVBERi0=\r\n"
            "--BOUND--\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QCOMPARE(mail.subject, QStringLiteral("Agenda"));
        QCOMPARE(mail.body, QStringLiteral("Plain body"));
        QCOMPARE(mail.attachments.size(), 1);
        QCOMPARE(mail.attachments.first().name, QStringLiteral("agenda.pdf"));
        QCOMPARE(mail.attachments.first().mime, QStringLiteral("application/pdf"));
        QCOMPARE(mail.attachments.first().size, 5);
    }

    void htmlOnlyAndQuotedPrintable()
    {
        const QByteArray raw =
            "From: a@example.com\r\n"
            "Subject: Hello\r\n"
            "Content-Type: text/html; charset=UTF-8\r\n"
            "Content-Transfer-Encoding: quoted-printable\r\n\r\n"
            "<p>Hello=20<b>world</b> &amp; friends</p>\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QCOMPARE(mail.body, QStringLiteral("Hello world & friends"));
    }

    void extractAttachmentContent()
    {
        const QByteArray raw =
            "From: Alice <alice@example.com>\r\n"
            "Subject: 带附件\r\n"
            "MIME-Version: 1.0\r\n"
            "Content-Type: multipart/mixed; boundary=\"B1\"\r\n\r\n"
            "--B1\r\n"
            "Content-Type: text/plain; charset=UTF-8\r\n\r\n"
            "见附件\r\n"
            "--B1\r\n"
            "Content-Type: text/plain; name=\"note.txt\"\r\n"
            "Content-Disposition: attachment; filename=\"note.txt\"\r\n"
            "Content-Transfer-Encoding: base64\r\n\r\n"
            "aGVsbG8gYXR0YWNobWVudA==\r\n"
            "--B1--\r\n";

        QByteArray data;
        QVERIFY(MimeParser::extractAttachment(raw, QStringLiteral("note.txt"), &data));
        QCOMPARE(data, QByteArray("hello attachment"));

        QByteArray missing;
        QVERIFY(!MimeParser::extractAttachment(raw, QStringLiteral("nope.txt"), &missing));
    }

    void buildRoundTrip()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString path = dir.path() + QStringLiteral("/spec.txt");
        QFile file(path);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("attachment body");
        file.close();

        Mail mail;
        mail.accountId = QStringLiteral("team");
        mail.to = {QStringLiteral("Bob <bob@example.com>")};
        mail.subject = QStringLiteral("附件测试");
        mail.body = QStringLiteral("见附件");
        mail.date = QDateTime::currentDateTime();
        Attachment a;
        a.name = QStringLiteral("spec.txt");
        a.mime = QStringLiteral("text/plain");
        a.localPath = path;
        mail.attachments = {a};

        const QByteArray raw = MimeParser::build(mail, QStringLiteral("我"), QStringLiteral("me@example.com"));
        const Mail copy = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("sent"));
        QCOMPARE(copy.subject, QStringLiteral("附件测试"));
        QVERIFY(copy.body.contains(QStringLiteral("见附件")));
        QCOMPARE(copy.to.size(), 1);
        QVERIFY(copy.to.first().contains(QStringLiteral("bob@example.com")));
        QCOMPARE(copy.attachments.size(), 1);
        QCOMPARE(copy.attachments.first().name, QStringLiteral("spec.txt"));
        QCOMPARE(copy.attachments.first().size, 15);
    }

    void replyHeadersRoundTrip()
    {
        Mail mail;
        mail.to = {QStringLiteral("bob@example.com")};
        mail.subject = QStringLiteral("Re: 设计评审");
        mail.body = QStringLiteral("收到");
        mail.date = QDateTime::currentDateTime();
        mail.inReplyTo = QStringLiteral("<root@example.com>");
        mail.references = {QStringLiteral("<older@example.com>"), QStringLiteral("root@example.com")};

        const QByteArray raw = MimeParser::build(mail, QStringLiteral("我"), QStringLiteral("me@example.com"));
        QVERIFY(raw.contains("In-Reply-To: <root@example.com>"));
        QVERIFY(raw.contains("References: <older@example.com> <root@example.com>"));

        const Mail copy = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("sent"));
        QCOMPARE(copy.inReplyTo, QStringLiteral("root@example.com"));
        QCOMPARE(copy.references.size(), 2);
        QCOMPARE(copy.references.first(), QStringLiteral("older@example.com"));
        // 会话根取 References 的第一条，回复才能继续归到原会话里。
        QCOMPARE(copy.threadId, QStringLiteral("older@example.com"));
    }

    void base64LinesAreWrapped()
    {
        Mail mail;
        mail.to = {QStringLiteral("bob@example.com")};
        mail.subject = QStringLiteral("长正文");
        mail.body = QStringLiteral("长").repeated(3000);
        mail.date = QDateTime::currentDateTime();

        const QByteArray raw = MimeParser::build(mail, QStringLiteral("我"), QStringLiteral("me@example.com"));
        for (const QByteArray &line : raw.split('\n')) {
            QByteArray clean = line;
            if (clean.endsWith('\r'))
                clean.chop(1);
            QVERIFY2(clean.size() <= 76, qPrintable(QStringLiteral("超长行: %1").arg(clean.size())));
        }
        const Mail copy = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("sent"));
        QCOMPARE(copy.body, mail.body);
    }

    void dateWithTimezoneCommentIsParsed()
    {
        const QByteArray raw =
            "Date: Tue, 17 Nov 2026 16:00:35 +0800 (CST)\r\n"
            "Subject: dated\r\n"
            "Content-Type: text/plain; charset=UTF-8\r\n\r\n"
            "body\r\n";
        const Mail mail = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("inbox"));
        QVERIFY(mail.date.isValid());
        QCOMPARE(mail.date.toUTC().toString(Qt::ISODate),
                 QStringLiteral("2026-11-17T08:00:35Z"));
    }

    void missingDateFallsBack()
    {
        Mail mail;
        mail.to = {QStringLiteral("bob@example.com")};
        mail.subject = QStringLiteral("无日期");
        mail.body = QStringLiteral("正文");
        const QByteArray raw = MimeParser::build(mail, QStringLiteral("我"), QStringLiteral("me@example.com"));
        QVERIFY(raw.contains("Date: "));
        const Mail copy = MimeParser::parse(raw, QStringLiteral("team"), QStringLiteral("sent"));
        QVERIFY(copy.date.isValid());
        QVERIFY(copy.date.secsTo(QDateTime::currentDateTime()) < 120);
    }
};

QTEST_GUILESS_MAIN(MimeTest)
#include "tst_mime.moc"
