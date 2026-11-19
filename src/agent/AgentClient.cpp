#include "agent/AgentClient.h"
#include "agent/RuntimeInfo.h"

#include <QDeadlineTimer>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QFile>
#include <QProcessEnvironment>

namespace Dearline {

AgentClient::AgentClient(QObject *parent)
    : QObject(parent)
{
}

QString AgentClient::discoverSocket()
{
    const QString env = qEnvironmentVariable("DEARLINE_SOCKET");
    if (!env.isEmpty() && QFile::exists(env))
        return env;

    const QJsonObject info = readRuntimeInfo();
    const QString socket = info.value(QStringLiteral("socket")).toString();
    if (!socket.isEmpty() && QFile::exists(socket))
        return socket;

    return defaultSocketPath();
}

bool AgentClient::connectToServer(const QString &socketPath, QString *error)
{
    m_socketPath = socketPath;
    m_socket.connectToServer(socketPath);
    if (!m_socket.waitForConnected(2500)) {
        if (error)
            *error = QStringLiteral("无法连接 %1：%2（请先启动 dearline）")
                         .arg(socketPath, m_socket.errorString());
        return false;
    }
    return true;
}

bool AgentClient::isConnected() const
{
    return m_socket.state() == QLocalSocket::ConnectedState;
}

QJsonObject AgentClient::call(const QString &method, const QJsonObject &params,
                              QString *error, int timeoutMs)
{
    if (!isConnected()) {
        if (error)
            *error = QStringLiteral("尚未连接 agent 服务");
        return {};
    }
    const int id = m_nextId++;
    QJsonObject request;
    request.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    request.insert(QStringLiteral("id"), id);
    request.insert(QStringLiteral("method"), method);
    request.insert(QStringLiteral("params"), params);
    m_socket.write(QJsonDocument(request).toJson(QJsonDocument::Compact) + '\n');
    if (!m_socket.waitForBytesWritten(2000)) {
        if (error)
            *error = QStringLiteral("写入失败: %1").arg(m_socket.errorString());
        return {};
    }

    QDeadlineTimer deadline(timeoutMs);
    while (!deadline.hasExpired()) {
        if (m_socket.bytesAvailable() == 0) {
            const int remaining = int(qMax<qint64>(0, deadline.remainingTime()));
            if (!m_socket.waitForReadyRead(remaining) && m_socket.bytesAvailable() == 0
                && m_socket.state() != QLocalSocket::ConnectedState) {
                if (error)
                    *error = QStringLiteral("连接已断开");
                return {};
            }
        }
        m_buffer += m_socket.readAll();
        int newline = m_buffer.indexOf('\n');
        while (newline >= 0) {
            const QByteArray line = m_buffer.left(newline).trimmed();
            m_buffer.remove(0, newline + 1);
            newline = m_buffer.indexOf('\n');
            if (line.isEmpty())
                continue;
            const QJsonDocument doc = QJsonDocument::fromJson(line);
            if (!doc.isObject())
                continue;
            const QJsonObject obj = doc.object();
            if (!obj.contains(QStringLiteral("id")))
                continue; // notification
            if (obj.value(QStringLiteral("id")).toInt() != id)
                continue;
            if (obj.contains(QStringLiteral("error"))) {
                const QJsonObject err = obj.value(QStringLiteral("error")).toObject();
                if (error)
                    *error = err.value(QStringLiteral("message")).toString();
                return {};
            }
            return obj.value(QStringLiteral("result")).toObject();
        }
    }
    if (error)
        *error = QStringLiteral("请求超时: %1").arg(method);
    return {};
}

} // namespace Dearline
