#include "core/MailTypes.h"

#include <QDate>
#include <QtTest>

using namespace Dearline;

class TypesTest : public QObject
{
    Q_OBJECT

private slots:
    void humanSizes()
    {
        QCOMPARE(humanSize(0), QString());
        QCOMPARE(humanSize(-1), QString());
        QCOMPARE(humanSize(512), QStringLiteral("512 B"));
        QCOMPARE(humanSize(1536), QStringLiteral("1.5 KB"));
        QCOMPARE(humanSize(1258291), QStringLiteral("1.2 MB"));
    }

    void attachmentRoundTrip()
    {
        Attachment a;
        a.name = QStringLiteral("spec.pdf");
        a.mime = QStringLiteral("application/pdf");
        a.size = 2457600;
        a.localPath = QStringLiteral("/tmp/spec.pdf");
        QCOMPARE(a.sizeLabel(), QStringLiteral("2.3 MB"));

        const QJsonObject json = a.toJson();
        QCOMPARE(json.value(QStringLiteral("name")).toString(), a.name);
        QCOMPARE(json.value(QStringLiteral("sizeLabel")).toString(), a.sizeLabel());
        QCOMPARE(json.value(QStringLiteral("path")).toString(), a.localPath);

        const Attachment copy = Attachment::fromJson(json);
        QCOMPARE(copy.name, a.name);
        QCOMPARE(copy.mime, a.mime);
        QCOMPARE(copy.size, a.size);
        QCOMPARE(copy.localPath, a.localPath);
    }

    void avatarText()
    {
        Mail m;
        m.fromName = QStringLiteral("Ada Lovelace");
        QCOMPARE(m.avatarText(), QStringLiteral("AL"));
        m.fromName = QStringLiteral("alice");
        QCOMPARE(m.avatarText(), QStringLiteral("A"));
        m.fromName = QStringLiteral("林激");
        QCOMPARE(m.avatarText(), QStringLiteral("林"));
        m.fromName.clear();
        QCOMPARE(m.avatarText(), QStringLiteral("?"));
        m.avatar = QStringLiteral("LC");
        QCOMPARE(m.avatarText(), QStringLiteral("LC"));
    }

    void preview()
    {
        Mail m;
        m.body = QStringLiteral("  第一行\n\n第二行\t带制表符  ");
        QCOMPARE(m.preview(), QStringLiteral("第一行 第二行 带制表符"));
        QCOMPARE(m.preview(4), QStringLiteral("第一行 "));
        QCOMPARE(m.preview(0), QStringLiteral("第一行 第二行 带制表符"));
    }

    void timeLabels()
    {
        Mail m;
        const QDate today = QDate::currentDate();
        m.date = QDateTime(today, QTime(9, 5));
        QCOMPARE(m.timeLabel(), QStringLiteral("09:05"));
        QVERIFY(m.dateLabel().contains(QStringLiteral("09:05")));

        m.date = QDateTime(today.addDays(-1), QTime(18, 0));
        QCOMPARE(m.timeLabel(), QStringLiteral("昨天"));

        m.date = QDateTime(QDate(today.year(), 1, 2), QTime(8, 0));
        QVERIFY(m.timeLabel().contains(QStringLiteral("1月2日")));

        if (today.year() > 2000) {
            m.date = QDateTime(QDate(today.year() - 1, 1, 2), QTime(8, 0));
            QVERIFY(m.timeLabel().contains(QStringLiteral("年")));
        }
    }

    void displayNames()
    {
        QCOMPARE(folderDisplayName(QStringLiteral("inbox")), QStringLiteral("收件箱"));
        QCOMPARE(folderDisplayName(QStringLiteral("starred")), QStringLiteral("星标邮件"));
        QCOMPARE(folderDisplayName(QStringLiteral("label:project")), QStringLiteral("项目"));
        QCOMPARE(folderDisplayName(QStringLiteral("custom")), QStringLiteral("custom"));
        QCOMPARE(folderIconName(QStringLiteral("trash")), QStringLiteral("alert"));
        QCOMPARE(folderIconName(QStringLiteral("label:project")), QStringLiteral("tag"));
        QCOMPARE(folderIconName(QStringLiteral("other")), QStringLiteral("folder"));
        QCOMPARE(labelDisplayName(QStringLiteral("project")), QStringLiteral("项目"));
        QCOMPARE(labelDisplayName(QStringLiteral("subscription")), QStringLiteral("订阅"));
        QCOMPARE(labelDisplayName(QStringLiteral("l-1234")), QStringLiteral("l-1234"));
    }

    void mailJsonRoundTrip()
    {
        Mail m;
        m.id = QStringLiteral("m-1");
        m.threadId = QStringLiteral("t-1");
        m.fromName = QStringLiteral("林激");
        m.fromEmail = QStringLiteral("lin.ji@example.com");
        m.to = {QStringLiteral("我 <me@example.com>")};
        m.cc = {QStringLiteral("cc@example.com")};
        m.subject = QStringLiteral("主题");
        m.body = QStringLiteral("正文\n第二行");
        m.date = QDateTime(QDate(2026, 11, 19), QTime(10, 42));
        m.folder = QStringLiteral("sent");
        m.labels = {QStringLiteral("project")};
        m.unread = true;
        m.starred = true;
        m.avatar = QStringLiteral("LC");
        Attachment a;
        a.name = QStringLiteral("a.txt");
        a.mime = QStringLiteral("text/plain");
        a.size = 3;
        m.attachments = {a};

        const QJsonObject json = m.toJson();
        QCOMPARE(json.value(QStringLiteral("fromName")).toString(), m.fromName);
        QVERIFY(json.value(QStringLiteral("hasAttachment")).toBool());
        QCOMPARE(json.value(QStringLiteral("labelNames")).toArray().first().toString(),
                 QStringLiteral("项目"));

        const Mail copy = Mail::fromJson(json);
        QCOMPARE(copy.id, m.id);
        QCOMPARE(copy.threadId, m.threadId);
        QCOMPARE(copy.fromName, m.fromName);
        QCOMPARE(copy.to, m.to);
        QCOMPARE(copy.cc, m.cc);
        QCOMPARE(copy.subject, m.subject);
        QCOMPARE(copy.folder, m.folder);
        QCOMPARE(copy.labels, m.labels);
        QCOMPARE(copy.unread, m.unread);
        QCOMPARE(copy.starred, m.starred);
        QCOMPARE(copy.attachments.size(), 1);
        QCOMPARE(copy.attachments.first().name, a.name);
        QCOMPARE(copy.date.toSecsSinceEpoch(), m.date.toSecsSinceEpoch());
    }

    void invalidJsonFallsBack()
    {
        Mail m = Mail::fromJson(QJsonObject{});
        QVERIFY(m.id.isEmpty());
        QCOMPARE(m.folder, QStringLiteral("inbox"));
        QVERIFY(m.date.isValid());
    }
};

QTEST_GUILESS_MAIN(TypesTest)
#include "tst_types.moc"
