#pragma once

#include <QObject>
#include <QProcess>
#include <QTimer>

namespace Dearline {

// 通过外部 Agent CLI（pi / hermes / claude，或 DEARLINE_ASSISTANT_CMD 指定）
// 做一次无工具的一问一答。只在 GUI 线程使用，异步返回结果。
class AssistantService : public QObject
{
    Q_OBJECT

public:
    explicit AssistantService(QObject *parent = nullptr);

    bool busy() const { return m_process != nullptr; }
    QString resolvedCommand() const;
    // 测试/诊断用：当前环境能识别到的 agent 命令；找不到返回空。
    static QString detectCommand();

    void run(const QString &prompt);
    void cancel();
    void setCommandOverride(const QString &command);
    QString commandOverride() const { return m_commandOverride; }

signals:
    void busyChanged();
    void resultReady(const QString &text);
    void failed(const QString &message);

private:
    void finishWithError(const QString &message);
    void cleanup();

    QProcess *m_process = nullptr;
    QTimer m_timeout;
    QString m_commandOverride;
};

} // namespace Dearline
