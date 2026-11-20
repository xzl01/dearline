#include "core/AppLog.h"
#include "core/MailStore.h"
#include "core/MimeParser.h"
#include "core/OutboxService.h"
#include "core/SmtpClient.h"

#include <QHostAddress>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QThread>
#include <QtTest>

using namespace Dearline;

class MockSmtpThread : public QThread
{
    Q_OBJECT
public:
    quint16 port = 0;
    bool rejectAuth = false;
    bool onlyPlainAuth = false;
    bool delayQuit = false;
    QByteArray data;
    QStringList commands;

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
                socket->write("220 mock SMTP\r\n");
                QObject::connect(socket, &QTcpSocket::readyRead, socket, [socket, this]() {
                    QByteArray buffer = socket->property("buf").toByteArray();
                    buffer += socket->readAll();
                    int nl = buffer.indexOf('\n');
                    bool inData = socket->property("data").toBool();
                    while (nl >= 0) {
                        QByteArray line = buffer.left(nl);
                        buffer.remove(0, nl + 1);
                        nl = buffer.indexOf('\n');
                        if (line.endsWith('\r'))
                            line.chop(1);
                        if (inData) {
                            if (line == ".") {
                                inData = false;
                                socket->setProperty("data", false);
                                socket->write("250 queued\r\n");
                            } else {
                                data += line + "\n";
                            }
                            continue;
                        }
                        commands << QString::fromUtf8(line.left(80));
                        if (line.startsWith("EHLO")) {
                            if (onlyPlainAuth)
                                socket->write("250-mock\r\n250 AUTH PLAIN\r\n");
                            else
                                socket->write("250-mock\r\n250 AUTH LOGIN PLAIN\r\n");
                        } else if (line.startsWith("AUTH PLAIN")) {
                            if (rejectAuth)
                                socket->write("535 5.7.8 Username and Password not accepted\r\n");
                            else
                                socket->write("235 authenticated\r\n");
                        } else if (line == "AUTH LOGIN") {
                            if (onlyPlainAuth) {
                                socket->write("504 5.5.4 Unrecognized authentication type\r\n");
                            } else if (rejectAuth) {
                                socket->write("535 5.7.8 Username and Password not accepted\r\n");
                            } else {
                                socket->setProperty("auth", 1);
                                socket->write("334 VXNlcm5hbWU6\r\n");
                            }
                        } else if (socket->property("auth").toInt() == 1) {
                            socket->setProperty("auth", 2);
                            socket->write("334 UGFzc3dvcmQ6\r\n");
                        } else if (socket->property("auth").toInt() == 2) {
                            socket->setProperty("auth", 0);
                            socket->write("235 authenticated\r\n");
                        } else if (line == "MAIL FROM" || line.startsWith("MAIL FROM:")) {
                            socket->write("250 ok\r\n");
                        } else if (line.startsWith("RCPT TO:")) {
                            socket->write("250 ok\r\n");
                        } else if (line == "DATA") {
                            inData = true;
                            socket->setProperty("data", true);
                            socket->write("354 go ahead\r\n");
                        } else if (line == "QUIT") {
                            if (!delayQuit) {
                                socket->write("221 bye\r\n");
                                socket->disconnectFromHost();
                            }
                        } else {
                            socket->write("250 ok\r\n");
                        }
                    }
                    socket->setProperty("buf", buffer);
                });
            }
        });
        exec();
    }
};

class SmtpTest : public QObject
{
    Q_OBJECT

private slots:
void plainAuthFallback()
    {
        // 有的服务器只提供 AUTH PLAIN（不认 LOGIN），要能自动换过去。
        MockSmtpThread server;
        server.onlyPlainAuth = true;
        QSignalSpy ready(&server, &MockSmtpThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.email = QStringLiteral("me@example.com");
        account.smtpHost = QStringLiteral("127.0.0.1");
        account.smtpPort = server.port;
        account.smtpSecurity = QStringLiteral("none");
        account.username = QStringLiteral("user");
        account.password = QStringLiteral("pass");

        SmtpClient client;
        QString error;
        QVERIFY2(client.testConnection(account, &error), qPrintable(error));
        bool usedPlain = false;
        for (const QString &command : server.commands) {
            if (command.startsWith(QStringLiteral("AUTH PLAIN")))
                usedPlain = true;
        }
        QVERIFY2(usedPlain, "只有 PLAIN 的服务器应该走 AUTH PLAIN");

        server.quit();
        QVERIFY(server.wait(3000));
    }

void authFailureMessageIsFriendly()
    {
        // 服务器以 535 拒绝认证时，提示里要说明可能是应用专用密码问题。
        MockSmtpThread server;
        server.rejectAuth = true;
        QSignalSpy ready(&server, &MockSmtpThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.email = QStringLiteral("me@example.com");
        account.smtpHost = QStringLiteral("127.0.0.1");
        account.smtpPort = server.port;
        account.smtpSecurity = QStringLiteral("none");
        account.username = QStringLiteral("user");
        account.password = QStringLiteral("wrong");

        SmtpClient client;
        QString error;
        QVERIFY(!client.testConnection(account, &error));
        QVERIFY2(error.contains(QStringLiteral("认证失败")), qPrintable(error));
        QVERIFY2(error.contains(QStringLiteral("应用专用密码")), qPrintable(error));

        server.quit();
        QVERIFY(server.wait(3000));
    }

    void directSend()
    {
        MockSmtpThread server;
        QSignalSpy ready(&server, &MockSmtpThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.email = QStringLiteral("me@example.com");
        account.name = QStringLiteral("我");
        account.smtpHost = QStringLiteral("127.0.0.1");
        account.smtpPort = server.port;
        account.smtpSecurity = QStringLiteral("none");
        account.username = QStringLiteral("user");
        account.password = QStringLiteral("pass");

        Mail mail;
        mail.to = {QStringLiteral("Bob <bob@example.com>")};
        mail.subject = QStringLiteral("SMTP 测试");
        mail.body = QStringLiteral("正文");
        mail.date = QDateTime::currentDateTime();
        const QByteArray mime = MimeParser::build(mail, account.name, account.email);
        SmtpClient client;
        QString error;
        QVERIFY2(client.send(account, mail, mime, &error), qPrintable(error));
        QVERIFY(server.data.contains("Subject:"));
        QVERIFY(server.data.contains("To: Bob <bob@example.com>"));

        server.quit();
        QVERIFY(server.wait(3000));
    }

    void outboxSendsPending()
    {
        MockSmtpThread server;
        QSignalSpy ready(&server, &MockSmtpThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        MailStore store;
        QString error;
        QVERIFY2(store.open(dir.path(), &error), qPrintable(error));
        const QString accountId = store.createAccount(QStringLiteral("网络邮箱"),
                                                      QStringLiteral("me@example.com"), QString());
        QVERIFY(store.updateAccount(accountId,
                                    QVariantMap{{QStringLiteral("smtpHost"), QStringLiteral("127.0.0.1")},
                                                {QStringLiteral("smtpPort"), int(server.port)},
                                                {QStringLiteral("smtpSecurity"), QStringLiteral("none")},
                                                {QStringLiteral("username"), QStringLiteral("user")},
                                                {QStringLiteral("password"), QStringLiteral("pass")}}));
        QVERIFY(store.setCurrentAccount(accountId));
        const QString id = store.send({QStringLiteral("bob@example.com")},
                                      QStringLiteral("Outbox 测试"), QStringLiteral("正文"));
        QVERIFY(!id.isEmpty());
        QCOMPARE(store.mail(id).value(QStringLiteral("smtpStatus")).toString(),
                 QStringLiteral("pending"));

        OutboxService outbox(&store);
        QSignalSpy finished(&outbox, &OutboxService::finished);
        outbox.sendPending();
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 5000);
        QCOMPARE(finished.first().at(0).toInt(), 1);
        QCOMPARE(store.mail(id).value(QStringLiteral("smtpStatus")).toString(),
                 QStringLiteral("sent"));
        QVERIFY(!server.data.isEmpty());

        // 发信前就固定 Message-ID：重试不会变成另一封邮件。
        const QString messageId = store.mail(id).value(QStringLiteral("messageId")).toString();
        QVERIFY(!messageId.isEmpty());
        QVERIFY(server.data.contains("Message-ID: <" + messageId.toUtf8()));

        // 重新入队再发一次，Message-ID 保持不变。
        QVERIFY(store.setSmtpResult(id, QStringLiteral("pending")));
        QSignalSpy resent(&outbox, &OutboxService::finished);
        outbox.sendPending();
        QTRY_VERIFY_WITH_TIMEOUT(resent.count() > 0, 5000);
        QCOMPARE(store.mail(id).value(QStringLiteral("messageId")).toString(), messageId);

        server.quit();
        QVERIFY(server.wait(3000));
    }

    void sendReturnsAfterDataAcceptance()
    {
        // 服务器接受 DATA 后故意不回 QUIT 的 221：客户端必须立即返回成功，
        // 否则进程退出时本地仍是 pending，重启会重复投递。
        MockSmtpThread server;
        server.delayQuit = true;
        QSignalSpy ready(&server, &MockSmtpThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.email = QStringLiteral("me@example.com");
        account.name = QStringLiteral("我");
        account.smtpHost = QStringLiteral("127.0.0.1");
        account.smtpPort = server.port;
        account.smtpSecurity = QStringLiteral("none");
        account.username = QStringLiteral("user");
        account.password = QStringLiteral("pass");

        Mail mail;
        mail.to = {QStringLiteral("bob@example.com")};
        mail.subject = QStringLiteral("快速返回");
        mail.body = QStringLiteral("body");
        mail.date = QDateTime::currentDateTime();
        const QByteArray mime = MimeParser::build(mail, account.name, account.email);
        SmtpClient client;
        QString error;
        QElapsedTimer timer;
        timer.start();
        QVERIFY2(client.send(account, mail, mime, &error), qPrintable(error));
        QVERIFY2(timer.elapsed() < 1500, qPrintable(QString::number(timer.elapsed())));
        QVERIFY(server.data.contains("Subject:"));

        server.quit();
        QVERIFY(server.wait(3000));
    }

    void authCredentialsAreRedactedFromLog()
    {
        // AUTH LOGIN 的用户名/密码是独立的 base64 行，通用脱敏器认不出来；
        // 日志里必须只剩占位符，不能出现可还原的凭据。
        MockSmtpThread server;
        QSignalSpy ready(&server, &MockSmtpThread::ready);
        server.start();
        QTRY_VERIFY_WITH_TIMEOUT(ready.count() > 0, 3000);

        Account account;
        account.email = QStringLiteral("me@example.com");
        account.smtpHost = QStringLiteral("127.0.0.1");
        account.smtpPort = server.port;
        account.smtpSecurity = QStringLiteral("none");
        account.username = QStringLiteral("redact-user@example.com");
        account.password = QStringLiteral("s3cret-pass-value");

        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString logPath = dir.filePath(QStringLiteral("smtp.log"));
        AppLog::shutdown();
        AppLog::init(logPath);
        QVERIFY(AppLog::enabled());

        SmtpClient client;
        QString error;
        QVERIFY2(client.testConnection(account, &error), qPrintable(error));
        AppLog::shutdown();

        QFile logFile(logPath);
        QVERIFY(logFile.open(QIODevice::ReadOnly));
        const QString log = QString::fromUtf8(logFile.readAll());
        QVERIFY2(log.contains(QStringLiteral("认证凭据已隐藏")), qPrintable(log));
        QVERIFY(!log.contains(account.username.toUtf8().toBase64()));
        QVERIFY(!log.contains(account.password.toUtf8().toBase64()));
        QVERIFY(!log.contains(account.password));

        server.quit();
        QVERIFY(server.wait(3000));
    }
};

QTEST_GUILESS_MAIN(SmtpTest)
#include "tst_smtp.moc"
