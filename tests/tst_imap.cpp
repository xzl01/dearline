#include "core/ImapClient.h"
#include "core/MailStore.h"
#include "core/MailSyncService.h"

#include <QHostAddress>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

using namespace Dearline;

class MockImapThread : public QThread
{
    Q_OBJECT
public:
    quint16 port = 0;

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
        connect(&server, &QTcpServer::newConnection, &server, [&server]() {
            while (QTcpSocket *socket = server.nextPendingConnection()) {
                socket->write("* OK mock IMAP\r\n");
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket]() {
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
                            socket->write(tag + " OK LOGIN completed\r\n");
                        } else if (cmd.startsWith("SELECT")) {
                            socket->write("* 2 EXISTS\r\n" + tag + " OK [READ-WRITE] SELECT completed\r\n");
                        } else if (cmd.startsWith("UID SEARCH")) {
                            socket->write("* SEARCH 10 11\r\n" + tag + " OK SEARCH completed\r\n");
                        } else if (cmd.startsWith("UID FETCH")) {
                            const QByteArray uid = cmd.split(' ').value(2);
                            const QByteArray raw =
                                "From: Alice <alice@example.com>\r\n"
                                "To: me@example.com\r\n"
                                "Subject: " + (uid == "10" ? QByteArray("Hello 10") : QByteArray("Hello 11")) + "\r\n"
                                "Date: Wed, 19 Nov 2026 10:00:00 +0800\r\n"
                                "Message-ID: <u" + uid + "@example.com>\r\n"
                                "Content-Type: text/plain; charset=UTF-8\r\n"
                                "Content-Transfer-Encoding: 8bit\r\n\r\n"
                                "Body " + uid + "\r\n";
                            const QByteArray flags = uid == "11" ? "\\Seen \\Flagged" : "";
                            socket->write("* 1 FETCH (UID " + uid + " FLAGS (" + flags
                                          + ") INTERNALDATE \"19-Nov-2026 10:00:00 +0800\" BODY[] {"
                                          + QByteArray::number(raw.size()) + "}\r\n");
                            socket->write(raw);
                            socket->write(")\r\n" + tag + " OK FETCH completed\r\n");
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
        QCOMPARE(first.messageId, QStringLiteral("<u10@example.com>"));
        QVERIFY(!second.unread);
        QVERIFY(second.starred);
        QCOMPARE(second.subject, QStringLiteral("Hello 11"));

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

        server.quit();
        QVERIFY(server.wait(3000));
    }
};

QTEST_GUILESS_MAIN(ImapTest)
#include "tst_imap.moc"
