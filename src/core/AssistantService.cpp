#include "core/AssistantService.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>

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

void AssistantService::run(const QString &prompt)
{
    if (m_process) {
        emit failed(QStringLiteral("Agent 正在处理上一条请求"));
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

void AssistantService::cancel()
{
    if (!m_process)
        return;
    m_process->kill();
    cleanup();
    emit failed(QStringLiteral("已取消"));
}

void AssistantService::cleanup()
{
    m_timeout.stop();
    if (m_process) {
        QProcess *process = m_process;
        m_process = nullptr;
        process->deleteLater();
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
