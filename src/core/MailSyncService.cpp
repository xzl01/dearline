#include "core/MailSyncService.h"

#include "core/AppLog.h"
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

MailSyncService::~MailSyncService()
{
    // 退出时等待后台线程收尾，避免进程结束时线程仍在访问已销毁的对象。
    if (m_thread && m_thread->isRunning()) {
        m_thread->requestInterruption();
        m_thread->wait(5000);
    }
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
    const QString folder = account.imapFolder.isEmpty() ? QStringLiteral("INBOX") : account.imapFolder;
    const QSet<QString> known = m_store->knownRemoteUids(account.id, folder);

    m_busy = true;
    m_accountId = accountId;
    AppLog::line(QStringLiteral("sync"),
                 QStringLiteral("开始收信：%1 (%2:%3)")
                     .arg(account.name, account.imapHost)
                     .arg(account.imapPort));
    emit started(accountId);

    int limit = m_store->meta(QStringLiteral("syncLimit")).toInt();
    if (limit <= 0)
        limit = 30;
    limit = qBound(10, limit, 500);

    QPointer<MailSyncService> guard(this);
    m_thread = QThread::create([guard, account, known, limit]() {
        QList<Mail> mails;
        QString error;
        ImapClient client;
        const bool ok = client.fetchInbox(account, &mails, &error, limit, known);
        if (!guard)
            return;
        QMetaObject::invokeMethod(guard, [guard, account, ok, mails, error]() {
            if (guard)
                guard->applyResult(account, ok, mails, error);
        }, Qt::QueuedConnection);
    });
    connect(m_thread, &QThread::finished, this, [this]() {
        m_thread = nullptr;
    });
    connect(m_thread, &QThread::finished, m_thread, &QObject::deleteLater);
    m_thread->start();
}

void MailSyncService::applyResult(const Account &account, bool ok, const QList<Mail> &mails,
                                  const QString &error)
{
    if (!ok) {
        const QString reason = error.isEmpty() ? QStringLiteral("IMAP 同步失败") : error;
        // 失败原因留在账户上，设置页能直接看到，不用翻 Toast。
        m_store->updateAccount(account.id,
                               QVariantMap{{QStringLiteral("lastMailSync"), QDateTime::currentDateTime()},
                                           {QStringLiteral("lastMailError"), reason}});
        finish(account.id, false, reason, 0);
        return;
    }
    const int inserted = mails.isEmpty() ? 0 : m_store->upsertRemoteMails(mails);
    if (inserted < 0) {
        m_store->updateAccount(account.id,
                               QVariantMap{{QStringLiteral("lastMailSync"), QDateTime::currentDateTime()},
                                           {QStringLiteral("lastMailError"), QStringLiteral("邮件写入本地失败")}});
        finish(account.id, false, QStringLiteral("邮件写入本地失败"), 0);
        return;
    }
    m_store->updateAccount(account.id,
                           QVariantMap{{QStringLiteral("lastMailSync"), QDateTime::currentDateTime()},
                                       {QStringLiteral("lastMailError"), QString()}});
    const QString message = mails.isEmpty() ? QStringLiteral("没有新邮件")
        : inserted == 0                 ? QStringLiteral("已是最新（%1 封已存在）").arg(mails.size())
                                        : QStringLiteral("收到 %1 封新邮件").arg(inserted);
    finish(account.id, true, message, inserted);
}

void MailSyncService::finish(const QString &accountId, bool ok, const QString &message, int fetched)
{
    AppLog::line(QStringLiteral("sync"),
                 QStringLiteral("%1：%2（新邮件 %3）")
                     .arg(ok ? QStringLiteral("成功") : QStringLiteral("失败"), message)
                     .arg(fetched));
    m_busy = false;
    m_accountId.clear();
    emit finished(accountId, ok, message, fetched);
}

} // namespace Dearline
