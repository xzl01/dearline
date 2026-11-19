#include "agent/AgentServer.h"
#include "core/AppController.h"
#include "core/MailStore.h"

#include <QFile>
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

    QStringList idsFrom(const QVariantList &list) const
    {
        QStringList ids;
        for (const QVariant &v : list)
            ids << v.toMap().value(QStringLiteral("id")).toString();
        return ids;
    }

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
        QCOMPARE(m_store->model()->count(), 12);
        QCOMPARE(m_store->inboxUnread(), 3);
        QCOMPARE(m_store->folderList().size(), 8);
        QCOMPARE(m_store->labels().size(), 2);
    }

    void searchFindsMail()
    {
        QVERIFY(m_store->searchMails(QStringLiteral("评审"), 20).size() >= 4);
        const QVariantList unread = m_store->searchMails(QStringLiteral("is:unread"), 20);
        QCOMPARE(unread.size(), 3);
        const QVariantList attachments = m_store->searchMails(QStringLiteral("has:attachment"), 20);
        QVERIFY(attachments.size() >= 2);
        const QVariantList from = m_store->searchMails(QStringLiteral("from:张璐"), 20);
        QVERIFY(!from.isEmpty());
        QCOMPARE(from.first().toMap().value(QStringLiteral("fromName")).toString(), QStringLiteral("张璐"));
        const QVariantList subject = m_store->searchMails(QStringLiteral("subject:评审"), 20);
        QVERIFY(subject.size() >= 2);
        const QVariantList label = m_store->searchMails(QStringLiteral("label:project"), 20);
        QVERIFY(label.size() >= 3);
        QVERIFY(m_store->searchMails(QStringLiteral("label:项目"), 20).size() >= 3);
    }

    void archiveAndUndo()
    {
        QCOMPARE(m_store->model()->count(), 12);
        QVERIFY(m_store->archive({QStringLiteral("m-1004")}, QStringLiteral("agent")));
        QCOMPARE(m_store->model()->count(), 11);
        QVERIFY(m_store->canUndo());
        QString label;
        QVERIFY(m_store->undoLast(QStringLiteral("agent"), &label));
        QCOMPARE(m_store->model()->count(), 12);
        QCOMPARE(m_store->mail(QStringLiteral("m-1004")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("inbox"));
    }

    void starAndRead()
    {
        QVERIFY(m_store->star({QStringLiteral("m-1005")}, true));
        QVERIFY(m_store->mail(QStringLiteral("m-1005")).value(QStringLiteral("starred")).toBool());
        QVERIFY(m_store->markRead({QStringLiteral("m-1002")}, true));
        QCOMPARE(m_store->inboxUnread(), 2);
        QVERIFY(m_store->markRead({QStringLiteral("m-1002")}, false));
        QCOMPARE(m_store->inboxUnread(), 3);
    }

    void threading()
    {
        QCOMPARE(m_store->threadMails(QStringLiteral("m-1001")).size(), 2);
        m_store->setThreaded(true);
        QCOMPARE(m_store->model()->count(), 10);
        QCOMPARE(m_store->model()->at(0).value(QStringLiteral("threadCount")).toInt(), 2);
        m_store->setThreaded(false);
        QCOMPARE(m_store->model()->count(), 12);
    }

    void customLabels()
    {
        const QString id = m_store->createLabel(QStringLiteral("待办"));
        QVERIFY(!id.isEmpty());
        QVERIFY(!m_store->createLabel(QStringLiteral("待办")).isEmpty());
        const int before = m_store->labels().size();
        QCOMPARE(before, 3);

        QVERIFY(m_store->setLabel(QStringLiteral("m-1005"), id, true));
        QVERIFY(m_store->mail(QStringLiteral("m-1005")).value(QStringLiteral("labels")).toList().contains(id));
        QVERIFY(m_store->deleteLabel(id));
        QCOMPARE(m_store->labels().size(), 2);
        QVERIFY(!m_store->mail(QStringLiteral("m-1005")).value(QStringLiteral("labels")).toList().contains(id));
    }

    void sendWithAttachmentAndSource()
    {
        Attachment a;
        a.name = QStringLiteral("agenda.txt");
        a.mime = QStringLiteral("text/plain");
        a.size = 12;
        const QString id = m_store->send({QStringLiteral("client@example.com")},
                                         QStringLiteral("附件测试"), QStringLiteral("见附件"),
                                         {a}, QStringLiteral("agent"));
        QVERIFY(!id.isEmpty());
        const QVariantMap sent = m_store->mail(id);
        QCOMPARE(sent.value(QStringLiteral("attachments")).toList().size(), 1);
        QVERIFY(sent.value(QStringLiteral("attachments")).toList().first().toMap()
                    .value(QStringLiteral("name")).toString() == QStringLiteral("agenda.txt"));

        const QString source = m_store->source(id);
        QVERIFY(source.contains(QStringLiteral("Subject: 附件测试")));
        QVERIFY(source.contains(QStringLiteral("X-Dearline-Attachment: agenda.txt")));

        const QString path = m_dir.path() + QStringLiteral("/export.eml");
        QString error;
        QVERIFY2(m_store->exportEml(id, path, &error), qPrintable(error));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        QVERIFY(file.readAll().contains("附件测试"));
    }

    void draftSend()
    {
        const QString id = m_store->saveDraft(QString(), {QStringLiteral("a@b.com")},
                                              QStringLiteral("草稿主题"), QStringLiteral("草稿正文"));
        QVERIFY(!id.isEmpty());
        QCOMPARE(m_store->mail(id).value(QStringLiteral("folder")).toString(), QStringLiteral("drafts"));
        const QString sentId = m_store->sendDraft(id, {QStringLiteral("a@b.com")},
                                                  QStringLiteral("草稿主题"), QStringLiteral("草稿正文"),
                                                  {}, QStringLiteral("agent"));
        QCOMPARE(sentId, id);
        QCOMPARE(m_store->mail(id).value(QStringLiteral("folder")).toString(), QStringLiteral("sent"));
        QCOMPARE(m_store->folderList().first().toMap().value(QStringLiteral("id")).toString(),
                 QStringLiteral("inbox"));
    }

    void signatureAndView()
    {
        const QString original = m_store->signature();
        m_store->setSignature(QStringLiteral("-- \n测试签名"));
        QCOMPARE(m_store->signature(), QStringLiteral("-- \n测试签名"));
        m_store->setSignature(original);
        m_store->setView(true, 2);
        QVERIFY(m_store->threaded());
        QCOMPARE(m_store->sortMode(), 2);
        m_store->setView(false, 0);
    }

    void composePipeline()
    {
        m_store->setSignature(QStringLiteral("-- \n签名测试"));
        m_app->openCompose(QStringLiteral("new"));
        QVERIFY(m_app->composeVisible());
        QVERIFY(m_app->composeData().value(QStringLiteral("body")).toString().contains(QStringLiteral("签名测试")));

        const QString filePath = m_dir.path() + QStringLiteral("/attach.txt");
        QFile file(filePath);
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("hello");
        file.close();

        m_app->addComposeAttachment(filePath);
        QCOMPARE(m_app->composeData().value(QStringLiteral("attachments")).toList().size(), 1);
        m_app->removeComposeAttachment(0);
        QCOMPARE(m_app->composeData().value(QStringLiteral("attachments")).toList().size(), 0);
        m_app->closeCompose();

        const QString draftId = m_store->saveDraft(QString(), {QStringLiteral("a@b.com")},
                                                   QStringLiteral("草稿"), QStringLiteral("内容"));
        m_app->openDraft(draftId);
        QCOMPARE(m_app->composeData().value(QStringLiteral("draftId")).toString(), draftId);
        m_app->closeCompose();
    }

    void agentListAndGet()
    {
        int code = 0;
        QString message;
        const QJsonObject list = m_agent->dispatch(QStringLiteral("mail.list"),
                                                   QJsonObject{{QStringLiteral("folder"), QStringLiteral("inbox")}},
                                                   &code, &message);
        QCOMPARE(code, 0);
        QCOMPARE(list.value(QStringLiteral("mails")).toArray().size(), 12);

        const QJsonObject mail = m_agent->dispatch(QStringLiteral("mail.get"),
                                                   QJsonObject{{QStringLiteral("id"), QStringLiteral("m-1001")}},
                                                   &code, &message);
        QCOMPARE(code, 0);
        QVERIFY(mail.value(QStringLiteral("mail")).toObject().value(QStringLiteral("body")).toString().contains(QStringLiteral("14:30")));

        m_agent->dispatch(QStringLiteral("mail.get"),
                          QJsonObject{{QStringLiteral("id"), QStringLiteral("nope")}}, &code, &message);
        QCOMPARE(code, 404);
    }

    void agentThreadSourceAndLabels()
    {
        int code = 0;
        QString message;
        const QJsonObject thread = m_agent->dispatch(QStringLiteral("mail.thread"),
                                                     QJsonObject{{QStringLiteral("id"), QStringLiteral("m-1001")}},
                                                     &code, &message);
        QCOMPARE(code, 0);
        QCOMPARE(thread.value(QStringLiteral("mails")).toArray().size(), 2);

        const QJsonObject created = m_agent->dispatch(QStringLiteral("label.create"),
                                                      QJsonObject{{QStringLiteral("name"), QStringLiteral("重要")}},
                                                      &code, &message);
        QCOMPARE(code, 0);
        const QString labelId = created.value(QStringLiteral("id")).toString();
        QVERIFY(!labelId.isEmpty());

        const QJsonObject tagged = m_agent->dispatch(QStringLiteral("mail.label"),
                                                     QJsonObject{{QStringLiteral("id"), QStringLiteral("m-1002")},
                                                                 {QStringLiteral("label"), labelId},
                                                                 {QStringLiteral("add"), true}},
                                                     &code, &message);
        QCOMPARE(code, 0);
        QVERIFY(tagged.value(QStringLiteral("changed")).toBool());

        const QJsonObject deleted = m_agent->dispatch(QStringLiteral("label.delete"),
                                                      QJsonObject{{QStringLiteral("id"), labelId}},
                                                      &code, &message);
        QCOMPARE(code, 0);

        const QJsonObject source = m_agent->dispatch(QStringLiteral("mail.source"),
                                                     QJsonObject{{QStringLiteral("id"), QStringLiteral("m-1001")}},
                                                     &code, &message);
        QCOMPARE(code, 0);
        QVERIFY(source.value(QStringLiteral("source")).toString().contains(QStringLiteral("Message-ID")));
    }

    void agentArchiveAndCaps()
    {
        int code = 0;
        QString message;
        const QJsonObject caps = m_agent->dispatch(QStringLiteral("system.capabilities"), {}, &code, &message);
        QCOMPARE(code, 0);
        QVERIFY(caps.value(QStringLiteral("methods")).toArray().size() >= 30);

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

    void agentSettingsAndView()
    {
        int code = 0;
        QString message;
        const QJsonObject changed = m_agent->dispatch(QStringLiteral("settings.set"),
                                                      QJsonObject{{QStringLiteral("threaded"), true},
                                                                  {QStringLiteral("sort"), 2},
                                                                  {QStringLiteral("signature"), QStringLiteral("-- \nAgent")}},
                                                      &code, &message);
        QCOMPARE(code, 0);
        QVERIFY(changed.value(QStringLiteral("threaded")).toBool());
        QCOMPARE(m_store->signature(), QStringLiteral("-- \nAgent"));

        const QJsonObject view = m_agent->dispatch(QStringLiteral("ui.view"),
                                                   QJsonObject{{QStringLiteral("threaded"), false}},
                                                   &code, &message);
        QCOMPARE(code, 0);
        QVERIFY(!view.value(QStringLiteral("threaded")).toBool());
    }
};

QTEST_GUILESS_MAIN(CoreTest)
#include "tst_core.moc"
