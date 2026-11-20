#pragma once

#include <QObject>
#include <QPointer>
#include <QProcess>
#include <QTimer>

class QNetworkAccessManager;
class QNetworkReply;

namespace Dearline {

// AI 一问一答。优先使用 OpenAI-compatible API（API Key 直连），未配置
// API Key 时回退到本机 pi / hermes / claude 命令行。只在 GUI 线程使用。
class AssistantService : public QObject
{
    Q_OBJECT

public:
    explicit AssistantService(QObject *parent = nullptr);

    bool busy() const { return m_process != nullptr || !m_reply.isNull(); }
    QString resolvedCommand() const;
    // 测试/诊断用：当前环境能识别到的 agent 命令；找不到返回空。
    static QString detectCommand();

    void run(const QString &prompt);
    void cancel();
    void setCommandOverride(const QString &command);
    QString commandOverride() const { return m_commandOverride; }
    // apiKey 为空表示走命令行 Agent。baseUrl 为空时默认 OpenAI 官方地址。
    void setProvider(const QString &apiKey, const QString &baseUrl, const QString &model);
    bool hasApiProvider() const { return !m_apiKey.isEmpty(); }
    QString apiBaseUrl() const { return m_baseUrl; }
    QString apiModel() const { return m_model; }

signals:
    void busyChanged();
    void resultReady(const QString &text);
    void failed(const QString &message);

private:
    void finishWithError(const QString &message);
    void cleanup();
    void runCli(const QString &prompt);
    void runApi(const QString &prompt);
    void finishApiReply();

    QProcess *m_process = nullptr;
    QPointer<QNetworkReply> m_reply;
    QNetworkAccessManager *m_nam = nullptr;
    QTimer m_timeout;
    QString m_commandOverride;
    QString m_apiKey;
    QString m_baseUrl;
    QString m_model;
};

} // namespace Dearline
