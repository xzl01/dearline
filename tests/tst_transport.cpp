#include "agent/AgentServer.h"
#include "core/AppController.h"
#include "core/MailStore.h"

#include <QDir>
#include <QElapsedTimer>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QTemporaryDir>
#include <QtTest>

using namespace Dearline;

class TransportTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    MailStore *m_store = nullptr;
    AppController *m_app = nullptr;
    AgentServer *m_server = nullptr;
    QLocalSocket *m_socket = nullptr;
    QByteArray m_buffer;
    int m_nextId = 0;

    QJsonObject readMessage(int timeoutMs = 3000)
    {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < timeoutMs) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
            const int nl = m_buffer.indexOf('\n');
            if (nl >= 0) {
                const QByteArray line = m_buffer.left(nl);
                m_buffer.remove(0, nl + 1);
                QJsonParseError error;
                const QJsonDocument doc = QJsonDocument::fromJson(line, &error);
                if (error.error == QJsonParseError::NoError && doc.isObject())
                    return doc.object();
                continue;
            }
            m_buffer += m_socket->readAll();
            QTest::qWait(5);
        }
        return {};
    }

    QJsonObject request(const QString &method, const QJsonObject &params = QJsonObject(),
                        int *errorCode = nullptr, QString *errorMessage = nullptr)
    {
        QJsonObject req;
        req.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
        req.insert(QStringLiteral("id"), ++m_nextId);
        req.insert(QStringLiteral("method"), method);
        req.insert(QStringLiteral("params"), params);
        m_socket->write(QJsonDocument(req).toJson(QJsonDocument::Compact) + '\n');
        m_socket->flush();

        const QJsonObject response = readMessage();
        if (response.contains(QStringLiteral("error"))) {
            const QJsonObject error = response.value(QStringLiteral("error")).toObject();
            if (errorCode)
                *errorCode = error.value(QStringLiteral("code")).toInt();
            if (errorMessage)
                *errorMessage = error.value(QStringLiteral("message")).toString();
        } else if (errorCode) {
            *errorCode = 0;
        }
        return response;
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
        m_server = new AgentServer(m_store, m_app, this);
        const QString socketPath = m_dir.path() + QStringLiteral("/agent.sock");
        QVERIFY2(m_server->listen(socketPath, &error), qPrintable(error));

        m_buffer.clear();
        m_nextId = 0;
        m_socket = new QLocalSocket(this);
        m_socket->connectToServer(socketPath);
        QVERIFY(m_socket->waitForConnected(1500));
        QTest::qWait(20);
    }

    void cleanup()
    {
        if (m_socket) {
            m_socket->disconnectFromServer();
            delete m_socket;
            m_socket = nullptr;
        }
        delete m_server;
        delete m_app;
        delete m_store;
        m_server = nullptr;
        m_app = nullptr;
        m_store = nullptr;
        QDir(m_dir.path()).removeRecursively();
        QDir().mkpath(m_dir.path());
    }

    void ping()
    {
        int code = -1;
        QString message;
        const QJsonObject response = request(QStringLiteral("system.ping"), {}, &code, &message);
        QCOMPARE(code, 0);
        QCOMPARE(response.value(QStringLiteral("jsonrpc")).toString(), QStringLiteral("2.0"));
        QCOMPARE(response.value(QStringLiteral("id")).toInt(), 1);
        QVERIFY(response.value(QStringLiteral("result")).toObject().value(QStringLiteral("pong")).toBool());
    }

    void listAndGet()
    {
        int code = -1;
        QString message;
        const QJsonObject list = request(QStringLiteral("mail.list"),
                                         QJsonObject{{QStringLiteral("folder"), QStringLiteral("inbox")}},
                                         &code, &message);
        QCOMPARE(code, 0);
        QCOMPARE(list.value(QStringLiteral("result")).toObject()
                     .value(QStringLiteral("mails")).toArray().size(), 12);

        const QJsonObject mail = request(QStringLiteral("mail.get"),
                                         QJsonObject{{QStringLiteral("id"), QStringLiteral("m-1001")}},
                                         &code, &message);
        QCOMPARE(code, 0);
        QVERIFY(mail.value(QStringLiteral("result")).toObject()
                    .value(QStringLiteral("mail")).toObject()
                    .value(QStringLiteral("body")).toString().contains(QStringLiteral("14:30")));
    }

    void errors()
    {
        int code = 0;
        QString message;
        request(QStringLiteral("unknown.method"), {}, &code, &message);
        QCOMPARE(code, -32601);
        QVERIFY(!message.isEmpty());

        request(QStringLiteral("mail.get"), QJsonObject{{QStringLiteral("id"), QStringLiteral("nope")}},
                &code, &message);
        QCOMPARE(code, 404);
        QVERIFY(message.contains(QStringLiteral("找不到")));
    }

    void malformedJson()
    {
        m_socket->write("{bad json\n");
        m_socket->flush();
        const QJsonObject response = readMessage();
        QVERIFY(response.contains(QStringLiteral("error")));
        QCOMPARE(response.value(QStringLiteral("error")).toObject()
                     .value(QStringLiteral("code")).toInt(), -32700);

        // The connection stays usable after a parse error.
        int code = -1;
        request(QStringLiteral("system.ping"), {}, &code);
        QCOMPARE(code, 0);
    }

    void subscribeAndNotify()
    {
        int code = -1;
        const QJsonObject sub = request(QStringLiteral("activity.subscribe"), {}, &code);
        QCOMPARE(code, 0);
        QVERIFY(sub.value(QStringLiteral("result")).toObject()
                    .value(QStringLiteral("subscribed")).toBool());

        QVERIFY(m_store->archive({QStringLiteral("m-1004")}, QStringLiteral("agent")));
        const QJsonObject notification = readMessage();
        QCOMPARE(notification.value(QStringLiteral("method")).toString(), QStringLiteral("activity"));
        QCOMPARE(notification.value(QStringLiteral("params")).toObject()
                     .value(QStringLiteral("action")).toString(), QStringLiteral("archive"));
    }

    void secondInstanceDoesNotStealSocket()
    {
        const QString socketPath = m_dir.path() + QStringLiteral("/agent-second.sock");
        AgentServer first(m_store, m_app, this);
        QString error;
        QVERIFY2(first.listen(socketPath, &error), qPrintable(error));

        AgentServer second(m_store, m_app, this);
        error.clear();
        QVERIFY(!second.listen(socketPath, &error));
        QVERIFY2(error.contains(QStringLiteral("另一个")), qPrintable(error));

        // 原实例的 socket 必须仍然可用。
        QLocalSocket client;
        client.connectToServer(socketPath);
        QVERIFY(client.waitForConnected(1000));
        QJsonObject req;
        req.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
        req.insert(QStringLiteral("id"), 1);
        req.insert(QStringLiteral("method"), QStringLiteral("system.ping"));
        req.insert(QStringLiteral("params"), QJsonObject());
        client.write(QJsonDocument(req).toJson(QJsonDocument::Compact) + '\n');
        client.flush();
        // 服务端和测试在同一个线程，必须让事件循环运行才能处理连接与响应。
        QTRY_VERIFY_WITH_TIMEOUT(client.canReadLine(), 3000);
        const QByteArray line = client.readLine();
        QVERIFY(line.contains("pong"));
    }

    void clientCountTracksConnection()
    {
        QTRY_COMPARE(m_server->clientCount(), 1);
        m_socket->disconnectFromServer();
        QTRY_COMPARE(m_server->clientCount(), 0);
    }
};

QTEST_GUILESS_MAIN(TransportTest)
#include "tst_transport.moc"
