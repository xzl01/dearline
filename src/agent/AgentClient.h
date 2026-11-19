#pragma once

#include <QJsonObject>
#include <QLocalSocket>
#include <QObject>

namespace Dearline {

class AgentClient : public QObject
{
    Q_OBJECT
public:
    explicit AgentClient(QObject *parent = nullptr);

    static QString discoverSocket();

    bool connectToServer(const QString &socketPath, QString *error = nullptr);
    bool isConnected() const;
    QString socketPath() const { return m_socketPath; }

    QJsonObject call(const QString &method, const QJsonObject &params = {},
                     QString *error = nullptr, int timeoutMs = 8000);

private:
    QLocalSocket m_socket;
    QByteArray m_buffer;
    QString m_socketPath;
    int m_nextId = 1;
};

} // namespace Dearline
