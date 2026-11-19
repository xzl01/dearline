#pragma once

#include <QHash>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QObject>
#include <QSet>

class QQuickWindow;

namespace Dearline {

class MailStore;
class AppController;

class AgentServer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int clientCount READ clientCount NOTIFY clientCountChanged)
    Q_PROPERTY(QString socketPath READ socketPath CONSTANT)
public:
    AgentServer(MailStore *store, AppController *app, QObject *parent = nullptr);

    bool listen(const QString &socketPath, QString *error = nullptr);
    void setWindow(QQuickWindow *window) { m_window = window; }
    QString socketPath() const { return m_socketPath; }
    int clientCount() const { return int(m_clients.size()); }

    QJsonObject capabilities() const;
    QJsonObject dispatch(const QString &method, const QJsonObject &params,
                         int *errorCode = nullptr, QString *errorMessage = nullptr);

signals:
    void clientCountChanged();
    void clientConnected(const QString &peer);
    void callLogged(const QString &method, bool ok);

private slots:
    void onNewConnection();
    void onReadyRead(QLocalSocket *socket);
    void onDisconnected(QLocalSocket *socket);

private:
    void sendResponse(QLocalSocket *socket, const QJsonValue &id, const QJsonValue &result);
    void sendError(QLocalSocket *socket, const QJsonValue &id, int code, const QString &message);
    void broadcast(const QJsonObject &notification);
    QStringList idsParam(const QJsonObject &params) const;

    MailStore *m_store = nullptr;
    AppController *m_app = nullptr;
    QQuickWindow *m_window = nullptr;
    QLocalServer *m_server = nullptr;
    QString m_socketPath;
    QSet<QLocalSocket *> m_clients;
    QSet<QLocalSocket *> m_subscribers;
    QHash<QLocalSocket *, QByteArray> m_buffers;
};

} // namespace Dearline
