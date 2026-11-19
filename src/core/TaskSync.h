#pragma once

#include "core/Account.h"
#include "core/Task.h"

#include <QDateTime>
#include <QNetworkAccessManager>
#include <QObject>
#include <QQueue>
#include <QVariantMap>

class QNetworkReply;

namespace Dearline {

class MailStore;

class TaskSync : public QObject
{
    Q_OBJECT
public:
    explicit TaskSync(MailStore *store, QObject *parent = nullptr);

    bool busy() const { return m_busy; }
    void syncAccount(const QString &accountId);

signals:
    void started(const QString &accountId);
    void finished(const QString &accountId, bool ok, const QString &message,
                  int uploaded, int downloaded);

private:
    struct RemoteTask {
        QString uid;
        QString href;
        QString etag;
        QString title;
        QString notes;
        QDateTime due;
        QDateTime updated;
        QDateTime completedAt;
        int priority = 1;
        bool completed = false;
    };

    void fetch();
    void onFetchFinished(QNetworkReply *reply);
    void uploadNext();
    void onPutFinished(QNetworkReply *reply);
    void finish(bool ok, const QString &message);
    bool parseMultiStatus(const QByteArray &data, QList<RemoteTask> *tasks, QString *error);
    static bool parseICal(const QString &data, RemoteTask *task);
    static QString buildICal(const QVariantMap &task);

    MailStore *m_store = nullptr;
    QNetworkAccessManager m_nam;
    Account m_account;
    bool m_busy = false;
    int m_uploaded = 0;
    int m_downloaded = 0;
    QQueue<QVariantMap> m_pending;
    QVariantMap m_uploading;
    QNetworkReply *m_reply = nullptr;
};

} // namespace Dearline
