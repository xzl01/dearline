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
        bool skipped = false; // 入队后又被撤销/移出已发送：不要再投递
        QString error;
    };
    // 工作线程在真正发 SMTP 前同步询问主线程：邮件是否仍是待发状态。
    bool isJobSendable(const QString &id) const;
    void applyResults(const QVector<Result> &results);
    // 每封 SMTP 结果立即写回数据库（在工作线程里同步调用到主线程执行）。
    void recordMailResult(const QString &id, bool ok, const QString &error);
    void setBusy(bool busy);

    MailStore *m_store = nullptr;
    bool m_busy = false;
    QThread *m_thread = nullptr;
};

} // namespace Dearline
