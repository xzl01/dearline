#include "core/MailSyncService.h"

#include "core/ImapClient.h"
#include "core/MailStore.h"

#include <QMetaObject>
#include <QPointer>
#include <QThread>

namespace Dearline {

MailSyncService::MailSyncService(MailStore *store, QObject *parent)
    : QObject(parent)
    , m_store(store)
{
}

void MailSyncService::syncAccount(const QString &accountId)
{
    if (m_busy)
        return;
    const QVariantMap data = m_store->accountConfig(accountId);
    if (data.isEmpty()) {
        emit finished(accountId, false, QStringLiteral("找不到账户"), 0);
        return;
    }
    const Account account = Account::fromJson(QJsonObject::fromVariantMap(data));
    if (!account.mailSyncEnabled || account.imapHost.trimmed().isEmpty()) {
        emit finished(accountId, false, QStringLiteral("该账户尚未配置 IMAP 收信"), 0);
        return;
    }
    m_busy = true;
    m_accountId = accountId;
    emit started(accountId);

    QPointer<MailSyncService> guard(this);
    QThread *thread = QThread::create([guard, account]() {
        QList<Mail> mails;
        QString error;
        ImapClient client;
        const bool ok = client.fetchInbox(account, &mails, &error);
        if (!guard)
            return;
        QMetaObject::invokeMethod(guard, [guard, account, ok, mails, error]() {
            if (guard)
                guard->applyResult(account, ok, mails, error);
        }, Qt::QueuedConnection);
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

void MailSyncService::applyResult(const Account &account, bool ok, const QList<Mail> &mails,
                                  const QString &error)
{
    if (!ok) {
        finish(account.id, false, error.isEmpty() ? QStringLiteral("IMAP 同步失败") : error, 0);
        return;
    }
    int fetched = 0;
    for (const Mail &mail : mails) {
        if (m_store->upsertRemoteMail(mail))
            ++fetched;
    }
    m_store->updateAccount(account.id,
                           QVariantMap{{QStringLiteral("lastMailSync"), QDateTime::currentDateTime()}});
    finish(account.id, true,
           fetched == 0 ? QStringLiteral("没有新邮件")
                        : QStringLiteral("已同步 %1 封邮件").arg(fetched),
           fetched);
}

void MailSyncService::finish(const QString &accountId, bool ok, const QString &message, int fetched)
{
    m_busy = false;
    m_accountId.clear();
    emit finished(accountId, ok, message, fetched);
}

} // namespace Dearline
