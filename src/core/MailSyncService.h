#pragma once

#include "core/Account.h"
#include "core/MailTypes.h"

#include <QObject>
#include <QString>

class QThread;

namespace Dearline {

class MailStore;

class MailSyncService : public QObject
{
    Q_OBJECT
public:
    explicit MailSyncService(MailStore *store, QObject *parent = nullptr);
    ~MailSyncService() override;

    bool busy() const { return m_busy; }
    QString accountId() const { return m_accountId; }
    void syncAccount(const QString &accountId);

signals:
    void started(const QString &accountId);
    void finished(const QString &accountId, bool ok, const QString &message, int fetched);

private:
    void applyResult(const Account &account, const QString &folder, bool ok,
                     const QList<Mail> &mails, const QString &error, quint32 serverUidValidity,
                     bool uidValidityChanged);
    void finish(const QString &accountId, bool ok, const QString &message, int fetched);

    MailStore *m_store = nullptr;
    bool m_busy = false;
    QString m_accountId;
    QThread *m_thread = nullptr;
};

} // namespace Dearline
