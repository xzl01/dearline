#include "agent/AgentServer.h"
#include "core/AppController.h"
#include "core/MailStore.h"
#include "core/MimeParser.h"

#include <QFile>
#include <QSet>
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

    QString addListMail()
    {
        QString myEmail = m_store->currentAccountEmail();
        if (myEmail.isEmpty())
            myEmail = QStringLiteral("me@dearline.app");
        Mail listMail;
        listMail.id = QStringLiteral("m-list-1");
        listMail.accountId = m_store->currentAccountId();
        listMail.fromName = QStringLiteral("Dev");
        listMail.fromEmail = QStringLiteral("dev@example.com");
        listMail.to = {myEmail};
        listMail.cc = {QStringLiteral("Maintainer <maint@example.com>")};
        listMail.replyTo = QStringLiteral("linux-acpi@vger.kernel.org");
        listMail.listId = QStringLiteral("linux-acpi.vger.kernel.org");
        listMail.listPost = QStringLiteral("linux-acpi@vger.kernel.org");
        listMail.subject = QStringLiteral("[PATCH] list test");
        listMail.body = QStringLiteral("patch body");
        listMail.messageId = QStringLiteral("list-1@example.com");
        listMail.threadId = listMail.messageId;
        listMail.folder = QStringLiteral("inbox");
        listMail.date = QDateTime::currentDateTime();
        m_store->upsertRemoteMail(listMail);
        return listMail.id;
    }

private slots:
    void init()
    {
        QVERIFY(m_dir.isValid());
        m_store = new MailStore(this);
        QString error;
        m_store->setDemoSeed(true);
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


    void addAccountDialogFields()
    {
        // 复刻“添加邮箱账户”对话框的保存路径：先建账户，再写入服务器配置。
        const QString id = m_app->createAccount(QStringLiteral("工作室"),
                                                QStringLiteral("work@studio.design"),
                                                QStringLiteral("#0F766E"));
        QVERIFY(!id.isEmpty());
        QVariantMap fields{
            {QStringLiteral("name"), QStringLiteral("工作室")},
            {QStringLiteral("email"), QStringLiteral("work@studio.design")},
            {QStringLiteral("color"), QStringLiteral("#0F766E")},
            {QStringLiteral("syncUrl"), QString()},
            {QStringLiteral("syncUser"), QString()},
            {QStringLiteral("syncEnabled"), false},
            {QStringLiteral("imapHost"), QStringLiteral("imap.studio.design")},
            {QStringLiteral("imapPort"), 993},
            {QStringLiteral("imapSecurity"), QStringLiteral("ssl")},
            {QStringLiteral("imapFolder"), QStringLiteral("INBOX")},
            {QStringLiteral("smtpHost"), QStringLiteral("smtp.studio.design")},
            {QStringLiteral("smtpPort"), 465},
            {QStringLiteral("smtpSecurity"), QStringLiteral("ssl")},
            {QStringLiteral("username"), QStringLiteral("work@studio.design")},
            {QStringLiteral("password"), QStringLiteral("token")},
            {QStringLiteral("mailSyncEnabled"), true},
        };
        QVERIFY(m_app->updateAccount(id, fields));
        const QVariantMap account = m_store->account(id);
        QCOMPARE(account.value(QStringLiteral("imapHost")).toString(),
                 QStringLiteral("imap.studio.design"));
        QCOMPARE(account.value(QStringLiteral("smtpHost")).toString(),
                 QStringLiteral("smtp.studio.design"));
        QCOMPARE(account.value(QStringLiteral("username")).toString(),
                 QStringLiteral("work@studio.design"));
        QCOMPARE(account.value(QStringLiteral("mailSyncEnabled")).toBool(), true);
        QCOMPARE(account.value(QStringLiteral("kind")).toString(), QStringLiteral("imap"));
        QCOMPARE(m_store->currentAccountId(), id);
        // 密码不进入对外暴露的账户数据。
        QVERIFY(!account.contains(QStringLiteral("password")));
    }

    void mailSettingsTestConnection()
    {
        const QString accountId = m_store->createAccount(QStringLiteral("连接测试"),
                                                         QStringLiteral("probe@example.com"), QString());
        QVERIFY(!accountId.isEmpty());

        QSignalSpy spy(m_app, &AppController::mailTestFinished);
        // 没有服务器时直接给出提示，不发网络请求。
        m_app->testMailSettings(QVariantMap{{QStringLiteral("id"), accountId}});
        QTRY_VERIFY_WITH_TIMEOUT(spy.count() > 0, 3000);
        QVERIFY(!spy.first().at(0).toBool());
        QVERIFY(spy.first().at(1).toString().contains(QStringLiteral("服务器")));

        // 指向一个肯定连不上的端口：应当以失败结束并带上 IMAP 前缀。
        QSignalSpy spy2(m_app, &AppController::mailTestFinished);
        m_app->testMailSettings(QVariantMap{{QStringLiteral("id"), accountId},
                                            {QStringLiteral("imapHost"), QStringLiteral("127.0.0.1")},
                                            {QStringLiteral("imapPort"), 1},
                                            {QStringLiteral("imapSecurity"), QStringLiteral("none")},
                                            {QStringLiteral("username"), QStringLiteral("u")},
                                            {QStringLiteral("password"), QStringLiteral("p")}});
        QTRY_VERIFY_WITH_TIMEOUT(spy2.count() > 0, 20000);
        QVERIFY(!spy2.first().at(0).toBool());
        QVERIFY(spy2.first().at(1).toString().contains(QStringLiteral("IMAP 失败")));
    }

    void outboxRetry()
    {
        // 单独开一个 store：避免 AppController 的自动发件箱真的去连网络。
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        MailStore store;
        QString error;
        QVERIFY2(store.open(dir.path(), &error), qPrintable(error));

        const QString accountId = store.createAccount(QStringLiteral("发送测试"),
                                                      QStringLiteral("sender@example.com"), QString());
        QVERIFY(!accountId.isEmpty());
        QVERIFY(store.updateAccount(accountId, QVariantMap{
            {QStringLiteral("smtpHost"), QStringLiteral("smtp.example.com")},
            {QStringLiteral("smtpPort"), 465},
            {QStringLiteral("smtpSecurity"), QStringLiteral("ssl")},
            {QStringLiteral("username"), QStringLiteral("sender@example.com")},
            {QStringLiteral("password"), QStringLiteral("secret")},
        }));

        const QString id = store.send({QStringLiteral("dest@example.com")},
                                      QStringLiteral("会失败的邮件"), QStringLiteral("正文"),
                                      QStringLiteral("test"));
        QVERIFY(!id.isEmpty());
        QCOMPARE(store.pendingOutbox().size(), 1);
        QCOMPARE(store.failedOutboxCount(), 0);

        QVERIFY(store.setSmtpResult(id, QStringLiteral("failed"),
                                    QStringLiteral("认证失败：请检查用户名与密码")));
        QCOMPARE(store.pendingOutbox().size(), 0);
        QCOMPARE(store.failedOutboxCount(), 1);
        QCOMPARE(store.failedOutbox().size(), 1);
        QCOMPARE(store.mail(id).value(QStringLiteral("smtpStatus")).toString(),
                 QStringLiteral("failed"));
        QVERIFY(store.mail(id).value(QStringLiteral("smtpError")).toString()
                    .contains(QStringLiteral("认证失败")));

        // 重试后回到待发队列、错误清空，并通知发件箱立刻重发。
        QSignalSpy queued(&store, &MailStore::outboxQueued);
        QCOMPARE(store.retryOutbox(id), 1);
        QCOMPARE(queued.count(), 1);
        QCOMPARE(store.pendingOutbox().size(), 1);
        QCOMPARE(store.failedOutboxCount(), 0);
        QCOMPARE(store.mail(id).value(QStringLiteral("smtpStatus")).toString(),
                 QStringLiteral("pending"));
        QVERIFY(store.mail(id).value(QStringLiteral("smtpError")).toString().isEmpty());

        // 已在队列里的邮件重复重试不会再次入队；已发送的也不会。
        QCOMPARE(store.retryOutbox(id), 0);
        QVERIFY(store.setSmtpResult(id, QStringLiteral("sent")));
        QCOMPARE(store.retryOutbox(), 0);
    }

    void loadMoreMails()
    {
        QCOMPARE(m_app->syncLimit(), 30);
        m_app->loadMoreMails();
        QCOMPARE(m_app->syncLimit(), 130);
        m_app->setSyncLimit(500);
        m_app->loadMoreMails();
        QCOMPARE(m_app->syncLimit(), 500);
    }

    void readerPreferencesAndSyncLimit()
    {
        QCOMPARE(m_app->mailMonospace(), false);
        QCOMPARE(m_app->mailNoWrap(), false);
        QCOMPARE(m_app->syncLimit(), 30);
        m_app->setMailMonospace(true);
        QVERIFY(m_app->mailMonospace());
        m_app->toggleMailNoWrap();
        QVERIFY(m_app->mailNoWrap());
        QCOMPARE(m_store->meta(QStringLiteral("mailMonospace")), QStringLiteral("1"));
        QCOMPARE(m_store->meta(QStringLiteral("mailNoWrap")), QStringLiteral("1"));
        m_app->setSyncLimit(200);
        QCOMPARE(m_app->syncLimit(), 200);
        m_app->setSyncLimit(2);
        QCOMPARE(m_app->syncLimit(), 10);
        m_app->setSyncLimit(9999);
        QCOMPARE(m_app->syncLimit(), 500);
        QCOMPARE(m_store->meta(QStringLiteral("syncLimit")), QStringLiteral("500"));
    }

    void richTextToggle()
    {
        // 默认按 HTML 排版渲染
        QCOMPARE(m_app->mailRichText(), true);
        m_app->setMailRichText(false);
        QVERIFY(!m_app->mailRichText());
        QCOMPARE(m_store->meta(QStringLiteral("mailRichText")), QStringLiteral("0"));
        QSignalSpy spy(m_app, &AppController::mailRichTextChanged);
        m_app->toggleMailRichText();
        QVERIFY(m_app->mailRichText());
        QCOMPARE(spy.count(), 1);
        QCOMPARE(m_store->meta(QStringLiteral("mailRichText")), QStringLiteral("1"));
    }

    void markReadSelectedSlot()
    {
        const QVariantList unread = m_store->list(QStringLiteral("inbox"), true, QString(), 10, 0);
        QVERIFY(!unread.isEmpty());
        const QString id = unread.first().toMap().value(QStringLiteral("id")).toString();
        m_app->selectMailByAgent(id);
        QVERIFY(m_store->mail(id).value(QStringLiteral("unread")).toBool());
        m_app->markReadSelected();
        QVERIFY(!m_store->mail(id).value(QStringLiteral("unread")).toBool());
    }

    void syncStatusProperties()
    {
        const QString id = m_app->createAccount(QStringLiteral("状态测试"),
                                                QStringLiteral("status@example.com"), QString());
        QVERIFY(!id.isEmpty());
        QCOMPARE(m_app->mailSyncError(), QString());

        QVERIFY(m_app->updateAccount(id, QVariantMap{
            {QStringLiteral("lastMailError"), QStringLiteral("认证失败：请检查用户名与密码")},
            {QStringLiteral("lastMailSyncLabel"), QStringLiteral("08:00")},
        }));
        QCOMPARE(m_app->mailSyncError(), QStringLiteral("认证失败：请检查用户名与密码"));

        // 顶栏「收信失败」点一下应该带着当前账户打开邮件设置。
        QSignalSpy spy(m_app, &AppController::mailSettingsRequested);
        m_app->requestMailSettings();
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.first().at(0).toMap().value(QStringLiteral("id")).toString(), id);

        QVERIFY(m_app->updateAccount(id, QVariantMap{
            {QStringLiteral("lastMailError"), QString()}}));
        QCOMPARE(m_app->mailSyncError(), QString());
    }

    void remoteUpsertMergesBatch()
    {
        const QString accountId = m_store->createAccount(QStringLiteral("网络"),
                                                         QStringLiteral("net@example.com"), QString());
        QVERIFY(!accountId.isEmpty());
        QVERIFY(m_store->setCurrentAccount(accountId));
        QCOMPARE(m_store->model()->count(), 0);

        auto makeRemote = [accountId](int uid, const QString &subject) {
            Mail mail;
            mail.accountId = accountId;
            mail.remoteUid = QString::number(uid);
            mail.remoteFolder = QStringLiteral("INBOX");
            mail.messageId = QStringLiteral("uid%1@example.com").arg(uid);
            mail.fromName = QStringLiteral("远端 %1").arg(uid);
            mail.fromEmail = QStringLiteral("remote%1@example.com").arg(uid);
            mail.to = {QStringLiteral("net@example.com")};
            mail.subject = subject;
            mail.body = QStringLiteral("正文 %1").arg(uid);
            mail.date = QDateTime::currentDateTime();
            mail.unread = true;
            return mail;
        };

        QList<Mail> batch;
        for (int i = 1; i <= 3; ++i)
            batch << makeRemote(i, QStringLiteral("远端邮件 %1").arg(i));
        QCOMPARE(m_store->upsertRemoteMails(batch), 3);
        QCOMPARE(m_store->model()->count(), 3);
        QCOMPARE(m_store->knownRemoteUids(accountId, QStringLiteral("INBOX")).size(), 3);

        // 同一批再写一次：按 UID 去重，不产生新邮件。
        QCOMPARE(m_store->upsertRemoteMails(batch), 0);
        QCOMPARE(m_store->model()->count(), 3);

        auto idsInInbox = [this]() {
            QStringList ids;
            for (const QVariant &v : m_store->list(QStringLiteral("inbox"), false, QString(), 100, 0))
                ids << v.toMap().value(QStringLiteral("id")).toString();
            return ids;
        };
        auto idForUid = [this](const QString &uid) {
            for (const QVariant &v : m_store->list(QStringLiteral("inbox"), false, QString(), 100, 0)) {
                const QVariantMap m = v.toMap();
                if (m.value(QStringLiteral("remoteUid")).toString() == uid)
                    return m.value(QStringLiteral("id")).toString();
            }
            return QString();
        };

        const QStringList ids = idsInInbox();
        QCOMPARE(ids.size(), 3);
        const QString uid1Id = idForUid(QStringLiteral("1"));
        QVERIFY(!uid1Id.isEmpty());

        // 本地已读后同步，不能被服务器副本重新标为未读。
        QVERIFY(m_store->markRead(ids, true));
        QCOMPARE(m_store->inboxUnread(), 0);
        QList<Mail> refreshed;
        refreshed << makeRemote(1, QStringLiteral("远端邮件 1（改标题）"));
        QCOMPARE(m_store->upsertRemoteMails(refreshed), 0);
        QCOMPARE(m_store->model()->count(), 3);
        QCOMPARE(m_store->inboxUnread(), 0);
        QCOMPARE(m_store->mail(uid1Id).value(QStringLiteral("subject")).toString(),
                 QStringLiteral("远端邮件 1（改标题）"));
        QCOMPARE(m_store->mail(uid1Id).value(QStringLiteral("unread")).toBool(), false);

        // 本地归档后再次同步，邮件不应被拉回收件箱。
        QVERIFY(m_store->archive({uid1Id}));
        QCOMPARE(m_store->list(QStringLiteral("inbox"), false, QString(), 100, 0).size(), 2);
        QList<Mail> again;
        again << makeRemote(1, QStringLiteral("远端邮件 1"));
        QCOMPARE(m_store->upsertRemoteMails(again), 0);
        QCOMPARE(m_store->list(QStringLiteral("inbox"), false, QString(), 100, 0).size(), 2);
        QCOMPARE(m_store->mail(uid1Id).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("archive"));
    }

    void remoteUpsertRejectsUnknownAccount()
    {
        Mail mail;
        mail.accountId = QStringLiteral("missing-account");
        mail.remoteUid = QStringLiteral("1");
        mail.messageId = QStringLiteral("x@example.com");
        QCOMPARE(m_store->upsertRemoteMails({mail}), -1);
        QVERIFY(!m_store->upsertRemoteMail(mail));
    }

    void emptyTrashNeedsConfirm()
    {
        QVERIFY(m_store->trash({QStringLiteral("m-1004")}));
        m_app->requestEmptyTrash();
        QVERIFY(m_app->confirmVisible());
        QCOMPARE(m_app->confirmAction(), QStringLiteral("清空"));
        // 确认前不删除
        QVERIFY(!m_store->mail(QStringLiteral("m-1004")).isEmpty());
        m_app->cancelConfirm();
        QVERIFY(!m_app->confirmVisible());
        QVERIFY(!m_store->mail(QStringLiteral("m-1004")).isEmpty());

        m_app->requestEmptyTrash();
        QVERIFY(m_app->confirmVisible());
        m_app->acceptConfirm();
        QVERIFY(!m_app->confirmVisible());
        QVERIFY(m_store->mail(QStringLiteral("m-1004")).isEmpty());
    }

    void permanentDeleteNeedsConfirm()
    {
        QVERIFY(m_store->trash({QStringLiteral("m-1004")}));
        m_app->setFolder(QStringLiteral("trash"));
        QVERIFY(m_app->selectMailByAgent(QStringLiteral("m-1004")));

        // 回收站里点删除：先弹确认，不直接删。
        m_app->trashSelected();
        QVERIFY(m_app->confirmVisible());
        QCOMPARE(m_app->confirmAction(), QStringLiteral("永久删除"));
        QVERIFY(!m_store->mail(QStringLiteral("m-1004")).isEmpty());

        m_app->acceptConfirm();
        QVERIFY(m_store->mail(QStringLiteral("m-1004")).isEmpty());
    }

void restoreFromTrashAndSpam()
    {
        QVERIFY(m_store->trash({QStringLiteral("m-1004")}));
        m_app->setFolder(QStringLiteral("trash"));
        QVERIFY(m_app->selectMailByAgent(QStringLiteral("m-1004")));
        m_app->restoreSelected();
        QCOMPARE(m_store->mail(QStringLiteral("m-1004")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("inbox"));

        QVERIFY(m_store->move({QStringLiteral("m-1004")}, QStringLiteral("spam")));
        m_app->setFolder(QStringLiteral("spam"));
        QVERIFY(m_app->selectMailByAgent(QStringLiteral("m-1004")));
        m_app->restoreSelected();
        QCOMPARE(m_store->mail(QStringLiteral("m-1004")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("inbox"));
        m_app->setFolder(QStringLiteral("inbox"));
    }

    void archiveBlockedInTrash()
    {
        QVERIFY(m_store->trash({QStringLiteral("m-1004")}));
        m_app->setFolder(QStringLiteral("trash"));
        QVERIFY(m_app->selectMailByAgent(QStringLiteral("m-1004")));

        m_app->archiveSelected();
        QCOMPARE(m_store->mail(QStringLiteral("m-1004")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("trash"));
        m_app->moveSelected(QStringLiteral("inbox"));
        QCOMPARE(m_store->mail(QStringLiteral("m-1004")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("trash"));
        m_app->setFolder(QStringLiteral("inbox"));
    }

void composeCloseSavesDraft()
    {
        m_app->openComposeWith(QStringLiteral("bob@example.com"), QStringLiteral("没写完的信"),
                               QStringLiteral("先写一半"));
        QVERIFY(m_app->composeVisible());
        m_app->closeCompose();
        QVERIFY(!m_app->composeVisible());

        // 内容进了草稿箱，而不是被丢掉
        bool found = false;
        for (const QVariant &v : m_store->list(QStringLiteral("drafts"), false, QString(), 50, 0)) {
            if (v.toMap().value(QStringLiteral("subject")).toString() == QStringLiteral("没写完的信"))
                found = true;
        }
        QVERIFY(found);
    }

    void composeSendDoesNotLeaveDraft()
    {
        m_app->openComposeWith(QStringLiteral("bob@example.com"), QStringLiteral("发出去的"),
                               QStringLiteral("正文"));
        QVERIFY(m_app->sendCompose(QStringLiteral("bob@example.com"), QString(),
                                   QStringLiteral("发出去的"), QStringLiteral("正文")));
        QVERIFY(!m_app->composeVisible());
        for (const QVariant &v : m_store->list(QStringLiteral("drafts"), false, QString(), 50, 0))
            QVERIFY(v.toMap().value(QStringLiteral("subject")).toString()
                    != QStringLiteral("发出去的"));
    }

    void storageLabelAndComposeGuard()
    {
        // 存储占用来自真实文件大小，不是写死的百分比。
        const QString label = m_store->dataSizeLabel();
        QVERIFY(!label.isEmpty());
        QVERIFY(label != QStringLiteral("—"));

        // 没有账户时点「写邮件」应该引导去添加账户，而不是打开写信窗口。
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        MailStore fresh;
        QString error;
        QVERIFY2(fresh.open(dir.path(), &error), qPrintable(error));
        QCOMPARE(fresh.accountList().size(), 0);
        AppController controller(&fresh);
        QSignalSpy spy(&controller, &AppController::addAccountRequested);
        controller.openCompose(QStringLiteral("new"));
        QCOMPARE(spy.count(), 1);
        QVERIFY(!controller.composeVisible());
    }

    void emptyTrashClearsAndUndoes()
    {
        QVERIFY(m_store->trash({QStringLiteral("m-1004"), QStringLiteral("m-1012")}));
        const int before = m_store->list(QStringLiteral("trash"), false, QString(), 100, 0).size();
        QVERIFY(before >= 2);

        const int removed = m_store->emptyTrash();
        QVERIFY(removed >= 2);
        QCOMPARE(m_store->list(QStringLiteral("trash"), false, QString(), 100, 0).size(), 0);
        QVERIFY(m_store->mail(QStringLiteral("m-1004")).isEmpty());

        QString label;
        QVERIFY(m_store->undoLast(QStringLiteral("ui"), &label));
        QCOMPARE(m_store->list(QStringLiteral("trash"), false, QString(), 100, 0).size(), before);

        // Agent 接口：mail.emptyTrash 与 UI 共用同一条路径。
        int code = 0;
        QString message;
        const QJsonObject result = m_agent->dispatch(QStringLiteral("mail.emptyTrash"), {},
                                                     &code, &message);
        QCOMPARE(code, 0);
        QVERIFY(result.value(QStringLiteral("deleted")).toInt() >= 2);
        QCOMPARE(m_store->list(QStringLiteral("trash"), false, QString(), 100, 0).size(), 0);
    }

    void trashFolderTitleAndSelection()
    {
        const QVariantMap before = m_store->mail(QStringLiteral("m-1004"));
        QCOMPARE(before.value(QStringLiteral("folder")).toString(), QStringLiteral("inbox"));

        // 选中收件箱里的一封邮件，再切到回收站：阅读区不应继续显示它。
        QVERIFY(m_app->selectMailByAgent(QStringLiteral("m-1004")));
        QCOMPARE(m_app->selectedId(), QStringLiteral("m-1004"));
        m_app->setFolder(QStringLiteral("trash"));
        QCOMPARE(m_app->listTitle(), QStringLiteral("回收站"));
        QVERIFY(m_app->selectedId().isEmpty());
    }

    void deletedMailGoesToTrash()
    {
        // 删除 = 移入回收站，邮件还在，回收站里能看到。
        QVERIFY(m_store->trash({QStringLiteral("m-1004")}));
        QCOMPARE(m_store->mail(QStringLiteral("m-1004")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("trash"));

        bool hasTrashFolder = false;
        for (const QVariant &v : m_store->folderList()) {
            const QVariantMap f = v.toMap();
            if (f.value(QStringLiteral("id")).toString() == QStringLiteral("trash")) {
                hasTrashFolder = true;
                QCOMPARE(f.value(QStringLiteral("name")).toString(), QStringLiteral("回收站"));
                QVERIFY(f.value(QStringLiteral("count")).toInt() >= 1);
            }
        }
        QVERIFY(hasTrashFolder);

        QStringList trashIds;
        for (const QVariant &v : m_store->list(QStringLiteral("trash"), false, QString(), 100, 0))
            trashIds << v.toMap().value(QStringLiteral("id")).toString();
        QVERIFY(trashIds.contains(QStringLiteral("m-1004")));
        // 收件箱里已经看不到它
        QVERIFY(!m_store->contains(QStringLiteral("m-1004")) == false);
        QStringList inboxIds;
        for (const QVariant &v : m_store->list(QStringLiteral("inbox"), false, QString(), 100, 0))
            inboxIds << v.toMap().value(QStringLiteral("id")).toString();
        QVERIFY(!inboxIds.contains(QStringLiteral("m-1004")));

        // 撤销能把邮件从回收站恢复。
        QVERIFY(m_store->canUndo());
        QString label;
        QVERIFY(m_store->undoLast(QStringLiteral("ui"), &label));
        QCOMPARE(m_store->mail(QStringLiteral("m-1004")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("inbox"));
    }

    void secondDeleteIsPermanent()
    {
        QVERIFY(m_store->trash({QStringLiteral("m-1004")}));
        QVERIFY(m_app->selectMailByAgent(QStringLiteral("m-1004")));
        // 回收站里再按删除：先确认，确认后永久删除，并且可撤销。
        m_app->trashSelected();
        QVERIFY(m_app->confirmVisible());
        m_app->acceptConfirm();
        QVERIFY(m_store->mail(QStringLiteral("m-1004")).isEmpty());
        QString label;
        QVERIFY(m_store->undoLast(QStringLiteral("ui"), &label));
        QVERIFY(!m_store->mail(QStringLiteral("m-1004")).isEmpty());
        QCOMPARE(m_store->mail(QStringLiteral("m-1004")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("trash"));
    }

    void freshInstallHasNoAccounts()
    {
        // 新装：没有账户、没有邮件，发信会提示先添加账户。
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        MailStore fresh;
        QString error;
        QVERIFY2(fresh.open(dir.path(), &error), qPrintable(error));
        QCOMPARE(fresh.accountList().size(), 0);
        QVERIFY(fresh.currentAccountId().isEmpty());
        QCOMPARE(fresh.model()->count(), 0);

        QString sendError;
        QVERIFY(fresh.send({QStringLiteral("bob@example.com")}, QStringLiteral("hi"),
                           QStringLiteral("body"), QString(), &sendError).isEmpty());
        QCOMPARE(sendError, QStringLiteral("请先添加邮箱账户"));

        const QString id = fresh.createAccount(QStringLiteral("我的邮箱"),
                                               QStringLiteral("me@example.com"), QString());
        QVERIFY(!id.isEmpty());
        QCOMPARE(fresh.currentAccountId(), id);
        QCOMPARE(fresh.accountList().size(), 1);
        QVERIFY(fresh.send({QStringLiteral("bob@example.com")}, QStringLiteral("hi"),
                           QStringLiteral("body"), QString(), &sendError).size() > 0);
    }

    void seedsInbox()
    {
        QCOMPARE(m_store->model()->count(), 12);
        QCOMPARE(m_store->inboxUnread(), 3);
        QCOMPARE(m_store->folderList().size(), 9);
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
        const QString attachmentPath = m_dir.path() + QStringLiteral("/agenda.txt");
        {
            QFile file(attachmentPath);
            QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
            file.write("hello agenda");
        }
        Attachment a;
        a.name = QStringLiteral("agenda.txt");
        a.mime = QStringLiteral("text/plain");
        a.size = 12;
        a.localPath = attachmentPath;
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
        const QByteArray exported = file.readAll();
        QVERIFY(!exported.isEmpty());
        // 导出的是完整 MIME（主题可能被编码），解析后再断言。
        const Mail reparsed = MimeParser::parse(exported, QStringLiteral("test"),
                                                QStringLiteral("sent"));
        QCOMPARE(reparsed.subject, QStringLiteral("附件测试"));
        QCOMPARE(reparsed.attachments.size(), 1);
        QCOMPARE(reparsed.attachments.first().name, QStringLiteral("agenda.txt"));
    }

    void replyTargetsListAndCc()
    {
        const QString id = addListMail();
        const QString replyId = m_store->reply(id, QStringLiteral("回复"), false,
                                               QStringLiteral("agent"));
        const QVariantList replyTo = m_store->mail(replyId).value(QStringLiteral("to")).toList();
        QCOMPARE(replyTo.size(), 1);
        QVERIFY(replyTo.first().toString().contains(QStringLiteral("linux-acpi@vger.kernel.org")));

        const QString allId = m_store->reply(id, QStringLiteral("回复全部"), true,
                                             QStringLiteral("agent"));
        const QVariantMap allMail = m_store->mail(allId);
        bool toHasList = false;
        for (const QVariant &v : allMail.value(QStringLiteral("to")).toList()) {
            if (v.toString().contains(QStringLiteral("linux-acpi@vger.kernel.org")))
                toHasList = true;
        }
        bool ccHasMaintainer = false;
        for (const QVariant &v : allMail.value(QStringLiteral("cc")).toList()) {
            if (v.toString().contains(QStringLiteral("maint@example.com")))
                ccHasMaintainer = true;
        }
        QVERIFY(toHasList);
        QVERIFY(ccHasMaintainer);

        const QString listId = m_store->reply(id, QStringLiteral("列表回复"), false,
                                              QStringLiteral("agent"), nullptr, true);
        const QVariantList listTo = m_store->mail(listId).value(QStringLiteral("to")).toList();
        QCOMPARE(listTo.size(), 1);
        QVERIFY(listTo.first().toString().contains(QStringLiteral("linux-acpi@vger.kernel.org")));
        // 列表邮件回复使用内核惯例的英文引用模板
        const QString replyBody = m_store->mail(listId).value(QStringLiteral("body")).toString();
        QVERIFY2(replyBody.contains(QStringLiteral("On ")) && replyBody.contains(QStringLiteral("wrote:")),
                 qPrintable(replyBody));
    }

    void sendStoresCc()
    {
        const QString id = m_store->send({QStringLiteral("a@b.com")}, QStringLiteral("cc 测试"),
                                          QStringLiteral("正文"), QStringLiteral("agent"), nullptr,
                                          QString(), {QStringLiteral("cc@example.com")});
        QVERIFY(!id.isEmpty());
        const QVariantList cc = m_store->mail(id).value(QStringLiteral("cc")).toList();
        QCOMPARE(cc.size(), 1);
        QCOMPARE(cc.first().toString(), QStringLiteral("cc@example.com"));
    }

    void composeReplyCcAndList()
    {
        const QString id = addListMail();
        m_app->openCompose(QStringLiteral("replyAll"), id);
        QVariantMap data = m_app->composeData();
        QVERIFY2(data.value(QStringLiteral("to")).toString().contains(
                     QStringLiteral("linux-acpi@vger.kernel.org")),
                 qPrintable(data.value(QStringLiteral("to")).toString()));
        QVERIFY2(data.value(QStringLiteral("cc")).toString().contains(
                     QStringLiteral("maint@example.com")),
                 qPrintable(data.value(QStringLiteral("cc")).toString()));
        m_app->openCompose(QStringLiteral("reply"), id);
        QVERIFY(m_app->composeData().value(QStringLiteral("to")).toString().contains(
            QStringLiteral("linux-acpi@vger.kernel.org")));
        m_app->openCompose(QStringLiteral("replyList"), id);
        QVERIFY(m_app->composeData().value(QStringLiteral("to")).toString().contains(
            QStringLiteral("linux-acpi@vger.kernel.org")));
        m_app->closeCompose();
    }

    void sendHtmlFormatAndDraft()
    {
        const QString html = MimeParser::textToHtml(QStringLiteral("第一段\n\n第二段"));
        QVERIFY(html.contains(QStringLiteral("第一段")));
        const QString id = m_store->send({QStringLiteral("a@b.com")}, QStringLiteral("HTML 发送"),
                                         QStringLiteral("第一段\n\n第二段"),
                                         QStringLiteral("agent"), nullptr, html);
        QVERIFY(!id.isEmpty());
        QCOMPARE(m_store->mail(id).value(QStringLiteral("bodyHtml")).toString(), html);
        // MIME 构建（multipart/alternative）由 tst_mime 覆盖，这里只校验数据层持久化

        const QString draftId = m_store->saveDraft(QString(), {QStringLiteral("c@d.com")},
                                                  QStringLiteral("HTML 草稿"),
                                                  QStringLiteral("草稿正文"),
                                                  QStringLiteral("agent"), html);
        QVERIFY(!draftId.isEmpty());
        QCOMPARE(m_store->mail(draftId).value(QStringLiteral("bodyHtml")).toString(), html);
    }

    void composeFormatSwitch()
    {
        m_app->openCompose(QStringLiteral("new"));
        QVERIFY(m_app->composeVisible());
        QCOMPARE(m_app->composeFormat(), QStringLiteral("text"));
        m_app->setComposeFormat(QStringLiteral("html"));
        QCOMPARE(m_app->composeFormat(), QStringLiteral("html"));
        QCOMPARE(m_app->composeData().value(QStringLiteral("format")).toString(),
                 QStringLiteral("html"));
        m_app->closeCompose();
        QVERIFY(!m_app->composeVisible());
    }

    void undoSendRestoresDraftWithoutQueue()
    {
        const QString accountId = m_store->currentAccountId();
        QVERIFY(m_store->updateAccount(accountId,
                                       QVariantMap{{QStringLiteral("smtpHost"), QStringLiteral("127.0.0.1")},
                                                   {QStringLiteral("smtpPort"), 1},
                                                   {QStringLiteral("smtpSecurity"), QStringLiteral("none")},
                                                   {QStringLiteral("username"), QStringLiteral("user")},
                                                   {QStringLiteral("password"), QStringLiteral("pass")}}));
        const QString draftId = m_store->saveDraft(QString(), {QStringLiteral("a@example.com")},
                                                   QStringLiteral("旧主题"), QStringLiteral("旧正文"));
        QVERIFY(!draftId.isEmpty());
        const QString sentId = m_store->sendDraft(draftId, {QStringLiteral("b@example.com")},
                                                  QStringLiteral("新主题"), QStringLiteral("新正文"),
                                                  {}, QStringLiteral("ui"));
        QCOMPARE(sentId, draftId);
        QCOMPARE(m_store->mail(draftId).value(QStringLiteral("smtpStatus")).toString(),
                 QStringLiteral("pending"));
        QCOMPARE(m_store->pendingOutbox().size(), 1);

        QString summary;
        QVERIFY(m_store->undoLast(QStringLiteral("ui"), &summary));
        const QVariantMap restored = m_store->mail(draftId);
        QCOMPARE(restored.value(QStringLiteral("folder")).toString(), QStringLiteral("drafts"));
        QCOMPARE(restored.value(QStringLiteral("subject")).toString(), QStringLiteral("旧主题"));
        QCOMPARE(restored.value(QStringLiteral("body")).toString(), QStringLiteral("旧正文"));
        QVERIFY(restored.value(QStringLiteral("smtpStatus")).toString() != QStringLiteral("pending"));
        QVERIFY(m_store->pendingOutbox().isEmpty());
    }

    void deleteUndoRestoresRawMimeAfterRestart()
    {
        const QByteArray raw =
            "From: Alice <alice@example.com>\r\n"
            "To: me@example.com\r\n"
            "Subject: keep raw\r\n"
            "Message-ID: <keep-raw@example.com>\r\n"
            "X-Custom-Header: hello\r\n"
            "Content-Type: text/plain; charset=UTF-8\r\n\r\n"
            "original body\r\n";
        Mail parsed = MimeParser::parse(raw, m_store->currentAccountId(),
                                        QStringLiteral("inbox"));
        parsed.id = QStringLiteral("m-raw-keep");
        parsed.remoteUid = QStringLiteral("123");
        parsed.remoteFolder = QStringLiteral("INBOX");
        parsed.rawMime = raw;
        QVERIFY(m_store->upsertRemoteMail(parsed));
        // 模拟重启：关闭再打开，内存 Mail 不再带 rawMime。
        QString error;
        m_store->close();
        QVERIFY2(m_store->open(m_dir.path(), &error), qPrintable(error));
        QVERIFY(m_store->rawMime(QStringLiteral("m-raw-keep")) == raw);

        QVERIFY(m_store->deleteForever({QStringLiteral("m-raw-keep")}));
        QVERIFY(m_store->rawMime(QStringLiteral("m-raw-keep")).isEmpty());
        QString summary;
        QVERIFY(m_store->undoLast(QStringLiteral("ui"), &summary));
        QCOMPARE(m_store->rawMime(QStringLiteral("m-raw-keep")), raw);
        QVERIFY(m_store->source(QStringLiteral("m-raw-keep"))
                    .contains(QStringLiteral("X-Custom-Header: hello")));
    }

    void duplicateAttachmentNamesStayDistinct()
    {
        const QByteArray raw =
            "From: Alice <alice@example.com>\r\n"
            "To: me@example.com\r\n"
            "Subject: dup attachments\r\n"
            "Message-ID: <dup-attach@example.com>\r\n"
            "MIME-Version: 1.0\r\n"
            "Content-Type: multipart/mixed; boundary=\"DUP1\"\r\n\r\n"
            "--DUP1\r\n"
            "Content-Type: text/plain; charset=UTF-8\r\n\r\n"
            "body\r\n"
            "--DUP1\r\n"
            "Content-Type: text/plain; name=\"note.txt\"\r\n"
            "Content-Disposition: attachment; filename=\"note.txt\"\r\n"
            "Content-Transfer-Encoding: base64\r\n\r\n"
            "Zmlyc3Q=\r\n"
            "--DUP1\r\n"
            "Content-Type: text/plain; name=\"note.txt\"\r\n"
            "Content-Disposition: attachment; filename=\"note.txt\"\r\n"
            "Content-Transfer-Encoding: base64\r\n\r\n"
            "c2Vjb25k\r\n"
            "--DUP1--\r\n";
        Mail parsed = MimeParser::parse(raw, m_store->currentAccountId(),
                                        QStringLiteral("inbox"));
        parsed.id = QStringLiteral("m-dup-attach");
        parsed.remoteUid = QStringLiteral("124");
        parsed.remoteFolder = QStringLiteral("INBOX");
        parsed.rawMime = raw;
        QVERIFY(m_store->upsertRemoteMail(parsed));
        QCOMPARE(m_store->mail(parsed.id).value(QStringLiteral("attachments")).toList().size(), 2);

        const QString fwdId = m_store->forward(parsed.id, {QStringLiteral("bob@example.com")},
                                               QStringLiteral("FYI"));
        QVERIFY(!fwdId.isEmpty());
        const QVariantList attachments =
            m_store->mail(fwdId).value(QStringLiteral("attachments")).toList();
        QCOMPARE(attachments.size(), 2);
        const QString path0 = attachments.at(0).toMap().value(QStringLiteral("path")).toString();
        const QString path1 = attachments.at(1).toMap().value(QStringLiteral("path")).toString();
        QVERIFY(!path0.isEmpty());
        QVERIFY(!path1.isEmpty());
        QVERIFY(path0 != path1);
        QFile f0(path0);
        QFile f1(path1);
        QVERIFY(f0.open(QIODevice::ReadOnly));
        QVERIFY(f1.open(QIODevice::ReadOnly));
        QCOMPARE(f0.readAll(), QByteArray("first"));
        QCOMPARE(f1.readAll(), QByteArray("second"));
    }

    void duplicateMessageIdBatchPersistsFinalState()
    {
        Mail first;
        first.id = QStringLiteral("m-dup-a");
        first.accountId = m_store->currentAccountId();
        first.fromName = QStringLiteral("A");
        first.fromEmail = QStringLiteral("a@example.com");
        first.to = {m_store->currentAccountEmail()};
        first.subject = QStringLiteral("旧主题");
        first.body = QStringLiteral("old");
        first.date = QDateTime::currentDateTime();
        first.remoteUid = QStringLiteral("31");
        first.remoteFolder = QStringLiteral("INBOX");
        first.messageId = QStringLiteral("dup@example.com");
        Mail second = first;
        second.id.clear();
        second.remoteUid = QStringLiteral("32");
        second.subject = QStringLiteral("新主题");
        second.body = QStringLiteral("new");
        QCOMPARE(m_store->upsertRemoteMails({first, second}), 1);
        QString id;
        for (const QVariant &v : m_store->list(QStringLiteral("inbox"), false, QString(), 100, 0)) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("messageId")).toString() == QStringLiteral("dup@example.com"))
                id = m.value(QStringLiteral("id")).toString();
        }
        QVERIFY(!id.isEmpty());
        QCOMPARE(m_store->mail(id).value(QStringLiteral("remoteUid")).toString(),
                 QStringLiteral("32"));
        QCOMPARE(m_store->mail(id).value(QStringLiteral("subject")).toString(),
                 QStringLiteral("新主题"));

        QString error;
        m_store->close();
        QVERIFY2(m_store->open(m_dir.path(), &error), qPrintable(error));
        QCOMPARE(m_store->mail(id).value(QStringLiteral("remoteUid")).toString(),
                 QStringLiteral("32"));
        QCOMPARE(m_store->mail(id).value(QStringLiteral("subject")).toString(),
                 QStringLiteral("新主题"));
    }

    void htmlSignatureMigrationFlattensOnReopen()
    {
        Mail mail;
        mail.id = QStringLiteral("m-sig-migrate");
        mail.accountId = m_store->currentAccountId();
        mail.fromName = QStringLiteral("张宇");
        mail.fromEmail = QStringLiteral("zhangyu@example.com");
        mail.to = {m_store->currentAccountEmail()};
        mail.subject = QStringLiteral("签名迁移");
        mail.body = QStringLiteral("body");
        mail.date = QDateTime::currentDateTime();
        mail.bodyHtml = QStringLiteral(
            "<div class=\"qqmail_sign\" id=\"wemailsigcontent\">"
            "<table class=\"wecomOutCardWrap\"><tbody><tr><td>"
            "<hr><a href=\"https://work.weixin.qq.com/\">"
            "<table class=\"wecom_custom_card_table_main\"><tbody><tr><td><span>万莫斯</span></td></tr></tbody></table>"
            "</a><a href=\"https://work.weixin.qq.com/\">"
            "<table class=\"wecom_custom_card_table_sub\"><tbody><tr><td><span>张宇</span></td></tr></tbody></table>"
            "</a></td></tr></tbody></table></div>");
        QVERIFY(m_store->upsertRemoteMail(mail));
        // 本测试的首次 open 已把迁移标记写成 1；清掉以模拟“旧版本升级”。
        m_store->setMeta(QStringLiteral("htmlLayoutVersion"), QString());
        QString error;
        m_store->close();
        QVERIFY2(m_store->open(m_dir.path(), &error), qPrintable(error));
        const QVariantMap migrated = m_store->mail(mail.id);
        const QString html = migrated.value(QStringLiteral("bodyHtml")).toString();
        QVERIFY(html.contains(QStringLiteral("万莫斯")));
        QVERIFY(html.contains(QStringLiteral("张宇")));
        QVERIFY(!html.contains(QStringLiteral("wecomOutCardWrap")));
        QCOMPARE(m_store->meta(QStringLiteral("htmlLayoutVersion")), QStringLiteral("7"));
    }

    void htmlMigrationRestoresImagesFromRaw()
    {
        const QByteArray raw =
            "From: Apple <apple@example.com>\r\n"
            "To: me@example.com\r\n"
            "Date: Tue, 17 Nov 2026 16:00:35 +0800 (CST)\r\n"
            "Subject: images\r\n"
            "MIME-Version: 1.0\r\n"
            "Content-Type: text/html; charset=UTF-8\r\n"
            "Content-Transfer-Encoding: 8bit\r\n\r\n"
            "<html><body><table role=\"presentation\"><tr><td>"
            "<p>Hello zelong, welcome.</p></td></tr></table>"
            "<img src=\"https://developer.apple.com/logo.png\" alt=\"Apple\">"
            "</body></html>\r\n";
        Mail mail;
        mail.id = QStringLiteral("m-raw-image");
        mail.accountId = m_store->currentAccountId();
        mail.fromName = QStringLiteral("Apple");
        mail.fromEmail = QStringLiteral("apple@example.com");
        mail.to = {m_store->currentAccountEmail()};
        mail.subject = QStringLiteral("images");
        mail.body = QStringLiteral("旧正文");
        mail.bodyHtml = QStringLiteral("<div>旧占位 [图片]</div>");
        mail.date = QDateTime::currentDateTime();
        mail.remoteUid = QStringLiteral("500");
        mail.remoteFolder = QStringLiteral("INBOX");
        mail.rawMime = raw;
        QVERIFY(m_store->upsertRemoteMail(mail));
        m_store->setMeta(QStringLiteral("htmlLayoutVersion"), QString());
        QString error;
        m_store->close();
        QVERIFY2(m_store->open(m_dir.path(), &error), qPrintable(error));
        const QString html = m_store->mail(mail.id).value(QStringLiteral("bodyHtml")).toString();
        QVERIFY2(html.contains(QStringLiteral("<img")), qPrintable(html));
        QVERIFY(html.contains(QStringLiteral("https://developer.apple.com/logo.png")));
        QVERIFY(!html.contains(QStringLiteral("role=\"presentation\"")));
        QVERIFY(html.contains(QStringLiteral("Hello zelong")));
        QCOMPARE(m_store->mail(mail.id).value(QStringLiteral("date")).toString(),
                 QStringLiteral("2026-11-17T08:00:35Z"));
    }

    void exportWithoutRawKeepsOriginalSender()
    {
        Mail mail;
        mail.id = QStringLiteral("m-local-sender");
        mail.accountId = m_store->currentAccountId();
        mail.fromName = QStringLiteral("Sender Name");
        mail.fromEmail = QStringLiteral("sender@example.invalid");
        mail.to = {m_store->currentAccountEmail()};
        mail.subject = QStringLiteral("历史草稿");
        mail.body = QStringLiteral("body");
        mail.date = QDateTime::currentDateTime();
        QVERIFY(m_store->upsertRemoteMail(mail));
        const QString path = m_dir.path() + QStringLiteral("/local-sender.eml");
        QString error;
        QVERIFY2(m_store->exportEml(mail.id, path, &error), qPrintable(error));
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QByteArray payload = file.readAll();
        const Mail reparsed = MimeParser::parse(payload, m_store->currentAccountId(),
                                                QStringLiteral("sent"));
        QCOMPARE(reparsed.fromName, QStringLiteral("Sender Name"));
        QCOMPARE(reparsed.fromEmail, QStringLiteral("sender@example.invalid"));
    }

    void smtpResultPersistenceFallback()
    {
        const QString accountId = m_store->currentAccountId();
        QVERIFY(m_store->updateAccount(accountId,
                                       QVariantMap{{QStringLiteral("smtpHost"), QStringLiteral("127.0.0.1")},
                                                   {QStringLiteral("smtpPort"), 1},
                                                   {QStringLiteral("smtpSecurity"), QStringLiteral("none")},
                                                   {QStringLiteral("username"), QStringLiteral("user")},
                                                   {QStringLiteral("password"), QStringLiteral("pass")}}));
        const QString id = m_store->send({QStringLiteral("a@example.com")},
                                         QStringLiteral("SMTP 已接收但写盘失败"),
                                         QStringLiteral("body"));
        QVERIFY(!id.isEmpty());
        QCOMPARE(m_store->pendingOutbox().size(), 1);

        m_store->close();
        // 本地数据库不可写：结果保存失败，但服务器已经接收，不能再次入队。
        QVERIFY(!m_store->setSmtpResult(id, QStringLiteral("sent"), QString()));
        QVERIFY(m_store->pendingOutbox().isEmpty());

        QString error;
        QVERIFY2(m_store->open(m_dir.path(), &error), qPrintable(error));
        QCOMPARE(m_store->mail(id).value(QStringLiteral("smtpStatus")).toString(),
                 QStringLiteral("sent"));
    }

    void composeIdentityFollowsDraftAccount()
    {
        const QString accountA = m_store->currentAccountId();
        const QString draftId = m_store->saveDraft(QString(), {QStringLiteral("dest@example.com")},
                                                   QStringLiteral("A 的草稿"),
                                                   QStringLiteral("正文"));
        QVERIFY(!draftId.isEmpty());
        const QString accountB = m_store->createAccount(QStringLiteral("B"),
                                                         QStringLiteral("b@example.com"), QString());
        QVERIFY(m_store->setCurrentAccount(accountB));
        m_app->openDraft(draftId);
        QCOMPARE(m_app->composeData().value(QStringLiteral("accountId")).toString(), accountA);
        QCOMPARE(m_app->composeData().value(QStringLiteral("fromEmail")).toString(),
                 m_store->account(accountA).value(QStringLiteral("email")).toString());
        QVERIFY(m_app->sendOpenCompose(QStringLiteral("ui")));
        const QVariantMap sent = m_store->mail(draftId);
        QCOMPARE(sent.value(QStringLiteral("folder")).toString(), QStringLiteral("sent"));
        QCOMPARE(sent.value(QStringLiteral("accountId")).toString(), accountA);
        QCOMPARE(sent.value(QStringLiteral("fromEmail")).toString(),
                 m_store->account(accountA).value(QStringLiteral("email")).toString());
    }

    void undoDeleteAfterUidValidityChangeDropsRemoteUid()
    {
        Mail mail;
        mail.id = QStringLiteral("m-reval");
        mail.accountId = m_store->currentAccountId();
        mail.fromName = QStringLiteral("A");
        mail.fromEmail = QStringLiteral("a@example.com");
        mail.to = {m_store->currentAccountEmail()};
        mail.subject = QStringLiteral("代次测试");
        mail.body = QStringLiteral("body");
        mail.date = QDateTime::currentDateTime();
        mail.remoteUid = QStringLiteral("1");
        mail.remoteFolder = QStringLiteral("INBOX");
        QVERIFY(m_store->upsertRemoteMail(mail));
        m_store->setRemoteUidValidity(mail.accountId, QStringLiteral("INBOX"), 7);

        QVERIFY(m_store->deleteForever({mail.id}));
        m_store->setRemoteUidValidity(mail.accountId, QStringLiteral("INBOX"), 8);
        QString summary;
        QVERIFY(m_store->undoLast(QStringLiteral("ui"), &summary));
        const QVariantMap restored = m_store->mail(mail.id);
        QVERIFY(restored.value(QStringLiteral("remoteUid")).toString().isEmpty());
        QVERIFY(restored.value(QStringLiteral("remoteFolder")).toString().isEmpty());
    }

    void replyAndForwardFailWhenDatabaseClosed()
    {
        m_store->close();
        QString error;
        const QString replyId = m_store->reply(QStringLiteral("m-1001"),
                                              QStringLiteral("reply body"), false,
                                              QStringLiteral("agent"), &error);
        QVERIFY(replyId.isEmpty());
        QVERIFY2(error.contains(QStringLiteral("保存回复失败")), qPrintable(error));

        error.clear();
        const QString fwdId = m_store->forward(QStringLiteral("m-1001"),
                                               {QStringLiteral("b@example.com")},
                                               QStringLiteral("fwd"), QStringLiteral("agent"),
                                               &error);
        QVERIFY(fwdId.isEmpty());
        QVERIFY2(error.contains(QStringLiteral("保存转发失败")), qPrintable(error));
    }

    void undoTaskEditBecomesDirty()
    {
        const QString id = m_store->createTask(QStringLiteral("原标题"), QDateTime(),
                                                QString(), QString(), 1,
                                                m_store->currentAccountId());
        QVERIFY(!id.isEmpty());
        QVERIFY(m_store->markTaskSynced(id, QStringLiteral("\"e1\""),
                                        QStringLiteral("http://cal/task.ics")));
        QVERIFY(!m_store->task(id).value(QStringLiteral("dirty")).toBool());
        QVERIFY(m_store->updateTask(id, QVariantMap{{QStringLiteral("title"),
                                                      QStringLiteral("新标题")}}));
        QString summary;
        QVERIFY(m_store->undoLast(QStringLiteral("ui"), &summary));
        const QVariantMap task = m_store->task(id);
        QCOMPARE(task.value(QStringLiteral("title")).toString(), QStringLiteral("原标题"));
        QVERIFY(task.value(QStringLiteral("dirty")).toBool());
        QCOMPARE(task.value(QStringLiteral("etag")).toString(), QStringLiteral("\"e1\""));
    }

    void outboxAttemptPreventsStaleResult()
    {
        const QString accountId = m_store->currentAccountId();
        QVERIFY(m_store->updateAccount(accountId,
                                       QVariantMap{{QStringLiteral("smtpHost"), QStringLiteral("127.0.0.1")},
                                                   {QStringLiteral("smtpPort"), 1},
                                                   {QStringLiteral("smtpSecurity"), QStringLiteral("none")},
                                                   {QStringLiteral("username"), QStringLiteral("user")},
                                                   {QStringLiteral("password"), QStringLiteral("pass")}}));
        const QString draftId = m_store->saveDraft(QString(), {QStringLiteral("a@example.com")},
                                                   QStringLiteral("主题"), QStringLiteral("正文"));
        QVERIFY(!draftId.isEmpty());
        QVERIFY(!m_store->sendDraft(draftId, {QStringLiteral("a@example.com")},
                                    QStringLiteral("主题"), QStringLiteral("正文"),
                                    {}, QStringLiteral("ui")).isEmpty());
        const QString firstAttempt = m_store->mail(draftId)
                                         .value(QStringLiteral("smtpAttempt")).toString();
        QVERIFY(!firstAttempt.isEmpty());
        QString summary;
        QVERIFY(m_store->undoLast(QStringLiteral("ui"), &summary));
        QVERIFY(m_store->mail(draftId).value(QStringLiteral("smtpAttempt")).toString().isEmpty());

        QVERIFY(!m_store->sendDraft(draftId, {QStringLiteral("b@example.com")},
                                    QStringLiteral("主题"), QStringLiteral("新正文"),
                                    {}, QStringLiteral("ui")).isEmpty());
        const QString secondAttempt = m_store->mail(draftId)
                                          .value(QStringLiteral("smtpAttempt")).toString();
        QVERIFY(!secondAttempt.isEmpty());
        QVERIFY(firstAttempt != secondAttempt);

        // 旧投递任务返回的 sent 不能覆盖新版本。
        QVERIFY(!m_store->setSmtpResult(draftId, QStringLiteral("sent"), QString(), firstAttempt));
        QCOMPARE(m_store->mail(draftId).value(QStringLiteral("smtpStatus")).toString(),
                 QStringLiteral("pending"));
        QVERIFY(m_store->setSmtpResult(draftId, QStringLiteral("sent"), QString(), secondAttempt));
        QCOMPARE(m_store->mail(draftId).value(QStringLiteral("smtpStatus")).toString(),
                 QStringLiteral("sent"));
    }

    void startupMarksUnknownSmtpDeliveryFailed()
    {
        const QString accountId = m_store->currentAccountId();
        QVERIFY(m_store->updateAccount(accountId,
                                       QVariantMap{{QStringLiteral("smtpHost"), QStringLiteral("127.0.0.1")},
                                                   {QStringLiteral("smtpPort"), 1},
                                                   {QStringLiteral("smtpSecurity"), QStringLiteral("none")},
                                                   {QStringLiteral("username"), QStringLiteral("user")},
                                                   {QStringLiteral("password"), QStringLiteral("pass")}}));
        const QString id = m_store->send({QStringLiteral("a@example.com")},
                                         QStringLiteral("结果未知"), QStringLiteral("body"));
        QVERIFY(!id.isEmpty());
        const QString attempt = m_store->mail(id).value(QStringLiteral("smtpAttempt")).toString();
        QVERIFY(!attempt.isEmpty());
        m_store->close();
        QFile inflight(m_dir.path() + QStringLiteral("/smtp-inflight.log"));
        QVERIFY(inflight.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text));
        inflight.write(id.toUtf8() + ' ' + attempt.toUtf8() + '\n');
        inflight.close();
        QString error;
        QVERIFY2(m_store->open(m_dir.path(), &error), qPrintable(error));
        const QVariantMap mail = m_store->mail(id);
        QCOMPARE(mail.value(QStringLiteral("smtpStatus")).toString(), QStringLiteral("failed"));
        QVERIFY(mail.value(QStringLiteral("smtpError")).toString().contains(QStringLiteral("结果未知")));
        QVERIFY(m_store->pendingOutbox().isEmpty());
    }

    void deleteConfirmBindsOriginalMail()
    {
        m_app->selectMail(QStringLiteral("m-1001"));
        m_app->trashSelected();
        m_app->selectMail(QStringLiteral("m-1001"));
        QCOMPARE(m_store->mail(QStringLiteral("m-1001")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("trash"));
        m_app->trashSelected(); // 打开永久删除确认
        QVERIFY(m_app->confirmVisible());
        // 弹窗期间选择被改到另一封邮件（模拟 Agent 操作）。
        m_app->selectMail(QStringLiteral("m-1002"));
        m_app->acceptConfirm();
        QVERIFY(!m_store->contains(QStringLiteral("m-1001")));
        QVERIFY(m_store->contains(QStringLiteral("m-1002")));
    }

    void undoStarKeepsDeliveryStatus()
    {
        const QString id = m_store->send({QStringLiteral("a@example.com")},
                                         QStringLiteral("投递中的邮件"), QStringLiteral("body"));
        QVERIFY(!id.isEmpty());
        m_store->setSmtpResult(id, QStringLiteral("pending"), QString());
        QVERIFY(m_store->star({id}, true));
        m_store->setSmtpResult(id, QStringLiteral("sent"), QString());
        QString summary;
        QVERIFY(m_store->undoLast(QStringLiteral("ui"), &summary));
        const QVariantMap mail = m_store->mail(id);
        QVERIFY(!mail.value(QStringLiteral("starred")).toBool());
        // 撤销星标不能把后台投递状态回滚成 pending，否则会重复发送。
        QCOMPARE(mail.value(QStringLiteral("smtpStatus")).toString(), QStringLiteral("sent"));
    }

    void closedDatabaseRejectsWrites()
    {
        m_store->close();
        QString error;
        const QString draftId = m_store->saveDraft(QString(), {QStringLiteral("a@example.com")},
                                                  QStringLiteral("不会保存"), QStringLiteral("body"));
        QVERIFY(draftId.isEmpty());
        const QString sentId = m_store->send({QStringLiteral("a@example.com")},
                                             QStringLiteral("不会发送"), QStringLiteral("body"),
                                             QStringLiteral("ui"), &error);
        QVERIFY(sentId.isEmpty());
        QVERIFY2(error.contains(QStringLiteral("保存")), qPrintable(error));
    }

    void deletedRemoteUidKeepsTombstone()
    {
        Mail mail;
        mail.id = QStringLiteral("m-tomb");
        mail.accountId = m_store->currentAccountId();
        mail.fromName = QStringLiteral("Alice");
        mail.fromEmail = QStringLiteral("alice@example.com");
        mail.to = {m_store->currentAccountEmail()};
        mail.subject = QStringLiteral("会被删除的服务器邮件");
        mail.body = QStringLiteral("body");
        mail.date = QDateTime::currentDateTime();
        mail.remoteUid = QStringLiteral("77");
        mail.remoteFolder = QStringLiteral("INBOX");
        QVERIFY(m_store->upsertRemoteMail(mail));
        QVERIFY(m_store->knownRemoteUids(mail.accountId, QStringLiteral("INBOX"))
                    .contains(QStringLiteral("77")));

        QVERIFY(m_store->deleteForever({QStringLiteral("m-tomb")}));
        QVERIFY(!m_store->contains(QStringLiteral("m-tomb")));
        // 服务器上还留着这封邮件；同步时必须跳过它，不能重新下载。
        QVERIFY(m_store->knownRemoteUids(mail.accountId, QStringLiteral("INBOX"))
                    .contains(QStringLiteral("77")));

        QString summary;
        QVERIFY(m_store->undoLast(QStringLiteral("ui"), &summary));
        QVERIFY(m_store->contains(QStringLiteral("m-tomb")));
        QVERIFY(m_store->knownRemoteUids(mail.accountId, QStringLiteral("INBOX"))
                    .contains(QStringLiteral("77")));
    }

    void retryFailedSendsIsAccountScoped()
    {
        const QString accountA = m_store->currentAccountId();
        const QString accountB = m_store->createAccount(QStringLiteral("B 邮箱"),
                                                         QStringLiteral("b@example.com"), QString());
        QVERIFY(!accountB.isEmpty());

        QVERIFY(m_store->setCurrentAccount(accountB));
        const QString mailB = m_store->send({QStringLiteral("x@example.com")},
                                             QStringLiteral("B 的失败邮件"), QStringLiteral("b"));
        QVERIFY(!mailB.isEmpty());
        m_store->setSmtpResult(mailB, QStringLiteral("failed"), QStringLiteral("B fail"));

        QVERIFY(m_store->setCurrentAccount(accountA));
        const QString mailA = m_store->send({QStringLiteral("x@example.com")},
                                             QStringLiteral("A 的失败邮件"), QStringLiteral("a"));
        QVERIFY(!mailA.isEmpty());
        m_store->setSmtpResult(mailA, QStringLiteral("failed"), QStringLiteral("A fail"));

        QCOMPARE(m_store->retryOutboxForAccount(accountA), 1);
        QCOMPARE(m_store->mail(mailA).value(QStringLiteral("smtpStatus")).toString(),
                 QStringLiteral("pending"));
        QCOMPARE(m_store->mail(mailB).value(QStringLiteral("smtpStatus")).toString(),
                 QStringLiteral("failed"));
    }

    void remoteRawMimeExportAndForward()
    {
        const QByteArray raw =
            "From: Alice <alice@example.com>\r\n"
            "To: me@example.com\r\n"
            "Subject: raw mime\r\n"
            "Message-ID: <orig-99@example.com>\r\n"
            "MIME-Version: 1.0\r\n"
            "Content-Type: multipart/mixed; boundary=\"RB1\"\r\n\r\n"
            "--RB1\r\n"
            "Content-Type: text/plain; charset=UTF-8\r\n\r\n"
            "原始正文\r\n"
            "--RB1\r\n"
            "Content-Type: text/plain; name=\"note.txt\"\r\n"
            "Content-Disposition: attachment; filename=\"note.txt\"\r\n"
            "Content-Transfer-Encoding: base64\r\n\r\n"
            "aGVsbG8gYXR0YWNobWVudA==\r\n"
            "--RB1--\r\n";
        Mail parsed = MimeParser::parse(raw, m_store->currentAccountId(),
                                        QStringLiteral("inbox"));
        parsed.id = QStringLiteral("m-raw");
        parsed.remoteUid = QStringLiteral("99");
        parsed.remoteFolder = QStringLiteral("INBOX");
        parsed.rawMime = raw;
        QVERIFY(m_store->upsertRemoteMail(parsed));
        QCOMPARE(m_store->rawMime(QStringLiteral("m-raw")), raw);
        QVERIFY(m_store->source(QStringLiteral("m-raw"))
                    .contains(QStringLiteral("orig-99@example.com")));

        const QString emlPath = m_dir.path() + QStringLiteral("/raw.eml");
        QString error;
        QVERIFY2(m_store->exportEml(QStringLiteral("m-raw"), emlPath, &error), qPrintable(error));
        QFile eml(emlPath);
        QVERIFY(eml.open(QIODevice::ReadOnly));
        const QByteArray exported = eml.readAll();
        QVERIFY(exported.contains("orig-99@example.com"));
        QVERIFY(exported.contains("aGVsbG8gYXR0YWNobWVudA=="));

        const QString fwdId = m_store->forward(QStringLiteral("m-raw"),
                                               {QStringLiteral("bob@example.com")},
                                               QStringLiteral("FYI"));
        QVERIFY2(!fwdId.isEmpty(), qPrintable(error));
        const QVariantList attachments =
            m_store->mail(fwdId).value(QStringLiteral("attachments")).toList();
        QCOMPARE(attachments.size(), 1);
        const QString localPath = attachments.first().toMap()
                                      .value(QStringLiteral("path")).toString();
        QVERIFY2(!localPath.isEmpty(), "转发附件必须从原始 MIME 取到内容");
        QFile content(localPath);
        QVERIFY(content.open(QIODevice::ReadOnly));
        QCOMPARE(content.readAll(), QByteArray("hello attachment"));
    }

    void composeFormatKeepsTypedContent()
    {
        m_app->openComposeWith(QStringLiteral("orig@example.com"), QStringLiteral("原主题"),
                               QStringLiteral("原正文"));
        const int revision = m_app->composeRevision();
        m_app->updateComposeField(QStringLiteral("to"), QStringLiteral("typed@example.com"));
        m_app->updateComposeField(QStringLiteral("cc"), QStringLiteral("cc@example.com"));
        m_app->updateComposeField(QStringLiteral("subject"), QStringLiteral("打字后的主题"));
        m_app->updateComposeField(QStringLiteral("body"), QStringLiteral("打字后的正文"));

        m_app->setComposeFormat(QStringLiteral("html"));
        // 切格式不能递增 revision，否则 QML 会从旧快照重载输入框。
        QCOMPARE(m_app->composeRevision(), revision);
        QCOMPARE(m_app->composeData().value(QStringLiteral("to")).toString(),
                 QStringLiteral("typed@example.com"));
        QCOMPARE(m_app->composeData().value(QStringLiteral("subject")).toString(),
                 QStringLiteral("打字后的主题"));
        QVERIFY(m_app->sendCompose(QStringLiteral("typed@example.com"),
                                   QStringLiteral("cc@example.com"),
                                   QStringLiteral("打字后的主题"), QStringLiteral("打字后的正文")));
        const QString sentId = m_store->list(QStringLiteral("sent"), false, QString(), 20, 0)
                                   .first().toMap().value(QStringLiteral("id")).toString();
        const QVariantMap sent = m_store->mail(sentId);
        QCOMPARE(sent.value(QStringLiteral("subject")).toString(), QStringLiteral("打字后的主题"));
        QCOMPARE(sent.value(QStringLiteral("body")).toString(), QStringLiteral("打字后的正文"));
        QVERIFY(!sent.value(QStringLiteral("bodyHtml")).toString().isEmpty());
    }

    void composeReplyKeepsThread()
    {
        const QString originalId = addListMail();
        const QVariantMap original = m_store->mail(originalId);
        m_app->openCompose(QStringLiteral("reply"), originalId);
        m_app->updateComposeField(QStringLiteral("body"), QStringLiteral("我的回复正文"));
        QVERIFY(m_app->sendOpenCompose(QStringLiteral("ui")));
        const QString sentId = m_store->list(QStringLiteral("sent"), false, QString(), 20, 0)
                                   .first().toMap().value(QStringLiteral("id")).toString();
        const QVariantMap sent = m_store->mail(sentId);
        QCOMPARE(sent.value(QStringLiteral("threadId")).toString(),
                 original.value(QStringLiteral("threadId")).toString());
        QCOMPARE(sent.value(QStringLiteral("inReplyTo")).toString(),
                 QStringLiteral("list-1@example.com"));
        QVERIFY(sent.value(QStringLiteral("references")).toList().contains(
            QStringLiteral("list-1@example.com")));
        QCOMPARE(sent.value(QStringLiteral("body")).toString(), QStringLiteral("我的回复正文"));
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


    void filterStateAndLabelFolder()
    {
        m_store->setFolder(QStringLiteral("starred"));
        QVERIFY(m_store->model()->count() >= 1);
        for (int i = 0; i < m_store->model()->count(); ++i)
            QVERIFY(m_store->model()->at(i).value(QStringLiteral("starred")).toBool());

        m_store->setUnreadOnly(true);
        QCOMPARE(m_store->model()->count(), 0);

        m_store->setFilter(QStringLiteral("inbox"), true, QString());
        QCOMPARE(m_store->model()->count(), 3);
        for (int i = 0; i < m_store->model()->count(); ++i) {
            const QVariantMap row = m_store->model()->at(i);
            QCOMPARE(row.value(QStringLiteral("folder")).toString(), QStringLiteral("inbox"));
            QVERIFY(row.value(QStringLiteral("unread")).toBool());
        }

        m_store->setFilter(QStringLiteral("inbox"), false, QStringLiteral("from:张璐"));
        QVERIFY(m_store->model()->count() >= 1);
        for (int i = 0; i < m_store->model()->count(); ++i)
            QCOMPARE(m_store->model()->at(i).value(QStringLiteral("fromName")).toString(),
                     QStringLiteral("张璐"));
        QCOMPARE(m_store->listTitle(), QStringLiteral("搜索结果"));

        m_store->setFilter(QStringLiteral("label:project"), false, QString());
        QCOMPARE(m_store->model()->count(), 3);
        QCOMPARE(m_store->listTitle(), QStringLiteral("项目"));
        for (int i = 0; i < m_store->model()->count(); ++i)
            QVERIFY(m_store->model()->at(i).value(QStringLiteral("labels")).toList()
                        .contains(QStringLiteral("project")));

        m_store->setFilter(QStringLiteral("inbox"), false, QString());
    }

    void paginationAndListShape()
    {
        const QVariantList page1 = m_store->list(QStringLiteral("inbox"), false, QString(), 3, 0);
        const QVariantList page2 = m_store->list(QStringLiteral("inbox"), false, QString(), 3, 3);
        QCOMPARE(page1.size(), 3);
        QCOMPARE(page2.size(), 3);
        const QStringList ids1 = idsFrom(page1);
        const QStringList ids2 = idsFrom(page2);
        for (const QString &id : ids2)
            QVERIFY(!ids1.contains(id));
        QCOMPARE(m_store->list(QStringLiteral("inbox"), false, QString(), 100, 0).size(), 12);

        const QVariantMap row = page1.first().toMap();
        QVERIFY(row.contains(QStringLiteral("threadId")));
        QVERIFY(row.contains(QStringLiteral("labelNames")));
        QVERIFY(row.contains(QStringLiteral("threadCount")));
        QVERIFY(row.contains(QStringLiteral("threadUnread")));
        QCOMPARE(row.value(QStringLiteral("threadCount")).toInt(), 2);
        QVERIFY(!row.contains(QStringLiteral("body")));
    }

    void noopMutations()
    {
        QVERIFY(!m_store->move({QStringLiteral("m-1001")}, QStringLiteral("nope")));
        QVERIFY(!m_store->archive({QStringLiteral("m-1010")}));
        QVERIFY(!m_store->trash({QStringLiteral("m-1012")}));
        QVERIFY(!m_store->star({QStringLiteral("m-1004")}, true));
        QVERIFY(!m_store->markRead({QStringLiteral("m-1001")}, true));
        QVERIFY(!m_store->setLabel(QStringLiteral("m-1001"), QStringLiteral("missing"), true));
        QVERIFY(!m_store->setLabel(QStringLiteral("nope"), QStringLiteral("project"), true));
        QVERIFY(m_store->hasLabel(QStringLiteral("project")));
        QVERIFY(!m_store->hasLabel(QStringLiteral("missing")));
    }

    void replyLifecycle()
    {
        QString error;
        QVERIFY(m_store->mail(QStringLiteral("m-1002")).value(QStringLiteral("unread")).toBool());
        const QString replyId = m_store->reply(QStringLiteral("m-1002"), QStringLiteral("收到，我来跟进。"),
                                              false, QStringLiteral("ui"), &error);
        QVERIFY2(!replyId.isEmpty(), qPrintable(error));
        const QVariantMap reply = m_store->mail(replyId);
        QCOMPARE(reply.value(QStringLiteral("folder")).toString(), QStringLiteral("sent"));
        QCOMPARE(reply.value(QStringLiteral("subject")).toString(), QStringLiteral("Re: 测试计划更新"));
        QCOMPARE(reply.value(QStringLiteral("threadId")).toString(), QStringLiteral("t-1002"));
        QVERIFY(reply.value(QStringLiteral("body")).toString().contains(QStringLiteral("收到，我来跟进")));
        QVERIFY(reply.value(QStringLiteral("body")).toString().contains(QStringLiteral("写道")));
        QVERIFY(!m_store->mail(QStringLiteral("m-1002")).value(QStringLiteral("unread")).toBool());
        QCOMPARE(m_store->inboxUnread(), 2);

        QVERIFY(m_store->canUndo());
        QVERIFY(m_store->undoLast(QStringLiteral("ui"), &error));
        QVERIFY(!m_store->contains(replyId));
        QVERIFY(m_store->mail(QStringLiteral("m-1002")).value(QStringLiteral("unread")).toBool());
        QCOMPARE(m_store->inboxUnread(), 3);
    }

    void forwardLifecycle()
    {
        QString error;
        const QString fwdId = m_store->forward(QStringLiteral("m-1001"),
                                              {QStringLiteral("client@example.com")},
                                              QStringLiteral("FYI"), QStringLiteral("ui"), &error);
        QVERIFY2(!fwdId.isEmpty(), qPrintable(error));
        const QVariantMap fwd = m_store->mail(fwdId);
        QCOMPARE(fwd.value(QStringLiteral("folder")).toString(), QStringLiteral("sent"));
        QCOMPARE(fwd.value(QStringLiteral("subject")).toString(), QStringLiteral("Fwd: 本周设计评审"));
        QCOMPARE(fwd.value(QStringLiteral("attachments")).toList().size(), 1);
        QCOMPARE(fwd.value(QStringLiteral("attachments")).toList().first().toMap()
                     .value(QStringLiteral("name")).toString(), QStringLiteral("设计评审议程.pdf"));
        QVERIFY(fwd.value(QStringLiteral("body")).toString().contains(QStringLiteral("转发邮件")));
        QCOMPARE(m_store->mail(QStringLiteral("m-1001")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("inbox"));

        error.clear();
        QVERIFY(m_store->forward(QStringLiteral("m-1001"), {}, QStringLiteral("x"), QStringLiteral("ui"),
                                 &error).isEmpty());
        QVERIFY(error.contains(QStringLiteral("收件人")));
    }

    void draftLifecycle()
    {
        const int before = m_store->list(QStringLiteral("drafts"), false, QString(), 100, 0).size();
        const QString draftId = m_store->saveDraft(QString(), {QStringLiteral("a@b.com")},
                                                   QStringLiteral("草稿一"), QStringLiteral("正文一"));
        QVERIFY(!draftId.isEmpty());
        QCOMPARE(m_store->list(QStringLiteral("drafts"), false, QString(), 100, 0).size(), before + 1);

        const QString updated = m_store->saveDraft(draftId, {QStringLiteral("a@b.com")},
                                                   QStringLiteral("草稿二"), QStringLiteral("正文二"));
        QCOMPARE(updated, draftId);
        QCOMPARE(m_store->mail(draftId).value(QStringLiteral("subject")).toString(),
                 QStringLiteral("草稿二"));
        QCOMPARE(m_store->list(QStringLiteral("drafts"), false, QString(), 100, 0).size(), before + 1);

        const QString attachmentPath = m_dir.path() + QStringLiteral("/draft.txt");
        {
            QFile file(attachmentPath);
            QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
            file.write("hello");
        }
        Attachment a;
        a.name = QStringLiteral("draft.txt");
        a.mime = QStringLiteral("text/plain");
        a.size = 5;
        a.localPath = attachmentPath;
        QString error;
        const QString sentId = m_store->sendDraft(draftId, {QStringLiteral("a@b.com")},
                                                  QStringLiteral("草稿二"), QStringLiteral("正文二"),
                                                  {a}, QStringLiteral("ui"), &error);
        QVERIFY2(sentId == draftId, qPrintable(error));
        QCOMPARE(m_store->mail(draftId).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("sent"));
        QCOMPARE(m_store->mail(draftId).value(QStringLiteral("attachments")).toList().size(), 1);

        QVERIFY(m_store->undoLast(QStringLiteral("ui"), &error));
        QCOMPARE(m_store->mail(draftId).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("drafts"));
    }

    void persistenceRoundTrip()
    {
        m_store->setSignature(QStringLiteral("-- \n持久化签名"));
        m_store->setView(true, 1);
        const QString labelId = m_store->createLabel(QStringLiteral("持久标签"));
        QVERIFY(!labelId.isEmpty());
        QVERIFY(m_store->setLabel(QStringLiteral("m-1005"), labelId, true));
        QVERIFY(m_store->star({QStringLiteral("m-1005")}, true));
        const QString draftId = m_store->saveDraft(QString(), {QStringLiteral("a@b.com")},
                                                   QStringLiteral("持久草稿"), QStringLiteral("正文"));

        QString error;
        m_store->setDemoSeed(true);
        QVERIFY2(m_store->open(m_dir.path(), &error), qPrintable(error));
        QCOMPARE(m_store->signature(), QStringLiteral("-- \n持久化签名"));
        QVERIFY(m_store->threaded());
        QCOMPARE(m_store->sortMode(), 1);
        QVERIFY(m_store->hasLabel(labelId));
        QCOMPARE(m_store->labelName(labelId), QStringLiteral("持久标签"));
        QVERIFY(m_store->contains(draftId));
        QCOMPARE(m_store->mail(draftId).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("drafts"));
        QVERIFY(m_store->mail(QStringLiteral("m-1005")).value(QStringLiteral("labels")).toList()
                    .contains(labelId));
        QVERIFY(m_store->mail(QStringLiteral("m-1005")).value(QStringLiteral("starred")).toBool());
    }

    void controllerSelection()
    {
        m_app->selectMail(QStringLiteral("m-1002"));
        QCOMPARE(m_app->selectedId(), QStringLiteral("m-1002"));
        QVERIFY(!m_store->mail(QStringLiteral("m-1002")).value(QStringLiteral("unread")).toBool());
        QCOMPARE(m_store->inboxUnread(), 2);
        QVERIFY(!m_app->threadMails().isEmpty());

        const QString first = m_app->selectedId();
        m_app->selectRelative(1);
        QVERIFY(m_app->selectedId() != first);
        m_app->selectRelative(-1);
        QCOMPARE(m_app->selectedId(), first);

        m_app->clearSelection();
        QVERIFY(!m_app->hasSelection());

        QVERIFY(m_app->selectMailByAgent(QStringLiteral("m-1007")));
        QVERIFY(m_store->mail(QStringLiteral("m-1007")).value(QStringLiteral("unread")).toBool());
        QCOMPARE(m_app->selectedId(), QStringLiteral("m-1007"));

        m_app->setQuery(QStringLiteral("评审"));
        m_app->setFolder(QStringLiteral("archive"));
        QCOMPARE(m_app->folder(), QStringLiteral("archive"));
        QVERIFY(m_app->query().isEmpty());
    }

    void controllerCompose()
    {
        m_store->setSignature(QStringLiteral("-- \n签名测试"));
        m_app->openCompose(QStringLiteral("reply"), QStringLiteral("m-1001"));
        QVERIFY(m_app->composeVisible());
        QVERIFY(m_app->composeData().value(QStringLiteral("to")).toString().contains(QStringLiteral("lin.ji")));
        QCOMPARE(m_app->composeData().value(QStringLiteral("subject")).toString(),
                 QStringLiteral("Re: 本周设计评审"));
        QVERIFY(m_app->composeData().value(QStringLiteral("quote")).toString().contains(QStringLiteral("14:30")));
        QVERIFY(m_app->composeData().value(QStringLiteral("body")).toString().contains(QStringLiteral("签名测试")));
        m_app->closeCompose();

        m_app->openCompose(QStringLiteral("forward"), QStringLiteral("m-1001"));
        QCOMPARE(m_app->composeData().value(QStringLiteral("attachments")).toList().size(), 1);
        QCOMPARE(m_app->composeData().value(QStringLiteral("subject")).toString(),
                 QStringLiteral("Fwd: 本周设计评审"));
        m_app->closeCompose();

        m_app->openComposeWith(QStringLiteral("a@b.com, c@d.com"), QStringLiteral("直接写"),
                               QStringLiteral("正文"));
        QVERIFY(m_app->composeVisible());
        QCOMPARE(m_app->composeData().value(QStringLiteral("subject")).toString(),
                 QStringLiteral("直接写"));
        const int sentBefore = m_store->list(QStringLiteral("sent"), false, QString(), 100, 0).size();
        QVERIFY(m_app->sendCompose(QStringLiteral("a@b.com, c@d.com"), QString(),
                                   QStringLiteral("直接写"), QStringLiteral("正文")));
        QVERIFY(!m_app->composeVisible());
        QCOMPARE(m_store->list(QStringLiteral("sent"), false, QString(), 100, 0).size(), sentBefore + 1);

        m_app->openCompose(QStringLiteral("new"));
        QVERIFY(!m_app->sendCompose(QString(), QString(), QStringLiteral("无收件人"),
                                    QStringLiteral("正文")));
        QVERIFY(m_app->composeVisible());
        QVERIFY(m_app->toastVisible());
        QVERIFY(m_app->toastText().contains(QStringLiteral("收件人")));
        m_app->closeCompose();
    }

    void controllerOverlays()
    {
        m_app->selectMail(QStringLiteral("m-1001"));
        m_app->openSource();
        QVERIFY(m_app->sourceVisible());
        QVERIFY(m_app->sourceText().contains(QStringLiteral("Subject:")));
        m_app->closeSource();
        QVERIFY(!m_app->sourceVisible());

        m_app->openLabels();
        QVERIFY(m_app->labelsVisible());
        m_app->closeLabels();
        QVERIFY(!m_app->labelsVisible());

        m_app->openSettings();
        QVERIFY(m_app->settingsVisible());
        m_app->setAgentPanelVisible(true);
        QVERIFY(m_app->agentPanelVisible());
        m_app->setAgentClients(3);
        QCOMPARE(m_app->agentClients(), 3);

        m_app->openCompose(QStringLiteral("new"));
        QVERIFY(m_app->composeVisible());
        m_app->dismissOverlays();
        QVERIFY(!m_app->composeVisible());
        QVERIFY(!m_app->settingsVisible());
        QVERIFY(!m_app->agentPanelVisible());
        QVERIFY(!m_app->labelsVisible());
    }

    void controllerArchiveUndo()
    {
        m_app->selectMail(QStringLiteral("m-1004"));
        m_app->archiveSelected();
        QCOMPARE(m_store->mail(QStringLiteral("m-1004")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("archive"));
        QVERIFY(m_app->selectedId() != QStringLiteral("m-1004"));
        QVERIFY(m_app->toastVisible());
        QVERIFY(m_app->toastUndoable());

        m_app->undo();
        QCOMPARE(m_store->mail(QStringLiteral("m-1004")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("inbox"));
        QVERIFY(!m_app->toastVisible());
    }

    void deleteForeverUndo()
    {
        QVERIFY(m_store->contains(QStringLiteral("m-1012")));
        QVERIFY(m_store->deleteForever({QStringLiteral("m-1012")}));
        QVERIFY(!m_store->contains(QStringLiteral("m-1012")));
        QString error;
        QVERIFY(m_store->undoLast(QStringLiteral("ui"), &error));
        QVERIFY(m_store->contains(QStringLiteral("m-1012")));
        QCOMPARE(m_store->mail(QStringLiteral("m-1012")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("trash"));
    }

    void searchNormalizationAndExclusions()
    {
        const QString labelId = m_store->createLabel(QStringLiteral("客户"));
        QVERIFY(!labelId.isEmpty());
        QVERIFY(m_store->setLabel(QStringLiteral("m-1005"), labelId, true));

        const QVariantList byName = m_store->searchMails(QStringLiteral("label:客户"), 20);
        QVERIFY(idsFrom(byName).contains(QStringLiteral("m-1005")));
        const QVariantList byId = m_store->searchMails(QStringLiteral("label:") + labelId, 20);
        QVERIFY(idsFrom(byId).contains(QStringLiteral("m-1005")));

        const QVariantList sent = m_store->searchMails(QStringLiteral("folder:sent"), 20);
        QVERIFY(!sent.isEmpty());
        for (const QVariant &v : sent)
            QCOMPARE(v.toMap().value(QStringLiteral("folder")).toString(), QStringLiteral("sent"));

        QVERIFY(m_store->searchMails(QStringLiteral("账单"), 20).isEmpty());
        QVERIFY(m_store->source(QStringLiteral("nope")).isEmpty());
        QString error;
        QVERIFY(!m_store->exportEml(QStringLiteral("nope"),
                                    m_dir.path() + QStringLiteral("/missing.eml"), &error));
        QVERIFY(!error.isEmpty());
    }

    void threadedUnreadCount()
    {
        m_store->setFolder(QStringLiteral("all"));
        m_store->setThreaded(true);
        int row = -1;
        for (int i = 0; i < m_store->model()->count(); ++i) {
            if (m_store->model()->at(i).value(QStringLiteral("id")).toString()
                == QStringLiteral("m-1008")) {
                row = i;
                break;
            }
        }
        QVERIFY(row >= 0);
        QCOMPARE(m_store->model()->at(row).value(QStringLiteral("threadCount")).toInt(), 2);
        QCOMPARE(m_store->model()->at(row).value(QStringLiteral("threadUnread")).toInt(), 1);

        QVERIFY(m_store->markRead({QStringLiteral("m-1002")}, true));
        row = -1;
        for (int i = 0; i < m_store->model()->count(); ++i) {
            if (m_store->model()->at(i).value(QStringLiteral("id")).toString()
                == QStringLiteral("m-1008")) {
                row = i;
                break;
            }
        }
        QVERIFY(row >= 0);
        QCOMPARE(m_store->model()->at(row).value(QStringLiteral("threadUnread")).toInt(), 0);
        m_store->setThreaded(false);
    }



    void replyStress()
    {
        QStringList replies;
        for (int i = 0; i < 25; ++i) {
            QString error;
            const QString id = m_store->reply(QStringLiteral("m-1001"),
                                              QStringLiteral("回复 %1").arg(i), false,
                                              QStringLiteral("agent"), &error);
            QVERIFY2(!id.isEmpty(), qPrintable(error));
            QVERIFY(!replies.contains(id));
            replies << id;
        }
        QCOMPARE(replies.size(), 25);
        QVERIFY(!m_store->mail(QStringLiteral("m-1001")).value(QStringLiteral("unread")).toBool());
        QCOMPARE(m_store->threadMails(QStringLiteral("m-1001")).size(), 27);
        QVERIFY(m_store->list(QStringLiteral("sent"), false, QString(), 100, 0).size() >= 25);
    }


    void accountsCrud()
    {
        QCOMPARE(m_store->accountList().size(), 1);
        QCOMPARE(m_store->currentAccountId(), QStringLiteral("team"));
        QVERIFY(m_store->account(QStringLiteral("team")).value(QStringLiteral("current")).toBool());
        QVERIFY(m_store->account(QStringLiteral("nope")).isEmpty());

        QString error;
        const QString work = m_store->createAccount(QStringLiteral("工作室"),
                                                    QStringLiteral("work@studio.design"),
                                                    QStringLiteral("#D92D20"), &error);
        QVERIFY2(!work.isEmpty(), qPrintable(error));
        QCOMPARE(m_store->accountList().size(), 2);
        QCOMPARE(m_store->currentAccountId(), QStringLiteral("team"));

        error.clear();
        QVERIFY(m_store->createAccount(QStringLiteral("重复"),
                                       QStringLiteral("WORK@studio.design"), QString(), &error).isEmpty());
        QVERIFY(error.contains(QStringLiteral("已存在")));
        QVERIFY(m_store->createAccount(QString(), QStringLiteral("x@y.com"), QString(), &error).isEmpty());

        QVERIFY(m_store->setCurrentAccount(work));
        QCOMPARE(m_store->currentAccountId(), work);
        QCOMPARE(m_store->model()->count(), 0);
        QCOMPARE(m_store->inboxUnread(), 0);
        QVERIFY(m_store->account(work).value(QStringLiteral("current")).toBool());

        QVERIFY(!m_store->setCurrentAccount(QStringLiteral("nope")));
        QVERIFY(m_store->updateAccount(work,
                                       QVariantMap{{QStringLiteral("name"), QStringLiteral("设计工作室")},
                                                   {QStringLiteral("color"), QStringLiteral("#0F766E")}}));
        QCOMPARE(m_store->account(work).value(QStringLiteral("name")).toString(),
                 QStringLiteral("设计工作室"));
        QCOMPARE(m_store->account(work).value(QStringLiteral("color")).toString(),
                 QStringLiteral("#0F766E"));
        QVERIFY(m_store->updateAccount(work, QVariantMap{{QStringLiteral("password"), QStringLiteral("secret")},
                                                          {QStringLiteral("syncPassword"), QStringLiteral("caldav-secret")}}));
        QVERIFY(!m_store->account(work).contains(QStringLiteral("password")));
        QVERIFY(!m_store->account(work).contains(QStringLiteral("syncPassword")));
        QCOMPARE(m_store->accountConfig(work).value(QStringLiteral("password")).toString(),
                 QStringLiteral("secret"));
        QCOMPARE(m_store->accountConfig(work).value(QStringLiteral("syncPassword")).toString(),
                 QStringLiteral("caldav-secret"));

        QVERIFY(m_store->setCurrentAccount(QStringLiteral("team")));
        QVERIFY(!m_store->deleteAccount(QStringLiteral("team")));
        QVERIFY(m_store->deleteAccount(work));
        QCOMPARE(m_store->accountList().size(), 1);
        QVERIFY(!m_store->hasLabel(QStringLiteral("nope")));
    }

    void tasksCrud()
    {
        const QDateTime now = QDateTime::currentDateTime();
        QString error;
        const QString id = m_store->createTask(QStringLiteral("写周报"), now.addSecs(3600),
                                               QStringLiteral("总结本周"), QString(), 2,
                                               QString(), QStringLiteral("ui"), &error);
        QVERIFY2(!id.isEmpty(), qPrintable(error));
        QCOMPARE(m_store->taskList().size(), 1);
        QCOMPARE(m_store->openTaskCount(), 1);
        QCOMPARE(m_store->task(id).value(QStringLiteral("title")).toString(), QStringLiteral("写周报"));
        QVERIFY(m_store->task(id).value(QStringLiteral("dueLabel")).toString().size() > 0);
        QCOMPARE(m_store->task(id).value(QStringLiteral("priority")).toInt(), 2);
        QCOMPARE(m_store->task(id).value(QStringLiteral("accountId")).toString(), QStringLiteral("team"));
        QCOMPARE(m_store->task(id).value(QStringLiteral("notes")).toString(), QStringLiteral("总结本周"));

        QVERIFY(m_store->updateTask(id, QVariantMap{{QStringLiteral("title"), QStringLiteral("写月报")},
                                                    {QStringLiteral("priority"), 1},
                                                    {QStringLiteral("due"), now.addDays(1)}},
                                    QStringLiteral("ui"), &error));
        QCOMPARE(m_store->task(id).value(QStringLiteral("title")).toString(), QStringLiteral("写月报"));
        QCOMPARE(m_store->task(id).value(QStringLiteral("priority")).toInt(), 1);

        QVERIFY(m_store->completeTask(id, true));
        QVERIFY(m_store->task(id).value(QStringLiteral("completed")).toBool());
        QCOMPARE(m_store->openTaskCount(), 0);
        QVERIFY(m_store->canUndo());
        QVERIFY(m_store->undoLast(QStringLiteral("ui"), &error));
        QVERIFY(!m_store->task(id).value(QStringLiteral("completed")).toBool());

        QVERIFY(m_store->deleteTask(id));
        QVERIFY(m_store->task(id).isEmpty());
        QVERIFY(m_store->undoLast(QStringLiteral("ui"), &error));
        QVERIFY(!m_store->task(id).isEmpty());

        error.clear();
        QVERIFY(m_store->createTask(QString(), now, QString(), QString(), 1, QString(),
                                    QStringLiteral("ui"), &error).isEmpty());
        QVERIFY(error.contains(QStringLiteral("标题")));
        QVERIFY(m_store->createTask(QStringLiteral("x"), now, QString(), QStringLiteral("nope"),
                                    1, QString(), QStringLiteral("ui"), &error).isEmpty());
        QVERIFY(error.contains(QStringLiteral("邮件")));
        QVERIFY(m_store->createTask(QStringLiteral("x"), now, QString(), QString(),
                                    1, QStringLiteral("nope"), QStringLiteral("ui"), &error).isEmpty());
        QVERIFY(error.contains(QStringLiteral("账户")));
    }

    void taskFromMailAndOrdering()
    {
        const QString fromMail = m_store->createTask(QStringLiteral("评审议题"), QDateTime(),
                                                     QString(), QStringLiteral("m-1001"), 1);
        QVERIFY(!fromMail.isEmpty());
        QCOMPARE(m_store->task(fromMail).value(QStringLiteral("threadId")).toString(),
                 QStringLiteral("t-1001"));
        QCOMPARE(m_store->task(fromMail).value(QStringLiteral("mailSubject")).toString(),
                 QStringLiteral("本周设计评审"));

        const QDateTime now = QDateTime::currentDateTime();
        const QString later = m_store->createTask(QStringLiteral("稍后"), now.addDays(2));
        const QString sooner = m_store->createTask(QStringLiteral("马上"), now.addSecs(60));
        const QString noDue = m_store->createTask(QStringLiteral("无期限"), QDateTime());
        QVERIFY(!later.isEmpty() && !sooner.isEmpty() && !noDue.isEmpty());

        const QVariantList tasks = m_store->taskList();
        QCOMPARE(tasks.first().toMap().value(QStringLiteral("id")).toString(), sooner);
        QCOMPARE(tasks.at(1).toMap().value(QStringLiteral("id")).toString(), later);
        QSet<QString> tail{tasks.at(2).toMap().value(QStringLiteral("id")).toString(),
                           tasks.at(3).toMap().value(QStringLiteral("id")).toString()};
        QVERIFY(tail.contains(fromMail));
        QVERIFY(tail.contains(noDue));

        QVERIFY(m_store->completeTask(sooner, true));
        QCOMPARE(m_store->taskList().last().toMap().value(QStringLiteral("id")).toString(), sooner);
    }

    void taskAccountScope()
    {
        QString error;
        const QString work = m_store->createAccount(QStringLiteral("工作室"),
                                                    QStringLiteral("work@studio.design"), QString(), &error);
        QVERIFY(!work.isEmpty());
        QVERIFY(m_store->setCurrentAccount(work));
        const QString workTask = m_store->createTask(QStringLiteral("工作室任务"), QDateTime());
        QVERIFY(!workTask.isEmpty());
        QCOMPARE(m_store->taskList().size(), 1);
        QCOMPARE(m_store->openTaskCount(), 1);
        QCOMPARE(m_store->account(work).value(QStringLiteral("openTaskCount")).toInt(), 1);
        QCOMPARE(m_store->account(work).value(QStringLiteral("mailCount")).toInt(), 0);
        QVERIFY(!m_store->deleteAccount(work));

        QVERIFY(m_store->setCurrentAccount(QStringLiteral("team")));
        QCOMPARE(m_store->taskList().size(), 0);
        QCOMPARE(m_store->openTaskCount(), 0);
        QCOMPARE(m_store->account(work).value(QStringLiteral("openTaskCount")).toInt(), 1);

        QVERIFY(m_store->deleteTask(workTask));
        QVERIFY(m_store->deleteAccount(work));
    }

    void taskReminders()
    {
        const QDateTime now = QDateTime::currentDateTime();
        const QString id = m_store->createTask(QStringLiteral("到期任务"), now.addSecs(-60));
        QSignalSpy spy(m_store, &MailStore::taskReminder);
        m_store->checkReminders(now);
        QCOMPARE(spy.count(), 1);
        QCOMPARE(spy.first().at(0).toMap().value(QStringLiteral("id")).toString(), id);
        m_store->checkReminders(now);
        QCOMPARE(spy.count(), 1);

        QVERIFY(m_store->updateTask(id, QVariantMap{{QStringLiteral("due"), now.addDays(1)}}));
        m_store->checkReminders(now);
        QCOMPARE(spy.count(), 1);
        m_store->checkReminders(now.addDays(2));
        QCOMPARE(spy.count(), 2);

        QVERIFY(m_store->completeTask(id, true));
        m_store->checkReminders(now.addDays(3));
        QCOMPARE(spy.count(), 2);
    }

    void taskPersistence()
    {
        const QString id = m_store->createTask(QStringLiteral("持久待办"), QDateTime());
        QVERIFY(!id.isEmpty());
        QString error;
        m_store->setDemoSeed(true);
        QVERIFY2(m_store->open(m_dir.path(), &error), qPrintable(error));
        QVERIFY(!m_store->task(id).isEmpty());
        QCOMPARE(m_store->task(id).value(QStringLiteral("title")).toString(), QStringLiteral("持久待办"));
    }

    void mailAccountIsolation()
    {
        QString error;
        const QString work = m_store->createAccount(QStringLiteral("工作邮箱"),
                                                    QStringLiteral("work@example.com"), QString(), &error);
        QVERIFY(!work.isEmpty());
        QVERIFY(m_store->setCurrentAccount(work));
        QCOMPARE(m_store->list(QStringLiteral("inbox"), false, QString(), 100, 0).size(), 0);
        const QString sentId = m_store->send({QStringLiteral("x@example.com")},
                                             QStringLiteral("来自工作账户"), QStringLiteral("正文"));
        QVERIFY(!sentId.isEmpty());
        QCOMPARE(m_store->mail(sentId).value(QStringLiteral("accountId")).toString(), work);
        QCOMPARE(m_store->mail(sentId).value(QStringLiteral("fromEmail")).toString(),
                 QStringLiteral("work@example.com"));
        QCOMPARE(m_store->list(QStringLiteral("sent"), false, QString(), 100, 0).size(), 1);

        QVERIFY(m_store->setCurrentAccount(QStringLiteral("team")));
        QCOMPARE(m_store->list(QStringLiteral("inbox"), false, QString(), 100, 0).size(), 12);
        QVERIFY(m_store->searchMails(QStringLiteral("来自工作账户"), 20).isEmpty());
        QVERIFY(m_store->searchMails(QStringLiteral("来自工作账户"), 20, work).size() == 1);
    }


    void controllerTodoAndAccounts()
    {
        m_app->openTodo();
        QVERIFY(m_app->todoVisible());
        m_app->setFolder(QStringLiteral("inbox"));
        QVERIFY(!m_app->todoVisible());

        m_app->selectMail(QStringLiteral("m-1001"));
        const QString fromMail = m_app->convertSelectedToTask();
        QVERIFY(!fromMail.isEmpty());
        QCOMPARE(m_app->tasks().size(), 1);
        QCOMPARE(m_app->tasks().first().toMap().value(QStringLiteral("title")).toString(),
                 QStringLiteral("本周设计评审"));
        QCOMPARE(m_app->tasks().first().toMap().value(QStringLiteral("mailId")).toString(),
                 QStringLiteral("m-1001"));
        QCOMPARE(m_app->openTaskCount(), 1);

        const QString standalone = m_app->createTask(QStringLiteral("独立待办"),
                                                     QDateTime::currentDateTime().addDays(1));
        QVERIFY(!standalone.isEmpty());
        QCOMPARE(m_app->tasks().size(), 2);
        QVERIFY(m_app->completeTask(standalone, true));
        QCOMPARE(m_app->openTaskCount(), 1);
        QVERIFY(m_app->updateTask(standalone, QVariantMap{{QStringLiteral("title"), QStringLiteral("已完成待办")}}));
        QVERIFY(m_app->deleteTask(standalone));
        QCOMPARE(m_app->tasks().size(), 1);

        const QString work = m_app->createAccount(QStringLiteral("测试账户"),
                                                  QStringLiteral("test@example.com"), QString());
        QVERIFY(!work.isEmpty());
        QCOMPARE(m_app->currentAccountId(), work);
        QCOMPARE(m_app->tasks().size(), 0);
        QVERIFY(m_app->setCurrentAccount(QStringLiteral("team")));
        QCOMPARE(m_app->tasks().size(), 1);
        QVERIFY(m_app->deleteAccount(work));
        QCOMPARE(m_app->accounts().size(), 1);

        const QString dueTask = m_app->createTask(QStringLiteral("到期提醒"),
                                                 QDateTime::currentDateTime().addSecs(-60));
        QVERIFY(!dueTask.isEmpty());
        m_store->checkReminders(QDateTime::currentDateTime().addSecs(1));
        QVERIFY(m_app->toastVisible());
        QVERIFY(m_app->toastText().contains(QStringLiteral("待办到期")));
    }

    void modelRowLookup()
    {
        m_store->setThreaded(true);
        const int row = m_store->model()->indexOf(QStringLiteral("m-1016"));
        QVERIFY(row >= 0);
        QCOMPARE(m_store->model()->idAt(row), QStringLiteral("m-1001"));
        QCOMPARE(m_store->model()->at(row).value(QStringLiteral("threadCount")).toInt(), 2);
        QCOMPARE(m_store->model()->indexOf(QStringLiteral("nope")), -1);
        QVERIFY(m_store->model()->at(-1).isEmpty());
        QVERIFY(m_store->model()->at(9999).isEmpty());
        m_store->setThreaded(false);
    }

    void controllerAttachmentsAndDrafts()
    {
        m_app->openCompose(QStringLiteral("new"));
        m_app->hideToast();
        m_app->addComposeAttachment(m_dir.path() + QStringLiteral("/missing.txt"));
        QCOMPARE(m_app->composeData().value(QStringLiteral("attachments")).toList().size(), 0);
        QVERIFY(m_app->toastVisible());
        QVERIFY(m_app->toastText().contains(QStringLiteral("文件不存在")));

        m_app->hideToast();
        m_app->openAttachment(QStringLiteral("m-1001"), 0);
        QVERIFY(m_app->toastVisible());
        QVERIFY(m_app->toastText().contains(QStringLiteral("附件")));

        m_app->hideToast();
        m_app->openAttachment(QStringLiteral("m-1001"), 99);
        QVERIFY(!m_app->toastVisible());

        m_app->closeCompose();
        m_app->openDraft(QStringLiteral("nope"));
        QVERIFY(!m_app->composeVisible());
    }

    void labelFolderDelete()
    {
        const QString id = m_store->createLabel(QStringLiteral("临时"));
        QVERIFY(!id.isEmpty());
        QVERIFY(m_store->setLabel(QStringLiteral("m-1005"), id, true));
        m_store->setFolder(QStringLiteral("label:") + id);
        QCOMPARE(m_store->model()->count(), 1);
        QCOMPARE(m_store->listTitle(), QStringLiteral("临时"));
        QVERIFY(m_store->model()->at(0).value(QStringLiteral("labelNames")).toList()
                    .contains(QStringLiteral("临时")));

        QVERIFY(m_store->deleteLabel(id));
        QVERIFY(!m_store->hasLabel(id));
        QCOMPARE(m_store->folder(), QStringLiteral("inbox"));
        QCOMPARE(m_store->model()->count(), 12);
        QCOMPARE(m_store->listTitle(), QStringLiteral("收件箱"));
    }


    void agentAccountsAndTodos()
    {
        int code = 0;
        QString message;
        QJsonObject r = m_agent->dispatch(QStringLiteral("account.list"), {}, &code, &message);
        QCOMPARE(code, 0);
        QCOMPARE(r.value(QStringLiteral("accounts")).toArray().size(), 1);
        QCOMPARE(r.value(QStringLiteral("current")).toString(), QStringLiteral("team"));

        r = m_agent->dispatch(QStringLiteral("account.create"),
                              QJsonObject{{QStringLiteral("name"), QStringLiteral("工作邮箱")},
                                          {QStringLiteral("email"), QStringLiteral("work@example.com")}},
                              &code, &message);
        QCOMPARE(code, 0);
        const QString work = r.value(QStringLiteral("id")).toString();
        QVERIFY(!work.isEmpty());

        r = m_agent->dispatch(QStringLiteral("account.switch"),
                              QJsonObject{{QStringLiteral("id"), work}}, &code, &message);
        QCOMPARE(code, 0);
        QCOMPARE(m_store->currentAccountId(), work);

        r = m_agent->dispatch(QStringLiteral("todo.create"),
                              QJsonObject{{QStringLiteral("title"), QStringLiteral("Agent 待办")},
                                          {QStringLiteral("due"), QStringLiteral("2030-01-02T09:00:00+08:00")},
                                          {QStringLiteral("priority"), 2},
                                          {QStringLiteral("notes"), QStringLiteral("来自测试")}},
                              &code, &message);
        QCOMPARE(code, 0);
        const QString taskId = r.value(QStringLiteral("id")).toString();
        QVERIFY(!taskId.isEmpty());
        QCOMPARE(r.value(QStringLiteral("task")).toObject().value(QStringLiteral("accountId")).toString(), work);

        r = m_agent->dispatch(QStringLiteral("todo.list"), {}, &code, &message);
        QCOMPARE(code, 0);
        QCOMPARE(r.value(QStringLiteral("count")).toInt(), 1);

        r = m_agent->dispatch(QStringLiteral("todo.update"),
                              QJsonObject{{QStringLiteral("id"), taskId},
                                          {QStringLiteral("title"), QStringLiteral("Agent 待办已改")},
                                          {QStringLiteral("completed"), true}},
                              &code, &message);
        QCOMPARE(code, 0);
        QVERIFY(r.value(QStringLiteral("task")).toObject().value(QStringLiteral("completed")).toBool());

        r = m_agent->dispatch(QStringLiteral("todo.complete"),
                              QJsonObject{{QStringLiteral("id"), taskId},
                                          {QStringLiteral("completed"), false}},
                              &code, &message);
        QCOMPARE(code, 0);
        QVERIFY(!m_store->task(taskId).value(QStringLiteral("completed")).toBool());

        QCOMPARE(m_agent->dispatch(QStringLiteral("account.delete"),
                                   QJsonObject{{QStringLiteral("id"), work}}, &code, &message).isEmpty(), true);
        QCOMPARE(code, 409);

        QCOMPARE(m_agent->dispatch(QStringLiteral("todo.delete"),
                                   QJsonObject{{QStringLiteral("id"), taskId}}, &code, &message).isEmpty(), false);
        QCOMPARE(code, 0);
        QCOMPARE(m_agent->dispatch(QStringLiteral("account.delete"),
                                   QJsonObject{{QStringLiteral("id"), work}}, &code, &message).isEmpty(), false);
        QCOMPARE(code, 0);

        m_agent->dispatch(QStringLiteral("todo.create"),
                          QJsonObject{{QStringLiteral("title"), QStringLiteral("x")},
                                      {QStringLiteral("due"), QStringLiteral("bad")}},
                          &code, &message);
        QCOMPARE(code, -32602);
        m_agent->dispatch(QStringLiteral("todo.get"),
                          QJsonObject{{QStringLiteral("id"), QStringLiteral("nope")}}, &code, &message);
        QCOMPARE(code, 404);
    }

    void agentConvertSelectedMail()
    {
        int code = 0;
        QString message;
        m_agent->dispatch(QStringLiteral("ui.select"),
                          QJsonObject{{QStringLiteral("id"), QStringLiteral("m-1001")}},
                          &code, &message);
        QCOMPARE(code, 0);
        const QJsonObject converted = m_agent->dispatch(QStringLiteral("ui.convertToTodo"), {}, &code, &message);
        QCOMPARE(code, 0);
        QVERIFY(!converted.value(QStringLiteral("id")).toString().isEmpty());
        QCOMPARE(converted.value(QStringLiteral("task")).toObject()
                     .value(QStringLiteral("mailId")).toString(), QStringLiteral("m-1001"));
        QCOMPARE(converted.value(QStringLiteral("task")).toObject()
                     .value(QStringLiteral("title")).toString(), QStringLiteral("本周设计评审"));
    }

    void agentValidationErrors()
    {
        int code = 0;
        QString message;
        m_agent->dispatch(QStringLiteral("mail.label"),
                          QJsonObject{{QStringLiteral("id"), QStringLiteral("m-1001")},
                                      {QStringLiteral("label"), QStringLiteral("missing")}},
                          &code, &message);
        QCOMPARE(code, 404);

        m_agent->dispatch(QStringLiteral("mail.label"),
                          QJsonObject{{QStringLiteral("id"), QStringLiteral("nope")},
                                      {QStringLiteral("label"), QStringLiteral("project")}},
                          &code, &message);
        QCOMPARE(code, 404);

        const QJsonObject duplicate = m_agent->dispatch(
            QStringLiteral("label.create"),
            QJsonObject{{QStringLiteral("name"), QStringLiteral("项目")}}, &code, &message);
        QCOMPARE(code, 0);
        QCOMPARE(duplicate.value(QStringLiteral("id")).toString(), QStringLiteral("project"));

        m_agent->dispatch(QStringLiteral("label.delete"),
                          QJsonObject{{QStringLiteral("id"), QStringLiteral("missing")}}, &code, &message);
        QCOMPARE(code, 404);

        m_agent->dispatch(QStringLiteral("ui.select"),
                          QJsonObject{{QStringLiteral("id"), QStringLiteral("nope")}}, &code, &message);
        QCOMPARE(code, 404);

        m_agent->dispatch(QStringLiteral("mail.send"),
                          QJsonObject{{QStringLiteral("to"), QJsonArray()}}, &code, &message);
        QCOMPARE(code, -32602);

        m_agent->dispatch(QStringLiteral("mail.export"),
                          QJsonObject{{QStringLiteral("id"), QStringLiteral("m-1001")}},
                          &code, &message);
        QCOMPARE(code, -32602);
    }

    void agentDraftGuardAndSaveFailure()
    {
        int code = 0;
        QString message;
        m_agent->dispatch(QStringLiteral("ui.openDraft"),
                          QJsonObject{{QStringLiteral("id"), QStringLiteral("m-1001")}},
                          &code, &message);
        QVERIFY(code != 0);
        m_agent->dispatch(QStringLiteral("ui.sendCompose"), {}, &code, &message);
        QCOMPARE(code, 409);

        // 数据库不可写时 draft.save 必须返回错误，而不是成功 + 空 id。
        m_store->close();
        m_agent->dispatch(QStringLiteral("draft.save"),
                          QJsonObject{{QStringLiteral("to"), QJsonArray{QStringLiteral("a@example.com")}},
                                      {QStringLiteral("subject"), QStringLiteral("失败草稿")},
                                      {QStringLiteral("body"), QStringLiteral("body")}},
                          &code, &message);
        QCOMPARE(code, -32602);
        QVERIFY(message.contains(QStringLiteral("保存草稿失败")));
    }

    void agentUndoAndAttachmentMetadata()
    {
        int code = 0;
        QString message;
        const QString agentAttachmentPath = m_dir.path() + QStringLiteral("/a.txt");
        {
            QFile file(agentAttachmentPath);
            QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
            file.write("agent");
        }
        const QJsonObject sent = m_agent->dispatch(
            QStringLiteral("mail.send"),
            QJsonObject{{QStringLiteral("to"), QJsonArray{QStringLiteral("x@example.com")}},
                        {QStringLiteral("subject"), QStringLiteral("Agent 附件")},
                        {QStringLiteral("body"), QStringLiteral("见附件")},
                        {QStringLiteral("attachments"),
                         QJsonArray{agentAttachmentPath}}},
            &code, &message);
        QCOMPARE(code, 0);
        const QString sentId = sent.value(QStringLiteral("id")).toString();
        QVERIFY(!sentId.isEmpty());
        QCOMPARE(m_store->mail(sentId).value(QStringLiteral("attachments")).toList().size(), 1);

        m_agent->dispatch(QStringLiteral("mail.archive"),
                          QJsonObject{{QStringLiteral("ids"), QJsonArray{QStringLiteral("m-1003")}}},
                          &code, &message);
        QCOMPARE(code, 0);
        QCOMPARE(m_store->mail(QStringLiteral("m-1003")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("archive"));
        m_agent->dispatch(QStringLiteral("undo"), {}, &code, &message);
        QCOMPARE(code, 0);
        QCOMPARE(m_store->mail(QStringLiteral("m-1003")).value(QStringLiteral("folder")).toString(),
                 QStringLiteral("inbox"));
    }

    void folderAndLabelCounts()
    {
        const QVariantList folders = m_store->folderList();
        QCOMPARE(folders.size(), 9);
        bool sawInbox = false;
        for (const QVariant &v : folders) {
            const QVariantMap f = v.toMap();
            if (f.value(QStringLiteral("id")).toString() == QStringLiteral("inbox")) {
                sawInbox = true;
                QCOMPARE(f.value(QStringLiteral("count")).toInt(), 12);
                QCOMPARE(f.value(QStringLiteral("badge")).toInt(), 3);
            }
        }
        QVERIFY(sawInbox);

        bool sawProject = false;
        for (const QVariant &v : m_store->labels()) {
            const QVariantMap l = v.toMap();
            if (l.value(QStringLiteral("id")).toString() == QStringLiteral("project")) {
                sawProject = true;
                QCOMPARE(l.value(QStringLiteral("count")).toInt(), 3);
            }
        }
        QVERIFY(sawProject);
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
