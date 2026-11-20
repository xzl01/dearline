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
