#include "core/OutboxService.h"

#include "core/AppLog.h"
#include "core/ImapClient.h"
#include "core/MailStore.h"
#include "core/MimeParser.h"
#include "core/SmtpClient.h"

#include <QFileInfo>
#include <QCoreApplication>
#include <QElapsedTimer>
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
        // 工作线程可能正阻塞在“发送结果写库”的 BlockingQueuedConnection 上；
        // 主线程必须继续处理事件，否则双方互等，退出会卡满 5 秒。
        QElapsedTimer timer;
        timer.start();
        while (m_thread->isRunning() && timer.elapsed() < 5000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            m_thread->wait(50);
        }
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
        // 每批发送分配独立投递版本：撤销后重发同一草稿 ID 时，旧任务不能
        // 再通过“ID + pending”检查把新版本标成已发送。
        job.attempt = m_store->ensureSmtpAttempt(job.mail.id);
        if (job.attempt.isEmpty()) {
            m_store->setSmtpResult(job.mail.id, QStringLiteral("failed"),
                                   QStringLiteral("无法记录投递版本，邮件未发送"));
            continue;
        }
        job.mail.smtpAttempt = job.attempt;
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
        // 附件必须在进入 SMTP 前确认可读：转发收到的邮件时附件只有元数据，
        // 直接构造 MIME 会发出“同名 0 字节文件”。
        bool attachmentOk = true;
        for (const Attachment &attachment : job.mail.attachments) {
            const QFileInfo info(attachment.localPath);
            if (attachment.localPath.isEmpty() || !info.exists() || !info.isFile()
                || !info.isReadable()) {
                m_store->setSmtpResult(job.mail.id, QStringLiteral("failed"),
                                       QStringLiteral("附件「%1」未下载或无法读取，邮件未发送")
                                           .arg(attachment.name));
                attachmentOk = false;
                break;
            }
        }
        if (!attachmentOk)
            continue;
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
            // 发送前复核：用户在“加入发件箱”之后撤销/改回草稿时，不能
            // 让已经排进本批次的旧内容继续投递。
            if (guard) {
                bool allowed = false;
                QMetaObject::invokeMethod(guard, [guard, id = job.mail.id,
                                                  attempt = job.attempt, &allowed]() {
                    if (guard)
                        allowed = guard->isJobSendable(id, attempt);
                }, Qt::BlockingQueuedConnection);
                if (!allowed) {
                    result.skipped = true;
                    results << result;
                    continue;
                }
            }
            // 发送前把“投递中”落盘：进程若在等待服务器结果时退出，
            // 重启后能识别为“结果未知”，而不是直接重发。
            bool markerOk = false;
            if (guard) {
                QMetaObject::invokeMethod(guard, [guard, id = job.mail.id,
                                                  attempt = job.attempt, &markerOk]() {
                    if (guard)
                        markerOk = guard->beginDelivery(id, attempt);
                }, Qt::BlockingQueuedConnection);
            }
            if (!markerOk) {
                result.error = QStringLiteral("无法记录投递中状态，邮件未发送");
                if (guard) {
                    QMetaObject::invokeMethod(guard, [guard, id = job.mail.id,
                                                      attempt = job.attempt,
                                                      err = result.error]() {
                        if (guard)
                            guard->recordMailResult(id, false, err, attempt);
                    }, Qt::BlockingQueuedConnection);
                }
                results << result;
                continue;
            }
            SmtpClient client;
            QString error;
            result.ok = client.send(job.account, job.mail, job.mime, &error);
            result.error = error;
            // SMTP 已经接受就立刻持久化，不能等整批结束：中途退出/崩溃后，
            // 这些邮件仍会是 pending，重启后会重复投递。
            if (guard) {
                QMetaObject::invokeMethod(guard, [guard, id = result.id, ok = result.ok,
                                                  err = result.error, attempt = job.attempt]() {
                    if (guard)
                        guard->recordMailResult(id, ok, err, attempt);
                }, Qt::BlockingQueuedConnection);
            }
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
        // 结果已在每封发送成功后立即写库，这里只统计以更新界面。
        if (result.skipped)
            continue;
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

bool OutboxService::isJobSendable(const QString &id, const QString &attempt) const
{
    if (!m_store || attempt.isEmpty())
        return false;
    const QVariantMap mail = m_store->mail(id);
    return mail.value(QStringLiteral("folder")).toString() == QStringLiteral("sent")
        && mail.value(QStringLiteral("smtpStatus")).toString() == QStringLiteral("pending")
        && mail.value(QStringLiteral("smtpAttempt")).toString() == attempt;
}

bool OutboxService::beginDelivery(const QString &id, const QString &attempt)
{
    return m_store && m_store->beginSmtpDelivery(id, attempt);
}

void OutboxService::recordMailResult(const QString &id, bool ok, const QString &error,
                                     const QString &attempt)
{
    if (!m_store || id.isEmpty())
        return;
    m_store->setSmtpResult(id, ok ? QStringLiteral("sent") : QStringLiteral("failed"), error,
                           attempt);
}

void OutboxService::setBusy(bool busy)
{
    if (m_busy == busy)
        return;
    m_busy = busy;
    emit busyChanged();
}

} // namespace Dearline
