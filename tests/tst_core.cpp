#include "agent/AgentServer.h"
#include "core/AppController.h"
#include "core/MailStore.h"

#include <QTemporaryDir>
#include <QtTest>

using namespace Dearline;

class CoreTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    MailStore *m_store = nullptr;
    AppController *m_app = nullptr;
    AgentServer *m_agent = nullptr;

private slots:
    void init()
    {
        QVERIFY(m_dir.isValid());
        m_store = new MailStore(this);
        QString error;
        QVERIFY2(m_store->open(m_dir.path(), &error), qPrintable(error));
        m_app = new AppController(m_store, this);
        m_agent = new AgentServer(m_store, m_app, this);
    }

    void cleanup()
    {
        delete m_agent;
        delete m_app;
        delete m_store;
        m_agent = nullptr;
        m_app = nullptr;
        m_store = nullptr;
        QDir(m_dir.path()).removeRecursively();
        QDir().mkpath(m_dir.path());
    }

    void seedsInbox()
    {
        QCOMPARE(m_store->model()->count(), 10);
        QCOMPARE(m_store->inboxUnread(), 3);
        QCOMPARE(m_store->folderList().size(), 8);
    }

    void searchFindsMail()
    {
        const QVariantList results = m_store->searchMails(QStringLiteral("评审"), 20);
        QVERIFY(results.size() >= 3);
    }

    void archiveAndUndo()
    {
        QCOMPARE(m_store->model()->count(), 10);
        QVERIFY(m_store->archive({QStringLiteral("m-1004")}, QStringLiteral("agent")));
        QCOMPARE(m_store->model()->count(), 9);
        QVERIFY(m_store->canUndo());
        QString label;
        QVERIFY(m_store->undoLast(QStringLiteral("agent"), &label));
        QCOMPARE(m_store->model()->count(), 10);
        QCOMPARE(m_store->mail(QStringLiteral("m-1004")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("inbox"));
    }

    void starAndRead()
    {
        QVERIFY(m_store->star({QStringLiteral("m-1005")}, true));
        QVERIFY(m_store->mail(QStringLiteral("m-1005")).value(QStringLiteral("starred")).toBool());
        QVERIFY(m_store->markRead({QStringLiteral("m-1002")}, true));
        QVERIFY(!m_store->mail(QStringLiteral("m-1002")).value(QStringLiteral("unread")).toBool());
        QCOMPARE(m_store->inboxUnread(), 2);
        QVERIFY(m_store->markRead({QStringLiteral("m-1002")}, false));
        QCOMPARE(m_store->inboxUnread(), 3);
    }

    void sendAndReply()
    {
        const QString id = m_store->send({QStringLiteral("client@example.com")},
                                         QStringLiteral("测试"), QStringLiteral("正文"),
                                         QStringLiteral("agent"));
        QVERIFY(!id.isEmpty());
        QCOMPARE(m_store->mail(id).value(QStringLiteral("folder")).toString(), QStringLiteral("sent"));

        const QString replyId = m_store->reply(QStringLiteral("m-1001"), QStringLiteral("收到"),
                                               false, QStringLiteral("agent"));
        QVERIFY(!replyId.isEmpty());
        const QVariantMap reply = m_store->mail(replyId);
        QVERIFY(reply.value(QStringLiteral("subject")).toString().startsWith(QStringLiteral("Re:")));
        QVERIFY(reply.value(QStringLiteral("body")).toString().contains(QStringLiteral("wrote"))
                || reply.value(QStringLiteral("body")).toString().contains(QStringLiteral("写道")));
    }

    void agentListAndGet()
    {
        int code = 0;
        QString message;
        const QJsonObject list = m_agent->dispatch(QStringLiteral("mail.list"),
                                                   QJsonObject{{QStringLiteral("folder"), QStringLiteral("inbox")}},
                                                   &code, &message);
        QCOMPARE(code, 0);
        QCOMPARE(list.value(QStringLiteral("mails")).toArray().size(), 10);

        const QJsonObject mail = m_agent->dispatch(QStringLiteral("mail.get"),
                                                   QJsonObject{{QStringLiteral("id"), QStringLiteral("m-1001")}},
                                                   &code, &message);
        QCOMPARE(code, 0);
        QVERIFY(mail.value(QStringLiteral("mail")).toObject().value(QStringLiteral("body")).toString().contains(QStringLiteral("14:30")));

        m_agent->dispatch(QStringLiteral("mail.get"),
                          QJsonObject{{QStringLiteral("id"), QStringLiteral("nope")}}, &code, &message);
        QCOMPARE(code, 404);
    }

    void agentArchiveAndCaps()
    {
        int code = 0;
        QString message;
        const QJsonObject caps = m_agent->dispatch(QStringLiteral("system.capabilities"), {}, &code, &message);
        QCOMPARE(code, 0);
        QVERIFY(caps.value(QStringLiteral("methods")).toArray().size() >= 20);

        const QJsonObject archived = m_agent->dispatch(QStringLiteral("mail.archive"),
                                                       QJsonObject{{QStringLiteral("ids"), QJsonArray{QStringLiteral("m-1003")}}},
                                                       &code, &message);
        QCOMPARE(code, 0);
        QVERIFY(archived.value(QStringLiteral("changed")).toBool());
        QCOMPARE(m_store->mail(QStringLiteral("m-1003")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("archive"));

        m_agent->dispatch(QStringLiteral("unknown.method"), {}, &code, &message);
        QCOMPARE(code, -32601);
    }
};

QTEST_GUILESS_MAIN(CoreTest)
#include "tst_core.moc"
