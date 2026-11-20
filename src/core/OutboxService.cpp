#include "core/OutboxService.h"

#include "core/AppLog.h"
#include "core/ImapClient.h"
#include "core/MailStore.h"
#include "core/MimeParser.h"
#include "core/SmtpClient.h"

#include <QJsonObject>
#include <QMetaObject>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <QUuid>
#include <QVariantMap>

namespace Dearline {

OutboxService::OutboxService(MailStore *store, QObject *parent)
    : QObject(parent)
    , m_store(store)
{
}

OutboxService::~OutboxService()
{
    if (m_thread && m_thread->isRunning()) {
        m_thread->requestInterruption();
        m_thread->wait(5000);
    }
}

int OutboxService::queued() const
{
    return m_store ? int(m_store->pendingOutbox().size()) : 0;
}

void OutboxService::sendPending()
{
    if (m_busy)
        return;
    const QVariantList pending = m_store->pendingOutbox();
    if (pending.isEmpty())
        return;

    QVector<Job> jobs;
    jobs.reserve(pending.size());
    for (const QVariant &v : pending) {
        const QVariantMap map = v.toMap();
        Job job;
        job.mail = Mail::fromJson(QJsonObject::fromVariantMap(map));
        job.account = Account::fromJson(
            QJsonObject::fromVariantMap(m_store->accountConfig(job.mail.accountId)));
        if (job.mail.id.isEmpty())
            continue;
        if (job.account.smtpHost.isEmpty() || job.account.username.isEmpty()) {
            m_store->setSmtpResult(job.mail.id, QStringLiteral("failed"),
                                   QStringLiteral("账户未配置 SMTP"));
            continue;
        }
        // 先固定 Message-ID 再发送：崩溃后重发不会产生两封不同的邮件。
        // 域用账户邮箱域名（与 git send-email 一致），没有域名才退回 dearl.local。
        if (job.mail.messageId.isEmpty()) {
            QString domain = job.account.email.section(QLatin1Char('@'), 1).trimmed();
            if (domain.isEmpty())
                domain = QStringLiteral("dearline.local");
            job.mail.messageId = QUuid::createUuid().toString(QUuid::WithoutBraces)
                + QLatin1Char('@') + domain;
            m_store->setMessageId(job.mail.id, job.mail.messageId);
        }
        job.mime = MimeParser::build(job.mail, job.account.name, job.account.email);
        jobs << job;
    }
    if (jobs.isEmpty())
        return;

    setBusy(true);
    AppLog::line(QStringLiteral("outbox"),
                 QStringLiteral("开始发送 %1 封").arg(jobs.size()));
    emit started(int(jobs.size()));
    QPointer<OutboxService> guard(this);
    m_thread = QThread::create([guard, jobs]() {
        QVector<Result> results;
        results.reserve(jobs.size());
        for (const Job &job : jobs) {
            if (QThread::currentThread()->isInterruptionRequested())
                break;
            Result result;
            result.id = job.mail.id;
            SmtpClient client;
            QString error;
            result.ok = client.send(job.account, job.mail, job.mime, &error);
            result.error = error;
            if (result.ok && !job.account.imapHost.isEmpty()) {
                // 最好的努力：把已发送副本追加到服务器 Sent，失败只记日志，不影响发送结果。
                ImapClient imap;
                QString appendError;
                if (!imap.appendToSent(job.account, job.mime, &appendError))
                    AppLog::line(QStringLiteral("outbox"),
                                 QStringLiteral("已发送副本追加到 IMAP Sent 失败：%1").arg(appendError));
            }
            results << result;
        }
        if (!guard)
            return;
        QMetaObject::invokeMethod(guard, [guard, results]() {
            if (guard)
                guard->applyResults(results);
        }, Qt::QueuedConnection);
    });
    connect(m_thread, &QThread::finished, this, [this]() {
        m_thread = nullptr;
    });
    connect(m_thread, &QThread::finished, m_thread, &QObject::deleteLater);
    m_thread->start();
}

void OutboxService::applyResults(const QVector<Result> &results)
{
    int sent = 0;
    int failed = 0;
    QString lastError;
    for (const Result &result : results) {
        m_store->setSmtpResult(result.id,
                               result.ok ? QStringLiteral("sent") : QStringLiteral("failed"),
                               result.error);
        if (result.ok)
            ++sent;
        else {
            ++failed;
            lastError = result.error;
        }
    }
    setBusy(false);
    AppLog::line(QStringLiteral("outbox"),
                 QStringLiteral("发送结束：成功 %1，失败 %2 %3")
                     .arg(sent).arg(failed).arg(lastError));
    emit finished(sent, failed, lastError);
    if (!m_store->pendingOutbox().isEmpty())
        QTimer::singleShot(0, this, &OutboxService::sendPending);
}

void OutboxService::setBusy(bool busy)
{
    if (m_busy == busy)
        return;
    m_busy = busy;
    emit busyChanged();
}

} // namespace Dearline
