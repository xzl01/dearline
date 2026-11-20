#include "core/AssistantService.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>

namespace Dearline {

namespace {

QString cleanAgentOutput(QString text)
{
    // 去掉常见终端颜色/提示行；agent 的最终回答本身应只有正文。
    static const QRegularExpression ansi(QStringLiteral("\\x1B\\[[0-9;?]*[ -/]*[@-~]"));
    text.remove(ansi);
    text = text.trimmed();
    // 有的 agent 会包一层 Markdown 代码块。
    if (text.startsWith(QStringLiteral("```"))) {
        const int firstNewline = text.indexOf(QLatin1Char('\n'));
        if (firstNewline >= 0) {
            text = text.mid(firstNewline + 1);
            const int close = text.lastIndexOf(QStringLiteral("```"));
            if (close >= 0)
                text = text.left(close);
            text = text.trimmed();
        }
    }
    return text;
}

QString findAgentExecutable(const QString &name)
{
    const QString onPath = QStandardPaths::findExecutable(name);
    if (!onPath.isEmpty())
        return onPath;
    // 从 Finder/launchd 启动时 PATH 往往只有 /usr/bin:/bin，看不到
    // ~/.local/bin 或 Homebrew 安装的 agent。
    const QStringList dirs = {
        QDir::homePath() + QStringLiteral("/.local/bin"),
        QStringLiteral("/opt/homebrew/bin"),
        QStringLiteral("/usr/local/bin"),
    };
    for (const QString &dir : dirs) {
        const QFileInfo candidate(dir + QLatin1Char('/') + name);
        if (candidate.isFile() && candidate.isExecutable())
            return candidate.absoluteFilePath();
    }
    return {};
}

bool looksLikeAgentError(const QString &text)
{
    const QString trimmed = text.trimmed();
    static const QRegularExpression httpError(
        QStringLiteral("^HTTP\\s+[45]\\d\\d"), QRegularExpression::CaseInsensitiveOption);
    if (httpError.match(trimmed).hasMatch())
        return true;
    static const QRegularExpression firstLineError(
        QStringLiteral("^(error|exception|traceback|api error|auth error)\\b"),
        QRegularExpression::CaseInsensitiveOption);
    if (firstLineError.match(trimmed).hasMatch())
        return true;
    const QString lower = trimmed.toLower();
    return lower.contains(QStringLiteral("model is not supported"))
        || lower.contains(QStringLiteral("invalid api key"))
        || lower.contains(QStringLiteral("unauthorized"))
        || lower.contains(QStringLiteral("rate limit"));
}

QStringList splitTemplate(const QString &command)
{
    QStringList parts = QProcess::splitCommand(command);
    if (parts.isEmpty())
        parts << command;
    return parts;
}

} // namespace

AssistantService::AssistantService(QObject *parent)
    : QObject(parent)
{
    m_nam = new QNetworkAccessManager(this);
    m_timeout.setSingleShot(true);
    m_timeout.setInterval(120000);
    connect(&m_timeout, &QTimer::timeout, this, [this]() {
        if (m_process) {
            m_process->kill();
            finishWithError(QStringLiteral("Agent 响应超时（120 秒）"));
        }
    });
}

QString AssistantService::detectCommand()
{
    // Pi / Hermes / Claude 的一问一答模式。优先让用户用
    // DEARLINE_ASSISTANT_CMD 覆盖，其次按 PATH 自动识别。
    const QByteArray override = qgetenv("DEARLINE_ASSISTANT_CMD");
    if (!override.trimmed().isEmpty())
        return QString::fromUtf8(override).trimmed();

    const QString pi = findAgentExecutable(QStringLiteral("pi"));
    if (!pi.isEmpty())
        return QStringLiteral("\"%1\" --print --no-tools {prompt}").arg(pi);
    const QString hermes = findAgentExecutable(QStringLiteral("hermes"));
    if (!hermes.isEmpty())
        // 使用用户的模型/Provider 配置，只跳过项目规则注入；--safe-mode
        // 会连用户配置一起禁用，导致 "No LLM provider configured"。
        return QStringLiteral("\"%1\" -z {prompt} --ignore-rules").arg(hermes);
    const QString claude = findAgentExecutable(QStringLiteral("claude"));
    if (!claude.isEmpty())
        return QStringLiteral("\"%1\" -p {prompt}").arg(claude);
    return {};
}

QString AssistantService::resolvedCommand() const
{
    return m_commandOverride.isEmpty() ? detectCommand() : m_commandOverride;
}

void AssistantService::setCommandOverride(const QString &command)
{
    m_commandOverride = command.trimmed();
}

void AssistantService::setProvider(const QString &apiKey, const QString &baseUrl,
                                   const QString &model)
{
    m_apiKey = apiKey.trimmed();
    m_baseUrl = baseUrl.trimmed();
    m_model = model.trimmed();
}

void AssistantService::run(const QString &prompt)
{
    if (m_process || m_reply) {
        emit failed(QStringLiteral("AI 正在处理上一条请求"));
        return;
    }
    if (!m_apiKey.isEmpty()) {
        runApi(prompt);
        return;
    }
    runCli(prompt);
}

void AssistantService::runCli(const QString &prompt)
{
    if (m_process || m_reply) {
        emit failed(QStringLiteral("AI 正在处理上一条请求"));
        return;
    }
    const QString command = m_commandOverride.isEmpty() ? detectCommand() : m_commandOverride;
    if (command.isEmpty()) {
        emit failed(QStringLiteral("未找到可用的 Agent：可安装 pi/hermes/claude，"
                                   "或设置 DEARLINE_ASSISTANT_CMD（用 {prompt} 占位）"));
        return;
    }

    QStringList parts = splitTemplate(command);
    if (parts.isEmpty()) {
        emit failed(QStringLiteral("Agent 命令为空"));
        return;
    }
    const QString program = parts.takeFirst();
    QStringList args;
    bool replaced = false;
    for (const QString &arg : parts) {
        if (arg.contains(QStringLiteral("{prompt}"))) {
            QString value = arg;
            value.replace(QStringLiteral("{prompt}"), prompt);
            args << value;
            replaced = true;
        } else {
            args << arg;
        }
    }
    if (!replaced)
        args << prompt;

    m_process = new QProcess(this);
    m_process->setProgram(program);
    m_process->setArguments(args);
    // 不要把仓库/用户主目录当成 agent 工作区，避免注入项目规则；临时目录即可。
    m_process->setWorkingDirectory(QDir::tempPath());
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("NO_COLOR"), QStringLiteral("1"));
    m_process->setProcessEnvironment(env);

    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finishWithError(QStringLiteral("无法启动 Agent：%1").arg(detectCommand()));
    });
    connect(m_process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
            [this](int exitCode, QProcess::ExitStatus status) {
                if (!m_process)
                    return;
                const QByteArray out = m_process->readAllStandardOutput();
                const QByteArray err = m_process->readAllStandardError();
                if (status != QProcess::NormalExit || exitCode != 0) {
                    QString message = QString::fromUtf8(err).trimmed();
                    if (message.isEmpty())
                        message = QString::fromUtf8(out).trimmed();
                    if (message.isEmpty())
                        message = QStringLiteral("Agent 退出码 %1").arg(exitCode);
                    finishWithError(message.left(800));
                    return;
                }
                const QString text = cleanAgentOutput(QString::fromUtf8(out));
                if (text.isEmpty()) {
                    finishWithError(QStringLiteral("Agent 没有返回内容"));
                    return;
                }
                if (looksLikeAgentError(text)) {
                    finishWithError(text.left(800));
                    return;
                }
                cleanup();
                emit resultReady(text);
            });

    emit busyChanged();
    m_timeout.start();
    m_process->start();
}

void AssistantService::runApi(const QString &prompt)
{
    if (m_model.isEmpty()) {
        emit failed(QStringLiteral("请先在设置 → AI 助手中填写模型名称"));
        return;
    }
    QString base = m_baseUrl;
    if (base.isEmpty())
        base = QStringLiteral("https://api.openai.com/v1");
    while (base.endsWith(QLatin1Char('/')))
        base.chop(1);
    const QString endpoint = base.endsWith(QStringLiteral("/chat/completions"))
        ? base : base + QStringLiteral("/chat/completions");

    QJsonArray messages;
    messages.append(QJsonObject{{QStringLiteral("role"), QStringLiteral("user")},
                                {QStringLiteral("content"), prompt}});
    QJsonObject body{{QStringLiteral("model"), m_model},
                     {QStringLiteral("messages"), messages},
                     {QStringLiteral("temperature"), 0.3},
                     {QStringLiteral("stream"), false}};
    QNetworkRequest request{QUrl(endpoint)};
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Authorization", "Bearer " + m_apiKey.toUtf8());
    request.setTransferTimeout(120000);
    m_reply = m_nam->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(m_reply, &QNetworkReply::finished, this, &AssistantService::finishApiReply);
    emit busyChanged();
    m_timeout.start();
}

void AssistantService::finishApiReply()
{
    if (!m_reply)
        return;
    QNetworkReply *reply = m_reply;
    m_reply = nullptr;
    m_timeout.stop();
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray data = reply->readAll();
    const QJsonDocument document = QJsonDocument::fromJson(data);
    const QJsonObject object = document.object();
    if (reply->error() != QNetworkReply::NoError || status < 200 || status >= 300) {
        QString message = object.value(QStringLiteral("error")).toObject()
                              .value(QStringLiteral("message")).toString();
        if (message.isEmpty())
            message = QString::fromUtf8(data).trimmed();
        if (message.isEmpty())
            message = reply->errorString();
        reply->deleteLater();
        emit busyChanged();
        emit failed(QStringLiteral("AI API 请求失败（HTTP %1）：%2").arg(status).arg(message.left(600)));
        return;
    }
    QString text;
    const QJsonArray choices = object.value(QStringLiteral("choices")).toArray();
    if (!choices.isEmpty()) {
        const QJsonValue content = choices.first().toObject()
                                       .value(QStringLiteral("message")).toObject()
                                       .value(QStringLiteral("content"));
        if (content.isString()) {
            text = content.toString();
        } else if (content.isArray()) {
            for (const QJsonValue &part : content.toArray())
                text += part.toObject().value(QStringLiteral("text")).toString();
        }
    }
    reply->deleteLater();
    text = cleanAgentOutput(text);
    if (text.isEmpty()) {
        emit busyChanged();
        emit failed(QStringLiteral("AI API 没有返回正文"));
        return;
    }
    if (looksLikeAgentError(text)) {
        emit busyChanged();
        emit failed(text.left(800));
        return;
    }
    emit busyChanged();
    emit resultReady(text);
}

void AssistantService::cancel()
{
    if (!m_process && !m_reply)
        return;
    cleanup();
    emit failed(QStringLiteral("已取消"));
}

void AssistantService::cleanup()
{
    m_timeout.stop();
    if (m_process) {
        QProcess *process = m_process;
        m_process = nullptr;
        process->kill();
        process->deleteLater();
    }
    if (m_reply) {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    emit busyChanged();
}

void AssistantService::finishWithError(const QString &message)
{
    const QString text = message.trimmed();
    cleanup();
    emit failed(text.isEmpty() ? QStringLiteral("Agent 调用失败") : text);
}

} // namespace Dearline
