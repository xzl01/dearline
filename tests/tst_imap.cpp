#include "core/AppLog.h"
#include "core/ImapClient.h"
#include "core/MailStore.h"
#include "core/MailSyncService.h"

#include <QHostAddress>
#include <QSet>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

using namespace Dearline;

// 极简 IMAP 服务，用来验证客户端命令序列与解析逻辑。
class MockImapThread : public QThread
{
    Q_OBJECT
public:
    quint16 port = 0;
    bool rejectLogin = false;
    bool rejectPlainAuth = false;
    bool withAttachment = false;
    bool preauth = false;
    QStringList appends;
    int hugeLiteralSize = 0;
    QStringList seenStoreCommands;
    bool sawPlainAuth = false;
    QSet<QByteArray> failingUids;

signals:
    void ready();

protected:
    void run() override
    {
        QTcpServer server;
        if (!server.listen(QHostAddress::LocalHost, 0))
            return;
        port = server.serverPort();
        emit ready();
        connect(&server, &QTcpServer::newConnection, &server, [&server, this]() {
            while (QTcpSocket *socket = server.nextPendingConnection()) {
                socket->write(preauth ? "* PREAUTH mock IMAP\r\n" : "* OK mock IMAP\r\n");
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket, this]() {
                    QByteArray buffer = socket->property("buf").toByteArray();
                    buffer += socket->readAll();
                    int nl = buffer.indexOf('\n');
                    while (nl >= 0) {
                        QByteArray line = buffer.left(nl).trimmed();
                        buffer.remove(0, nl + 1);
                        nl = buffer.indexOf('\n');
                        if (line.isEmpty())
                            continue;
                        const int sp = line.indexOf(' ');
                        const QByteArray tag = line.left(sp);
                        const QByteArray cmd = line.mid(sp + 1);
                        if (cmd.startsWith("LOGIN")) {
                            if (preauth)
                                socket->write(tag + " NO already authenticated\r\n");
                            else if (rejectLogin)
                                socket->write(tag + " NO [PRIVACYREQUIRED] LOGIN disabled\r\n");
                            else
                                socket->write(tag + " OK LOGIN completed\r\n");
                        } else if (cmd.startsWith("AUTHENTICATE PLAIN")) {
                            sawPlainAuth = true;
                            if (rejectPlainAuth)
                                socket->write(tag + " NO invalid credentials\r\n");
                            else
                                socket->write(tag + " OK AUTHENTICATE completed\r\n");
                        } else if (cmd.startsWith("SELECT")) {
                            socket->write("* 2 EXISTS\r\n" + tag + " OK [READ-WRITE] SELECT completed\r\n");
                        } else if (cmd.startsWith("UID STORE")) {
                            seenStoreCommands << QString::fromUtf8(cmd);
                            socket->write(tag + " OK STORE completed\r\n");
                        } else if (cmd.startsWith("LIST")) {
                            socket->write("* LIST (\\HasNoChildren \\Sent) \"/\" \"Sent\"\r\n"
                                          + tag + " OK LIST completed\r\n");
                        } else if (cmd.startsWith("APPEND")) {
                            appends << QString::fromUtf8(cmd);
                            socket->write(tag + " OK APPEND completed\r\n");
                        } else if (cmd.startsWith("UID SEARCH")) {
                            socket->write("* SEARCH 10 11\r\n" + tag + " OK SEARCH completed\r\n");
                        } else if (cmd.startsWith("UID FETCH")) {
                            if (hugeLiteralSize > 0) {
                                // 只声明一个超大 literal，不发送正文：客户端应在读取前就拒绝。
                                socket->write("* 1 FETCH (UID 10 BODY[] {"
                                              + QByteArray::number(hugeLiteralSize) + "}\r\n");
                                continue;
                            }
                            const QByteArray spec = cmd.split(' ').value(2);
                            const QList<QByteArray> parts = spec.split(',');
                            auto writeFetch = [socket, this](const QByteArray &uid) {
                                QByteArray raw =
                                    "From: Alice <alice@example.com>\r\n"
                                    "To: me@example.com\r\n"
                                    "Subject: " + (uid == "10" ? QByteArray("Hello 10") : QByteArray("Hello 11")) + "\r\n"
                                    "Date: Wed, 19 Nov 2026 10:00:00 +0800\r\n"
                                    "Message-ID: <u" + uid + "@example.com>\r\n"
                                    "Content-Type: text/plain; charset=UTF-8\r\n"
                                    "Content-Transfer-Encoding: 8bit\r\n\r\n"
                                    "Body " + uid + "\r\n";
                                if (withAttachment) {
                                    raw = "From: Alice <alice@example.com>\r\n"
                                        "Subject: attach\r\n"
                                        "MIME-Version: 1.0\r\n"
                                        "Content-Type: multipart/mixed; boundary=\"B1\"\r\n\r\n"
                                        "--B1\r\n"
                                        "Content-Type: text/plain; charset=UTF-8\r\n\r\n"
                                        "see attachment\r\n"
                                        "--B1\r\n"
                                        "Content-Type: text/plain; name=\"note.txt\"\r\n"
                                        "Content-Disposition: attachment; filename=\"note.txt\"\r\n"
                                        "Content-Transfer-Encoding: base64\r\n\r\n"
                                        "aGVsbG8gYXR0YWNobWVudA==\r\n"
                                        "--B1--\r\n";
                                }
                                const QByteArray flags = uid == "11" ? "\\Seen \\Flagged" : "";
                                socket->write("* 1 FETCH (UID " + uid + " FLAGS (" + flags
                                              + ") INTERNALDATE \"19-Nov-2026 10:00:00 +0800\" BODY[] {"
                                              + QByteArray::number(raw.size()) + "}\r\n");
                                socket->write(raw);
                                socket->write(")\r\n");
                            };
                            if (parts.size() > 1) {
                                // 批量 FETCH：服务器静默跳过坏邮件，客户端要能补齐。
                                for (const QByteArray &part : parts) {
                                    if (!failingUids.contains(part))
                                        writeFetch(part);
                                }
                                socket->write(tag + " OK FETCH completed\r\n");
                            } else if (failingUids.contains(spec)) {
                                socket->write(tag + " NO [SERVERBUG] fetch failed\r\n");
                            } else {
                                writeFetch(spec);
                                socket->write(tag + " OK FETCH completed\r\n");
                            }
                        } else if (cmd.startsWith("LOGOUT")) {
                            socket->write("* BYE\r\n" + tag + " OK LOGOUT completed\r\n");
                            socket->disconnectFromHost();
                        } else {
                            socket->write(tag + " OK\r\n");
                        }
                    }
                    socket->setProperty("buf", buffer);
                });
            }
        });
        exec();
    }
};

class ImapTest : public QObject
{
    Q_OBJECT

private slots:
    void fetchInbox()
    {
        MockImapThread server;
        QSignalSpy ready(&server, &MockImapThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.id = QStringLiteral("net");
        account.imapHost = QStringLiteral("127.0.0.1");
        account.imapPort = server.port;
        account.imapSecurity = QStringLiteral("none");
        account.imapFolder = QStringLiteral("INBOX");
        account.username = QStringLiteral("user");
        account.password = QStringLiteral("pass");

        ImapClient client;
        QString error;
        QList<Mail> mails;
        QVERIFY2(client.fetchInbox(account, &mails, &error), qPrintable(error));
        QCOMPARE(mails.size(), 2);
        const Mail first = mails.at(0);
        const Mail second = mails.at(1);
        QCOMPARE(first.remoteUid, QStringLiteral("10"));
        QCOMPARE(first.remoteFolder, QStringLiteral("INBOX"));
        QVERIFY(first.unread);
        QVERIFY(!first.starred);
        QCOMPARE(first.subject, QStringLiteral("Hello 10"));
        QCOMPARE(first.body, QStringLiteral("Body 10"));
        QCOMPARE(first.messageId, QStringLiteral("u10@example.com"));
        QCOMPARE(first.threadId, QStringLiteral("u10@example.com"));
        QVERIFY(!second.unread);
        QVERIFY(second.starred);
        QCOMPARE(second.subject, QStringLiteral("Hello 11"));

        server.quit();
        QVERIFY(server.wait(3000));
    }

    void skipsKnownUids()
    {
        MockImapThread server;
        QSignalSpy ready(&server, &MockImapThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.id = QStringLiteral("net");
        account.imapHost = QStringLiteral("127.0.0.1");
        account.imapPort = server.port;
        account.imapSecurity = QStringLiteral("none");
        account.imapFolder = QStringLiteral("INBOX");
        account.username = QStringLiteral("user");
        account.password = QStringLiteral("pass");

        ImapClient client;
        QString error;
        QList<Mail> mails;
        QVERIFY2(client.fetchInbox(account, &mails, &error, 30, {QStringLiteral("10")}),
                 qPrintable(error));
        QCOMPARE(mails.size(), 1);
        QCOMPARE(mails.first().remoteUid, QStringLiteral("11"));

        server.quit();
        QVERIFY(server.wait(3000));
    }

    void plainAuthFallback()
    {
        MockImapThread server;
        server.rejectLogin = true;
        QSignalSpy ready(&server, &MockImapThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.id = QStringLiteral("net");
        account.imapHost = QStringLiteral("127.0.0.1");
        account.imapPort = server.port;
        account.imapSecurity = QStringLiteral("none");
        account.username = QStringLiteral("user");
        account.password = QStringLiteral("pass");

        ImapClient client;
        QString error;
        QVERIFY2(client.testConnection(account, &error), qPrintable(error));
        QVERIFY(server.sawPlainAuth);

        server.quit();
        QVERIFY(server.wait(3000));
    }

    void badMessageDoesNotAbortSync()
    {
        MockImapThread server;
        server.failingUids = {QByteArray("10")};
        QSignalSpy ready(&server, &MockImapThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.id = QStringLiteral("net");
        account.imapHost = QStringLiteral("127.0.0.1");
        account.imapPort = server.port;
        account.imapSecurity = QStringLiteral("none");
        account.username = QStringLiteral("user");
        account.password = QStringLiteral("pass");

        ImapClient client;
        QString error;
        QList<Mail> mails;
        QVERIFY2(client.fetchInbox(account, &mails, &error), qPrintable(error));
        QCOMPARE(mails.size(), 1);
        QCOMPARE(mails.first().remoteUid, QStringLiteral("11"));
        QVERIFY(error.contains(QStringLiteral("1 封")));

        server.quit();
        QVERIFY(server.wait(3000));
    }

    void logMasksCredentials()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString logPath = dir.path() + QStringLiteral("/dearline.log");
        AppLog::init(logPath);
        QVERIFY(AppLog::enabled());

        MockImapThread server;
        QSignalSpy ready(&server, &MockImapThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.id = QStringLiteral("net");
        account.imapHost = QStringLiteral("127.0.0.1");
        account.imapPort = server.port;
        account.imapSecurity = QStringLiteral("none");
        account.username = QStringLiteral("me@example.com");
        account.password = QStringLiteral("s3cret-pass");

        ImapClient client;
        QString error;
        QVERIFY2(client.testConnection(account, &error), qPrintable(error));

        AppLog::shutdown();

        QFile file(logPath);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QString content = QString::fromUtf8(file.readAll());
        QVERIFY(content.contains(QStringLiteral("[imap]")));
        QVERIFY(content.contains(QStringLiteral("LOGIN ***")));
        QVERIFY2(!content.contains(QStringLiteral("s3cret-pass")), "日志里不能出现密码");

        server.quit();
        QVERIFY(server.wait(3000));
    }

    void appendToSentUsesSentFolder()
    {
        MockImapThread server;
        QSignalSpy ready(&server, &MockImapThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.id = QStringLiteral("net");
        account.imapHost = QStringLiteral("127.0.0.1");
        account.imapPort = server.port;
        account.imapSecurity = QStringLiteral("none");
        account.username = QStringLiteral("user");
        account.password = QStringLiteral("pass");

        ImapClient client;
        QString error;
        const QByteArray raw = "Subject: sent copy\r\n\r\nbody\r\n";
        QVERIFY2(client.appendToSent(account, raw, &error), qPrintable(error));
        QVERIFY(!server.appends.isEmpty());
        QVERIFY(server.appends.first().contains(QStringLiteral("APPEND")));
        QVERIFY(server.appends.first().contains(QStringLiteral("Sent")));
        QVERIFY(server.appends.first().contains(QString::number(raw.size())));

        server.quit();
        QVERIFY(server.wait(3000));
    }

    void markSeenPushesFlags()
    {
        MockImapThread server;
        server.seenStoreCommands.clear();
        QSignalSpy ready(&server, &MockImapThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.id = QStringLiteral("net");
        account.imapHost = QStringLiteral("127.0.0.1");
        account.imapPort = server.port;
        account.imapSecurity = QStringLiteral("none");
        account.username = QStringLiteral("user");
        account.password = QStringLiteral("pass");

        ImapClient client;
        QString error;
        QVERIFY2(client.markSeen(account, 10, true, &error), qPrintable(error));
        QVERIFY2(client.markSeen(account, 10, false, &error), qPrintable(error));
        QCOMPARE(server.seenStoreCommands.size(), 2);
        QVERIFY(server.seenStoreCommands.first().contains("+FLAGS"));
        QVERIFY(server.seenStoreCommands.first().contains("Seen"));
        QVERIFY(server.seenStoreCommands.last().contains("-FLAGS"));

        server.quit();
        QVERIFY(server.wait(3000));
    }

    void starFlagPushesFlagged()
    {
        MockImapThread server;
        server.seenStoreCommands.clear();
        QSignalSpy ready(&server, &MockImapThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.id = QStringLiteral("net");
        account.imapHost = QStringLiteral("127.0.0.1");
        account.imapPort = server.port;
        account.imapSecurity = QStringLiteral("none");
        account.username = QStringLiteral("user");
        account.password = QStringLiteral("pass");

        ImapClient client;
        QString error;
        QVERIFY2(client.setFlag(account, 10, QStringLiteral("\\Flagged"), true, &error),
                 qPrintable(error));
        QVERIFY2(client.setFlag(account, 10, QStringLiteral("\\Flagged"), false, &error),
                 qPrintable(error));
        QCOMPARE(server.seenStoreCommands.size(), 2);
        QVERIFY(server.seenStoreCommands.first().contains(QStringLiteral("+FLAGS (\\Flagged)")));
        QVERIFY(server.seenStoreCommands.last().contains(QStringLiteral("-FLAGS (\\Flagged)")));

        server.quit();
        QVERIFY(server.wait(3000));
    }

    void preauthSkipsLogin()
    {
        MockImapThread server;
        server.preauth = true;
        QSignalSpy ready(&server, &MockImapThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.id = QStringLiteral("net");
        account.imapHost = QStringLiteral("127.0.0.1");
        account.imapPort = server.port;
        account.imapSecurity = QStringLiteral("none");
        account.username = QStringLiteral("user");
        account.password = QStringLiteral("pass");

        ImapClient client;
        QList<Mail> mails;
        QString error;
        QVERIFY2(client.fetchInbox(account, &mails, &error), qPrintable(error));
        QVERIFY(!mails.isEmpty());

        server.quit();
        QVERIFY(server.wait(3000));
    }

    void hugeLiteralIsRejected()
    {
        MockImapThread server;
        server.hugeLiteralSize = 60 * 1024 * 1024;
        QSignalSpy ready(&server, &MockImapThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.id = QStringLiteral("net");
        account.imapHost = QStringLiteral("127.0.0.1");
        account.imapPort = server.port;
        account.imapSecurity = QStringLiteral("none");
        account.username = QStringLiteral("user");
        account.password = QStringLiteral("pass");

        ImapClient client;
        QList<Mail> mails;
        QString error;
        QVERIFY(!client.fetchInbox(account, &mails, &error));
        QVERIFY2(error.contains(QStringLiteral("邮件过大")), qPrintable(error));

        server.quit();
        QVERIFY(server.wait(3000));
    }

    void fetchAttachmentContent()
    {
        MockImapThread server;
        server.withAttachment = true;
        QSignalSpy ready(&server, &MockImapThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.id = QStringLiteral("net");
        account.imapHost = QStringLiteral("127.0.0.1");
        account.imapPort = server.port;
        account.imapSecurity = QStringLiteral("none");
        account.username = QStringLiteral("user");
        account.password = QStringLiteral("pass");

        ImapClient client;
        QByteArray data;
        QString error;
        QVERIFY2(client.fetchAttachment(account, 10, QStringLiteral("note.txt"), &data, &error),
                 qPrintable(error));
        QCOMPARE(data, QByteArray("hello attachment"));

        QByteArray missing;
        QVERIFY(!client.fetchAttachment(account, 10, QStringLiteral("nope.txt"), &missing, &error));

        server.quit();
        QVERIFY(server.wait(3000));
    }

    void syncFailureRecordsError()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        MailStore store;
        QString error;
        QVERIFY2(store.open(dir.path(), &error), qPrintable(error));
        const QString id = store.createAccount(QStringLiteral("坏账户"),
                                              QStringLiteral("bad@example.com"), QString());
        QVERIFY(store.updateAccount(id,
                                    QVariantMap{{QStringLiteral("imapHost"), QStringLiteral("127.0.0.1")},
                                                {QStringLiteral("imapPort"), 9},
                                                {QStringLiteral("imapSecurity"), QStringLiteral("none")},
                                                {QStringLiteral("username"), QStringLiteral("u")},
                                                {QStringLiteral("password"), QStringLiteral("p")},
                                                {QStringLiteral("mailSyncEnabled"), true}}));
        MailSyncService sync(&store);
        QSignalSpy finished(&sync, &MailSyncService::finished);
        sync.syncAccount(id);
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 15000);
        QVERIFY(!finished.first().at(1).toBool());

        const QVariantMap account = store.account(id);
        QVERIFY2(!account.value(QStringLiteral("lastMailError")).toString().isEmpty(),
                 "失败原因要留在账户上，设置页才能显示");
        QVERIFY(!account.value(QStringLiteral("lastMailSyncLabel")).toString().isEmpty());
    }

    void authFailureMessageIsFriendly()
    {
        // 服务器拒绝 LOGIN 且不支持 AUTHENTICATE PLAIN 时，给出可操作的中文提示。
        MockImapThread server;
        server.rejectLogin = true;
        server.rejectPlainAuth = true;
        QSignalSpy ready(&server, &MockImapThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.id = QStringLiteral("net");
        account.imapHost = QStringLiteral("127.0.0.1");
        account.imapPort = server.port;
        account.imapSecurity = QStringLiteral("none");
        account.username = QStringLiteral("user");
        account.password = QStringLiteral("wrong");

        ImapClient client;
        QString error;
        QVERIFY(!client.testConnection(account, &error));
        QVERIFY2(error.contains(QStringLiteral("认证失败")), qPrintable(error));
        QVERIFY2(error.contains(QStringLiteral("应用专用密码")), qPrintable(error));

        server.quit();
        QVERIFY(server.wait(3000));
    }

    void syncIntoStore()
    {
        MockImapThread server;
        QSignalSpy ready(&server, &MockImapThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        MailStore store;
        QString error;
        QVERIFY2(store.open(dir.path(), &error), qPrintable(error));
        const QString accountId = store.createAccount(QStringLiteral("网络邮箱"),
                                                      QStringLiteral("net@example.com"), QString());
        QVERIFY(!accountId.isEmpty());
        QVERIFY(store.updateAccount(accountId,
                                    QVariantMap{{QStringLiteral("imapHost"), QStringLiteral("127.0.0.1")},
                                                {QStringLiteral("imapPort"), int(server.port)},
                                                {QStringLiteral("imapSecurity"), QStringLiteral("none")},
                                                {QStringLiteral("username"), QStringLiteral("user")},
                                                {QStringLiteral("password"), QStringLiteral("pass")},
                                                {QStringLiteral("mailSyncEnabled"), true}}));
        QVERIFY(store.setCurrentAccount(accountId));

        MailSyncService sync(&store);
        QSignalSpy finished(&sync, &MailSyncService::finished);
        sync.syncAccount(accountId);
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 5000);
        QVERIFY(finished.first().at(1).toBool());
        QCOMPARE(finished.first().at(3).toInt(), 2);
        QCOMPARE(store.model()->count(), 2);
        QCOMPARE(store.inboxUnread(), 1);
        QVERIFY(store.account(accountId).value(QStringLiteral("lastMailSync")).toString().size() > 0);
        QCOMPARE(store.knownRemoteUids(accountId, QStringLiteral("INBOX")).size(), 2);

        // 第二次同步：UID 已存在，客户端不会再抓正文，也不会重复入库。
        QSignalSpy again(&sync, &MailSyncService::finished);
        sync.syncAccount(accountId);
        QTRY_VERIFY_WITH_TIMEOUT(again.count() > 0, 5000);
        QVERIFY(again.first().at(1).toBool());
        QCOMPARE(again.first().at(3).toInt(), 0);
        QCOMPARE(store.model()->count(), 2);

        server.quit();
        QVERIFY(server.wait(3000));
    }
};

QTEST_GUILESS_MAIN(ImapTest)
#include "tst_imap.moc"
