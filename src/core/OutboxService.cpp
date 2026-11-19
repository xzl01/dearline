#include "core/OutboxService.h"

#include "core/MailStore.h"
#include "core/MimeParser.h"
#include "core/SmtpClient.h"

#include <QJsonObject>
#include <QMetaObject>
#include <QPointer>
#include <QThread>
#include <QTimer>
#include <QVariantMap>

namespace Dearline {

OutboxService::OutboxService(MailStore *store, QObject *parent)
    : QObject(parent)
    , m_store(store)
{
}

int OutboxService::queued() const
{
    return m_store ? m_store->pendingOutbox().size() : 0;
}

void OutboxService::sendPending()
{
    if (m_busy)
        return;
    const QVariantList pending = m_store->pendingOutbox();
    if (pending.isEmpty())
        return;

    QVector<Job> jobs;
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
        job.mime = MimeParser::build(job.mail, job.account.name, job.account.email);
        jobs << job;
    }
    if (jobs.isEmpty())
        return;

    setBusy(true);
    emit started(jobs.size());
    QPointer<OutboxService> guard(this);
    QThread *thread = QThread::create([guard, jobs]() {
        QVector<Result> results;
        for (const Job &job : jobs) {
            Result result;
            result.id = job.mail.id;
            SmtpClient client;
            QString error;
            result.ok = client.send(job.account, job.mail, job.mime, &error);
            result.error = error;
            results << result;
        }
        if (!guard)
            return;
        QMetaObject::invokeMethod(guard, [guard, results]() {
            if (guard)
                guard->applyResults(results);
        }, Qt::QueuedConnection);
    });
    connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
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
