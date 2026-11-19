#pragma once

#include "core/Account.h"
#include "core/MailTypes.h"

#include <QObject>
#include <QString>
#include <QVector>

class QThread;

namespace Dearline {

class MailStore;

class OutboxService : public QObject
{
    Q_OBJECT
public:
    explicit OutboxService(MailStore *store, QObject *parent = nullptr);
    ~OutboxService() override;

    bool busy() const { return m_busy; }
    int queued() const;
    void sendPending();

signals:
    void started(int count);
    void finished(int sent, int failed, const QString &lastError);
    void busyChanged();

private:
    struct Job {
        Mail mail;
        Account account;
        QByteArray mime;
    };
    struct Result {
        QString id;
        bool ok = false;
        QString error;
    };
    void applyResults(const QVector<Result> &results);
    void setBusy(bool busy);

    MailStore *m_store = nullptr;
    bool m_busy = false;
    QThread *m_thread = nullptr;
};

} // namespace Dearline
