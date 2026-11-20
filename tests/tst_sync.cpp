#include "core/MailStore.h"
#include "core/TaskSync.h"

#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

using namespace Dearline;

class MockCalDav : public QTcpServer
{
    Q_OBJECT
public:
    QStringList methods;
    QStringList paths;
    QList<QByteArray> bodies;
    QList<QByteArray> auths;
    QList<QByteArray> requestHeads;
    QList<QByteArray> depths;
    bool fail = false;
    bool etagAfterData = false;
    bool requireIfMatch = false;
    QByteArray remote1Etag = "\"e1\"";
    int putDelayMs = 0;

protected:
    void incomingConnection(qintptr socketDescriptor) override
    {
        auto *socket = new QTcpSocket(this);
        socket->setSocketDescriptor(socketDescriptor);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
            QByteArray buffer = socket->property("buf").toByteArray();
            buffer += socket->readAll();
            socket->setProperty("buf", buffer);
            const int headerEnd = buffer.indexOf("\r\n\r\n");
            if (headerEnd < 0)
                return;
            const QByteArray head = buffer.left(headerEnd);
            int contentLength = 0;
            for (const QByteArray &line : head.split('\n')) {
                if (line.toLower().startsWith("content-length:"))
                    contentLength = line.mid(15).trimmed().toInt();
            }
            if (buffer.size() < headerEnd + 4 + contentLength)
                return;
            const QByteArray body = buffer.mid(headerEnd + 4, contentLength);
            const QList<QByteArray> lines = head.split('\n');
            const QList<QByteArray> first = lines.first().trimmed().split(' ');
            const QByteArray method = first.value(0);
            const QByteArray path = first.value(1);
            methods << QString::fromUtf8(method);
            paths << QString::fromUtf8(path);
            bodies << body;
            requestHeads << head;
            for (const QByteArray &line : lines) {
                if (line.toLower().startsWith("authorization:"))
                    auths << line.mid(14).trimmed();
                if (line.toLower().startsWith("depth:"))
                    depths << line.mid(6).trimmed();
            }

            QByteArray response;
            if (fail) {
                response = "HTTP/1.1 500 Internal Server Error\r\nContent-Length: 0\r\n"
                           "Connection: close\r\n\r\n";
            } else if (method == "REPORT") {
                const QByteArray calendar1 =
                    "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VTODO\r\n"
                    "UID:remote-1\r\nSUMMARY:远端任务\r\nDESCRIPTION:来自 CalDAV\r\n"
                    "DUE:20300102T090000Z\r\nPRIORITY:1\r\nSTATUS:NEEDS-ACTION\r\n"
                    "LAST-MODIFIED:20261119T010000Z\r\nEND:VTODO\r\nEND:VCALENDAR\r\n";
                const QByteArray calendar2 =
                    "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nBEGIN:VTODO\r\n"
                    "UID:remote-2\r\nSUMMARY:远端已完成\r\nSTATUS:COMPLETED\r\n"
                    "COMPLETED:20261118T100000Z\r\nPRIORITY:5\r\n"
                    "LAST-MODIFIED:20261118T100000Z\r\nEND:VTODO\r\nEND:VCALENDAR\r\n";
                const QByteArray xml =
                    "<?xml version=\"1.0\"?><d:multistatus xmlns:d=\"DAV:\" "
                    "xmlns:c=\"urn:ietf:params:xml:ns:caldav\">"
                    "<d:response><d:href>/cal/remote-1.ics</d:href><d:propstat><d:prop>"
                    + (etagAfterData
                         ? "<c:calendar-data>" + calendar1 + "</c:calendar-data>"
                               "<d:getetag>" + remote1Etag + "</d:getetag>"
                         : "<d:getetag>" + remote1Etag + "</d:getetag>"
                               "<c:calendar-data>" + calendar1 + "</c:calendar-data>") +
                    "</d:prop></d:propstat></d:response>"
                    "<d:response><d:href>/cal/remote-2.ics</d:href><d:propstat><d:prop>"
                    "<d:getetag>\"e2\"</d:getetag><c:calendar-data>" + calendar2 +
                    "</c:calendar-data></d:prop></d:propstat></d:response></d:multistatus>";
                response = "HTTP/1.1 207 Multi-Status\r\nContent-Type: application/xml\r\n"
                           "Content-Length: " + QByteArray::number(xml.size()) + "\r\n"
                           "Connection: close\r\n\r\n" + xml;
            } else if (method == "PUT") {
                bool ifMatchOk = true;
                if (requireIfMatch) {
                    ifMatchOk = false;
                    for (const QByteArray &line : lines) {
                        if (line.toLower().startsWith("if-match:") && line.contains(remote1Etag))
                            ifMatchOk = true;
                    }
                }
                if (!ifMatchOk) {
                    response = "HTTP/1.1 412 Precondition Failed\r\nContent-Length: 0\r\n"
                               "Connection: close\r\n\r\n";
                } else {
                    response = "HTTP/1.1 201 Created\r\nETag: \"e3\"\r\n"
                               "Content-Length: 0\r\nConnection: close\r\n\r\n";
                }
            } else if (method == "DELETE") {
                response = "HTTP/1.1 204 No Content\r\nContent-Length: 0\r\n"
                           "Connection: close\r\n\r\n";
            } else {
                response = "HTTP/1.1 405 Method Not Allowed\r\nContent-Length: 0\r\n"
                           "Connection: close\r\n\r\n";
            }
            if (method == "PUT" && putDelayMs > 0) {
                QTimer::singleShot(putDelayMs, socket, [socket, response]() {
                    socket->write(response);
                    socket->disconnectFromHost();
                });
                return;
            }
            socket->write(response);
            socket->disconnectFromHost();
        });
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    }
};

class SyncTest : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;
    MailStore *m_store = nullptr;
    MockCalDav *m_server = nullptr;
    QString m_accountId;

private slots:
    void init()
    {
        QVERIFY(m_dir.isValid());
        m_store = new MailStore(this);
        QString error;
        m_store->setDemoSeed(true);
        QVERIFY2(m_store->open(m_dir.path(), &error), qPrintable(error));
        m_server = new MockCalDav;
        QVERIFY(m_server->listen(QHostAddress::LocalHost, 0));
        m_accountId = m_store->createAccount(QStringLiteral("CalDAV"),
                                             QStringLiteral("cal@example.com"), QString());
        QVERIFY(!m_accountId.isEmpty());
        QVERIFY(m_store->updateAccount(m_accountId,
                                       QVariantMap{{QStringLiteral("syncUrl"),
                                                    QStringLiteral("http://127.0.0.1:%1/cal/")
                                                        .arg(m_server->serverPort())},
                                                   {QStringLiteral("syncUser"), QStringLiteral("user")},
                                                   {QStringLiteral("syncPassword"), QStringLiteral("pass")},
                                                   {QStringLiteral("syncEnabled"), true}}));
        QVERIFY(m_store->setCurrentAccount(m_accountId));
    }

    void cleanup()
    {
        delete m_server;
        delete m_store;
        m_server = nullptr;
        m_store = nullptr;
        QDir(m_dir.path()).removeRecursively();
        QDir().mkpath(m_dir.path());
    }

    void syncFailure()
    {
        m_server->fail = true;
        TaskSync sync(m_store);
        QSignalSpy finished(&sync, &TaskSync::finished);
        sync.syncAccount(m_accountId);
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 5000);
        QVERIFY(!finished.first().at(1).toBool());
        QVERIFY(finished.first().at(2).toString().contains(QStringLiteral("HTTP")));
    }

    void syncUpAndDown()
    {
        const QString localId = m_store->createTask(QStringLiteral("本地任务"),
                                                    QDateTime::currentDateTime().addDays(1),
                                                    QStringLiteral("本地备注"), QString(), 2,
                                                    m_accountId);
        QVERIFY(!localId.isEmpty());

        TaskSync sync(m_store);
        QSignalSpy finished(&sync, &TaskSync::finished);
        sync.syncAccount(m_accountId);
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 5000);
        const QList<QVariant> args = finished.first();
        QCOMPARE(args.at(0).toString(), m_accountId);
        QVERIFY2(args.at(1).toBool(), qPrintable(args.at(2).toString()));
        QCOMPARE(args.at(3).toInt(), 1); // uploaded
        QCOMPARE(args.at(4).toInt(), 2); // downloaded

        QVERIFY(m_server->methods.contains(QStringLiteral("REPORT")));
        QVERIFY(m_server->methods.contains(QStringLiteral("PUT")));
        QVERIFY(m_server->auths.first().startsWith("Basic "));
        QVERIFY2(m_server->depths.contains(QByteArray("1")),
                 "calendar-query 必须发送 Depth: 1");

        const QVariantList tasks = m_store->taskList(m_accountId);
        bool sawRemote1 = false;
        bool sawRemote2 = false;
        bool sawLocal = false;
        for (const QVariant &v : tasks) {
            const QVariantMap t = v.toMap();
            const QString uid = t.value(QStringLiteral("uid")).toString();
            if (uid == QStringLiteral("remote-1")) {
                sawRemote1 = true;
                QCOMPARE(t.value(QStringLiteral("title")).toString(), QStringLiteral("远端任务"));
                QCOMPARE(t.value(QStringLiteral("priority")).toInt(), 2);
                QVERIFY(t.value(QStringLiteral("due")).toString().startsWith(QStringLiteral("2030-01-02")));
            } else if (uid == QStringLiteral("remote-2")) {
                sawRemote2 = true;
                QVERIFY(t.value(QStringLiteral("completed")).toBool());
            } else if (t.value(QStringLiteral("id")).toString() == localId) {
                sawLocal = true;
                QVERIFY(!t.value(QStringLiteral("dirty")).toBool());
                QCOMPARE(t.value(QStringLiteral("etag")).toString(), QStringLiteral("\"e3\""));
                QVERIFY(!t.value(QStringLiteral("href")).toString().isEmpty());
            }
        }
        QVERIFY(sawRemote1);
        QVERIFY(sawRemote2);
        QVERIFY(sawLocal);

        bool putHasSummary = false;
        for (const QByteArray &body : m_server->bodies) {
            if (body.contains("SUMMARY:"))
                putHasSummary = body.contains("SUMMARY:") && body.contains("本地任务");
        }
        QVERIFY(putHasSummary);

        // A newer local edit wins over the older remote object and is uploaded.
        QVERIFY(m_store->updateTask(localId, QVariantMap{{QStringLiteral("title"),
                                                          QStringLiteral("本地任务改")}}));
        finished.clear();
        sync.syncAccount(m_accountId);
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 5000);
        QVERIFY(finished.first().at(1).toBool());
        QCOMPARE(finished.first().at(3).toInt(), 1);
        QCOMPARE(m_store->task(localId).value(QStringLiteral("title")).toString(),
                 QStringLiteral("本地任务改"));
    }

    void foreignHrefDoesNotLeakCredentials()
    {
        // 旧 href 指向另一台主机时，不能把当前账户的 Authorization 发过去。
        MockCalDav evil;
        QVERIFY(evil.listen(QHostAddress::LocalHost, 0));

        Task task;
        task.accountId = m_accountId;
        task.uid = QStringLiteral("foreign-1");
        task.title = QStringLiteral("外来任务");
        task.href = QStringLiteral("http://127.0.0.1:%1/steal.ics").arg(evil.serverPort());
        task.updated = QDateTime::currentDateTime();
        task.created = task.updated;
        task.dirty = false;
        QVERIFY(m_store->applyRemoteTask(task));
        QString taskId;
        for (const QVariant &v : m_store->taskList(m_accountId)) {
            if (v.toMap().value(QStringLiteral("uid")).toString() == QStringLiteral("foreign-1"))
                taskId = v.toMap().value(QStringLiteral("id")).toString();
        }
        QVERIFY(!taskId.isEmpty());
        QVERIFY(m_store->updateTask(taskId, QVariantMap{{QStringLiteral("notes"),
                                                          QStringLiteral("重新上传")}}));

        TaskSync sync(m_store);
        QSignalSpy finished(&sync, &TaskSync::finished);
        sync.syncAccount(m_accountId);
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 5000);
        QVERIFY(finished.at(0).at(1).toBool());

        QVERIFY2(evil.methods.isEmpty(), "不能向旧主机的 href 发送请求");
        QVERIFY(evil.auths.isEmpty());
        // 应该按当前集合重新关联资源
        QVERIFY(m_server->paths.contains(QStringLiteral("/cal/foreign-1.ics")));
        QVERIFY(m_store->task(taskId).value(QStringLiteral("href")).toString().startsWith(
            QStringLiteral("http://127.0.0.1:")));
    }

    void stalePutDoesNotClearNewerEdit()
    {
        m_server->putDelayMs = 300;
        const QString taskId = m_store->createTask(QStringLiteral("上传期间会改"),
                                                    QDateTime::currentDateTime().addDays(2),
                                                    QString(), QString(), 1, m_accountId);
        QVERIFY(!taskId.isEmpty());
        TaskSync sync(m_store);
        QSignalSpy finished(&sync, &TaskSync::finished);
        sync.syncAccount(m_accountId);
        QTRY_VERIFY_WITH_TIMEOUT(m_server->methods.contains(QStringLiteral("PUT")), 5000);
        // PUT 还没返回时再编辑一次：旧响应不能把新版本标成已同步。
        QVERIFY(m_store->updateTask(taskId, QVariantMap{{QStringLiteral("notes"),
                                                          QStringLiteral("上传期间的新编辑")}}));
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 5000);
        const QVariantMap afterFirst = m_store->task(taskId);
        QVERIFY(afterFirst.value(QStringLiteral("dirty")).toBool());
        QCOMPARE(afterFirst.value(QStringLiteral("notes")).toString(),
                 QStringLiteral("上传期间的新编辑"));
        // 服务器已确认的 href/ETag 仍要保存，下一次带 If-Match 更新，而不是
        // 继续用 If-None-Match:* 触发 412。
        QVERIFY(!afterFirst.value(QStringLiteral("href")).toString().isEmpty());
        QCOMPARE(afterFirst.value(QStringLiteral("etag")).toString(), QStringLiteral("\"e3\""));

        m_server->putDelayMs = 0;
        m_server->methods.clear();
        m_server->paths.clear();
        finished.clear();
        sync.syncAccount(m_accountId);
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 5000);
        QVERIFY(finished.at(0).at(1).toBool());
        QVERIFY(!m_store->task(taskId).value(QStringLiteral("dirty")).toBool());
        QVERIFY(m_server->methods.contains(QStringLiteral("PUT")));
    }

    void etagAfterCalendarDataIsKept()
    {
        m_server->etagAfterData = true;
        m_server->remote1Etag = "\"etag-late\"";
        TaskSync sync(m_store);
        QSignalSpy finished(&sync, &TaskSync::finished);
        sync.syncAccount(m_accountId);
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 5000);
        QVERIFY(finished.at(0).at(1).toBool());
        bool checked = false;
        for (const QVariant &v : m_store->taskList(m_accountId)) {
            const QVariantMap task = v.toMap();
            if (task.value(QStringLiteral("uid")).toString() != QStringLiteral("remote-1"))
                continue;
            checked = true;
            QCOMPARE(task.value(QStringLiteral("etag")).toString(),
                     QStringLiteral("\"etag-late\""));
        }
        QVERIFY(checked);
    }

    void localNewerEditUsesServerEtag()
    {
        // 先下载 remote-1，拿到初始 ETag。
        TaskSync sync(m_store);
        QSignalSpy finished(&sync, &TaskSync::finished);
        sync.syncAccount(m_accountId);
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 5000);
        QVERIFY(finished.at(0).at(1).toBool());

        QString taskId;
        for (const QVariant &v : m_store->taskList(m_accountId)) {
            if (v.toMap().value(QStringLiteral("uid")).toString() == QStringLiteral("remote-1"))
                taskId = v.toMap().value(QStringLiteral("id")).toString();
        }
        QVERIFY(!taskId.isEmpty());

        // 服务器 ETag 更新，同时本地有更新的编辑：下一轮必须先吸收新 ETag，
        // 再用 If-Match 上传，否则会一直 412。
        m_server->remote1Etag = "\"etag-new\"";
        m_server->requireIfMatch = true;
        QVERIFY(m_store->updateTask(taskId, QVariantMap{{QStringLiteral("title"),
                                                          QStringLiteral("本地新编辑")}}));
        finished.clear();
        m_server->methods.clear();
        m_server->requestHeads.clear();
        sync.syncAccount(m_accountId);
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 5000);
        QVERIFY2(finished.at(0).at(1).toBool(),
                 qPrintable(finished.at(0).at(2).toString()));
        QCOMPARE(m_store->task(taskId).value(QStringLiteral("dirty")).toBool(), false);
        bool putHadMatch = false;
        for (const QByteArray &head : m_server->requestHeads) {
            if (head.startsWith("PUT ") && head.contains("If-Match: \"etag-new\"")) {
                putHadMatch = true;
                break;
            }
        }
        QVERIFY2(putHadMatch, "PUT 必须带服务器最新的 If-Match");
    }

    void caldavCollectionChangeRebindsTask()
    {
        Task task;
        task.accountId = m_accountId;
        task.uid = QStringLiteral("collection-1");
        task.title = QStringLiteral("换日历");
        task.href = QStringLiteral("http://127.0.0.1:%1/personal/collection-1.ics")
                        .arg(m_server->serverPort());
        task.updated = QDateTime::currentDateTime();
        task.created = task.updated;
        task.dirty = false;
        QVERIFY(m_store->applyRemoteTask(task));
        QString taskId;
        for (const QVariant &v : m_store->taskList(m_accountId)) {
            if (v.toMap().value(QStringLiteral("uid")).toString() == QStringLiteral("collection-1"))
                taskId = v.toMap().value(QStringLiteral("id")).toString();
        }
        QVERIFY(!taskId.isEmpty());
        QVERIFY(m_store->updateTask(taskId, QVariantMap{{QStringLiteral("notes"),
                                                          QStringLiteral("改到新日历")}}));
        QString error;
        QVERIFY2(m_store->updateAccount(m_accountId,
                                        QVariantMap{{QStringLiteral("syncUrl"),
                                                     QStringLiteral("http://127.0.0.1:%1/work/")
                                                         .arg(m_server->serverPort())}}),
                 qPrintable(error));

        m_server->methods.clear();
        m_server->paths.clear();
        TaskSync sync(m_store);
        QSignalSpy finished(&sync, &TaskSync::finished);
        sync.syncAccount(m_accountId);
        QTRY_VERIFY_WITH_TIMEOUT(finished.count() > 0, 5000);
        QVERIFY(finished.at(0).at(1).toBool());
        // 新日历集合：PUT 只能写到 /work/，不能回写旧 /personal/。
        bool wroteNewCollection = false;
        for (const QString &path : m_server->paths) {
            if (path.contains(QStringLiteral("/personal/")))
                QFAIL("不应写回旧日历集合");
            if (path.endsWith(QStringLiteral("/work/collection-1.ics")))
                wroteNewCollection = true;
        }
        QVERIFY(wroteNewCollection);
    }
};

QTEST_GUILESS_MAIN(SyncTest)
#include "tst_sync.moc"
