#include "agent/AgentServer.h"

#include "agent/RuntimeInfo.h"
#include "core/AppController.h"
#include "core/MailStore.h"
#include "core/MimeParser.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QTimer>
#include <QDebug>
#include <QQuickWindow>
#include <QImage>
#include <QDir>
#include <QFileInfo>

namespace Dearline {

namespace {

QJsonObject arg(const QString &type, const QString &description, bool required = false,
                const QJsonValue &def = QJsonValue())
{
    QJsonObject o;
    o.insert(QStringLiteral("type"), type);
    o.insert(QStringLiteral("description"), description);
    if (required)
        o.insert(QStringLiteral("required"), true);
    if (!def.isUndefined())
        o.insert(QStringLiteral("default"), def);
    return o;
}

QJsonObject method(const QString &name, const QString &summary, QJsonObject args = {},
                   const QJsonObject &example = {})
{
    QJsonObject o;
    o.insert(QStringLiteral("name"), name);
    o.insert(QStringLiteral("summary"), summary);
    o.insert(QStringLiteral("args"), args);
    if (!example.isEmpty())
        o.insert(QStringLiteral("example"), example);
    return o;
}

QStringList stringListFrom(const QJsonValue &value)
{
    QStringList out;
    if (value.isArray()) {
        for (const QJsonValue &v : value.toArray()) {
            const QString s = v.toString().trimmed();
            if (!s.isEmpty())
                out << s;
        }
    } else if (value.isString()) {
        QString s = value.toString();
        s.replace(QLatin1Char(';'), QLatin1Char(','));
        for (const QString &part : s.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
            const QString t = part.trimmed();
            if (!t.isEmpty())
                out << t;
        }
    }
    return out;
}

QJsonObject toJson(const QVariantMap &map)
{
    return QJsonObject::fromVariantMap(map);
}

QList<Attachment> attachmentsFromJson(const QJsonValue &value)
{
    QList<Attachment> out;
    const QJsonArray array = value.toArray();
    for (const QJsonValue &entry : array) {
        Attachment a;
        if (entry.isString()) {
            const QString path = entry.toString();
            const QFileInfo info(path);
            a.localPath = path;
            a.name = info.fileName();
            a.size = info.exists() ? info.size() : 0;
            a.mime = QStringLiteral("application/octet-stream");
        } else {
            const QJsonObject obj = entry.toObject();
            a.name = obj.value(QStringLiteral("name")).toString();
            a.mime = obj.value(QStringLiteral("mime")).toString();
            a.size = static_cast<qint64>(obj.value(QStringLiteral("size")).toDouble());
            a.localPath = obj.value(QStringLiteral("path")).toString();
            if (a.name.isEmpty() && !a.localPath.isEmpty())
                a.name = QFileInfo(a.localPath).fileName();
        }
        if (!a.name.isEmpty())
            out << a;
    }
    return out;
}

} // namespace

AgentServer::AgentServer(MailStore *store, AppController *app, QObject *parent)
    : QObject(parent)
    , m_store(store)
    , m_app(app)
{
    connect(m_store, &MailStore::activity, this, [this](const QVariantMap &entry) {
        QJsonObject notification;
        notification.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
        notification.insert(QStringLiteral("method"), QStringLiteral("activity"));
        notification.insert(QStringLiteral("params"), toJson(entry));
        broadcast(notification);
    });
}

bool AgentServer::listen(const QString &socketPath, QString *error)
{
    m_socketPath = socketPath;
    // 先探测端点是否仍在服务：另一个实例（哪怕是不同数据目录）占用的
    // socket 不能直接删掉，否则 CLI/MCP 会连到错误的邮箱。
    QLocalSocket probe;
    probe.connectToServer(socketPath);
    if (probe.waitForConnected(300)) {
        probe.disconnectFromServer();
        if (error)
            *error = QStringLiteral("另一个 Dearline 实例正在使用 agent socket: %1").arg(socketPath);
        m_socketPath.clear();
        return false;
    }
    QFile::remove(socketPath);
    QLocalServer::removeServer(socketPath);

    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    if (!m_server->listen(socketPath)) {
        if (error)
            *error = m_server->errorString();
        return false;
    }
    connect(m_server, &QLocalServer::newConnection, this, &AgentServer::onNewConnection);

    QJsonObject info;
    info.insert(QStringLiteral("app"), QStringLiteral("dearline"));
    info.insert(QStringLiteral("version"), QCoreApplication::applicationVersion());
    info.insert(QStringLiteral("apiVersion"), 1);
    info.insert(QStringLiteral("pid"), QCoreApplication::applicationPid());
    info.insert(QStringLiteral("socket"), socketPath);
    info.insert(QStringLiteral("dataDir"), m_store->dataDir());
    info.insert(QStringLiteral("startedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    writeRuntimeInfo(info);
    return true;
}

void AgentServer::onNewConnection()
{
    while (QLocalSocket *socket = m_server->nextPendingConnection()) {
        m_clients.insert(socket);
        m_buffers.insert(socket, QByteArray());
        connect(socket, &QLocalSocket::readyRead, this, [this, socket]() { onReadyRead(socket); });
        connect(socket, &QLocalSocket::disconnected, this, [this, socket]() { onDisconnected(socket); });
        emit clientConnected(QStringLiteral("local"));
        emit clientCountChanged();
        m_app->setAgentClients(clientCount());
    }
}

void AgentServer::onDisconnected(QLocalSocket *socket)
{
    m_clients.remove(socket);
    m_subscribers.remove(socket);
    m_buffers.remove(socket);
    socket->deleteLater();
    emit clientCountChanged();
    m_app->setAgentClients(clientCount());
}

void AgentServer::onReadyRead(QLocalSocket *socket)
{
    QByteArray &buffer = m_buffers[socket];
    buffer.append(socket->readAll());
    int newline = buffer.indexOf('\n');
    while (newline >= 0) {
        const QByteArray line = buffer.left(newline).trimmed();
        buffer.remove(0, newline + 1);
        newline = buffer.indexOf('\n');
        if (line.isEmpty())
            continue;

        QJsonParseError parseError{};
        const QJsonDocument doc = QJsonDocument::fromJson(line, &parseError);
        if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
            sendError(socket, QJsonValue(), -32700, QStringLiteral("JSON 解析失败: %1").arg(parseError.errorString()));
            continue;
        }
        const QJsonObject request = doc.object();
        const QJsonValue id = request.value(QStringLiteral("id"));
        const QString methodName = request.value(QStringLiteral("method")).toString();
        const QJsonObject params = request.value(QStringLiteral("params")).toObject();

        if (methodName.isEmpty()) {
            sendError(socket, id, -32600, QStringLiteral("缺少 method 字段"));
            continue;
        }
        if (methodName == QStringLiteral("events.subscribe")
            || methodName == QStringLiteral("activity.subscribe")) {
            m_subscribers.insert(socket);
            sendResponse(socket, id, QJsonObject{{QStringLiteral("subscribed"), true}});
            continue;
        }

        int code = 0;
        QString message;
        const QJsonObject result = dispatch(methodName, params, &code, &message);
        if (code != 0) {
            sendError(socket, id, code, message);
            emit callLogged(methodName, false);
        } else {
            sendResponse(socket, id, result);
            emit callLogged(methodName, true);
        }
    }
}

void AgentServer::sendResponse(QLocalSocket *socket, const QJsonValue &id, const QJsonValue &result)
{
    QJsonObject response;
    response.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    response.insert(QStringLiteral("id"), id);
    response.insert(QStringLiteral("result"), result);
    socket->write(QJsonDocument(response).toJson(QJsonDocument::Compact) + '\n');
    socket->flush();
}

void AgentServer::sendError(QLocalSocket *socket, const QJsonValue &id, int code, const QString &message)
{
    QJsonObject error;
    error.insert(QStringLiteral("code"), code);
    error.insert(QStringLiteral("message"), message);
    QJsonObject response;
    response.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
    response.insert(QStringLiteral("id"), id);
    response.insert(QStringLiteral("error"), error);
    socket->write(QJsonDocument(response).toJson(QJsonDocument::Compact) + '\n');
    socket->flush();
}

void AgentServer::broadcast(const QJsonObject &notification)
{
    const QByteArray payload = QJsonDocument(notification).toJson(QJsonDocument::Compact) + '\n';
    for (QLocalSocket *socket : std::as_const(m_subscribers)) {
        if (socket->state() == QLocalSocket::ConnectedState) {
            socket->write(payload);
            socket->flush();
        }
    }
}

QStringList AgentServer::idsParam(const QJsonObject &params) const
{
    QStringList ids = stringListFrom(params.value(QStringLiteral("ids")));
    if (ids.isEmpty())
        ids = stringListFrom(params.value(QStringLiteral("id")));
    return ids;
}

QJsonObject AgentServer::capabilities() const
{
    QJsonArray methods;
    methods.append(method(QStringLiteral("system.ping"), QStringLiteral("健康检查"),
                          {}, QJsonObject{{QStringLiteral("noop"), true}}));
    methods.append(method(QStringLiteral("system.capabilities"),
                          QStringLiteral("列出接口、参数与示例，建议作为 agent 的第一步调用"), {}));
    methods.append(method(QStringLiteral("folder.list"), QStringLiteral("列出文件夹和标签及其未读/总数")));
    methods.append(method(QStringLiteral("mail.list"),
                          QStringLiteral("按文件夹、未读、关键词列出邮件（不含正文）"),
                          QJsonObject{
                              {QStringLiteral("folder"), arg(QStringLiteral("string"), QStringLiteral("inbox|starred|drafts|sent|archive|trash|spam|label:project|label:subscription|all"), false, QStringLiteral("inbox"))},
                              {QStringLiteral("unread"), arg(QStringLiteral("bool"), QStringLiteral("只看未读"), false, false)},
                              {QStringLiteral("query"), arg(QStringLiteral("string"), QStringLiteral("关键词，匹配主题/正文/发件人"))},
                              {QStringLiteral("limit"), arg(QStringLiteral("int"), QStringLiteral("返回上限"), false, 50)},
                              {QStringLiteral("offset"), arg(QStringLiteral("int"), QStringLiteral("跳过条数"), false, 0)},
                              {QStringLiteral("account"), arg(QStringLiteral("string"), QStringLiteral("账户 id，默认当前账户"))},
                          },
                          QJsonObject{{QStringLiteral("folder"), QStringLiteral("inbox")}, {QStringLiteral("unread"), true}}));
    methods.append(method(QStringLiteral("mail.get"), QStringLiteral("读取单封邮件（含正文与附件元数据）"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("邮件 id"), true)}}));
    methods.append(method(QStringLiteral("mail.thread"), QStringLiteral("读取同一会话的全部邮件"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("会话中任意一封邮件 id"), true)}}));
    methods.append(method(QStringLiteral("mail.source"), QStringLiteral("读取原始邮件（头信息 + 正文）"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("邮件 id"), true)}}));
    methods.append(method(QStringLiteral("mail.export"), QStringLiteral("导出为 .eml 文件"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("邮件 id"), true)},
                                      {QStringLiteral("path"), arg(QStringLiteral("string"), QStringLiteral("目标路径"), true)}}));
    methods.append(method(QStringLiteral("mail.search"), QStringLiteral("全局搜索邮件"),
                          QJsonObject{{QStringLiteral("query"), arg(QStringLiteral("string"), QStringLiteral("关键词"), true)},
                                      {QStringLiteral("limit"), arg(QStringLiteral("int"), QStringLiteral("返回上限"), false, 20)},
                                      {QStringLiteral("account"), arg(QStringLiteral("string"), QStringLiteral("账户 id，默认当前账户"))}}));
    methods.append(method(QStringLiteral("mail.send"), QStringLiteral("发送邮件（写入已发送）"),
                          QJsonObject{{QStringLiteral("to"), arg(QStringLiteral("string[]|string"), QStringLiteral("收件人"), true)},
                                      {QStringLiteral("subject"), arg(QStringLiteral("string"), QStringLiteral("主题"), true)},
                                      {QStringLiteral("body"), arg(QStringLiteral("string"), QStringLiteral("正文（纯文本）"), true)},
                                      {QStringLiteral("attachments"), arg(QStringLiteral("array"), QStringLiteral("附件：[{name,mime,size,path}] 或文件路径数组"))},
                                      {QStringLiteral("html"), arg(QStringLiteral("bool"), QStringLiteral("以 multipart/alternative 同时发送 HTML 版本"), false)},
                                      {QStringLiteral("cc"), arg(QStringLiteral("string[]|string"), QStringLiteral("抄送人，可省略"))}}));
    methods.append(method(QStringLiteral("mail.retrySend"), QStringLiteral("重新发送失败或待发的邮件（id 省略则全部）"),
                           QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("邮件 id，可省略"))}}));
    methods.append(method(QStringLiteral("mail.reply"), QStringLiteral("回复邮件"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("原邮件 id"), true)},
                                      {QStringLiteral("body"), arg(QStringLiteral("string"), QStringLiteral("回复正文"), true)},
                                      {QStringLiteral("all"), arg(QStringLiteral("bool"), QStringLiteral("回复全部"), false, false)},
                                      {QStringLiteral("list"), arg(QStringLiteral("bool"), QStringLiteral("回复列表（用 List-Post / Reply-To）"), false, false)}}));
    methods.append(method(QStringLiteral("mail.forward"), QStringLiteral("转发邮件"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("原邮件 id"), true)},
                                      {QStringLiteral("to"), arg(QStringLiteral("string[]|string"), QStringLiteral("收件人"), true)},
                                      {QStringLiteral("body"), arg(QStringLiteral("string"), QStringLiteral("附加正文"), false, QString())}}));
    methods.append(method(QStringLiteral("mail.archive"), QStringLiteral("归档邮件"),
                          QJsonObject{{QStringLiteral("ids"), arg(QStringLiteral("string[]"), QStringLiteral("邮件 id 列表"), true)}}));
    methods.append(method(QStringLiteral("mail.trash"), QStringLiteral("移入回收站"),
                          QJsonObject{{QStringLiteral("ids"), arg(QStringLiteral("string[]"), QStringLiteral("邮件 id 列表"), true)}}));
    methods.append(method(QStringLiteral("mail.emptyTrash"),
                          QStringLiteral("清空回收站（当前账户，可 undo）")));
    methods.append(method(QStringLiteral("mail.delete"), QStringLiteral("永久删除邮件"),
                          QJsonObject{{QStringLiteral("ids"), arg(QStringLiteral("string[]"), QStringLiteral("邮件 id 列表"), true)}}));
    methods.append(method(QStringLiteral("mail.move"), QStringLiteral("移动邮件到文件夹"),
                          QJsonObject{{QStringLiteral("ids"), arg(QStringLiteral("string[]"), QStringLiteral("邮件 id 列表"), true)},
                                      {QStringLiteral("folder"), arg(QStringLiteral("string"), QStringLiteral("inbox|drafts|sent|archive|trash|spam"), true)}}));
    methods.append(method(QStringLiteral("mail.star"), QStringLiteral("加/取消星标"),
                          QJsonObject{{QStringLiteral("ids"), arg(QStringLiteral("string[]"), QStringLiteral("邮件 id 列表"), true)},
                                      {QStringLiteral("starred"), arg(QStringLiteral("bool"), QStringLiteral("true 加星 / false 取消"), false, true)}}));
    methods.append(method(QStringLiteral("mail.markRead"), QStringLiteral("标记已读/未读（有 IMAP 账户时回写服务器）"),
                          QJsonObject{{QStringLiteral("ids"), arg(QStringLiteral("string[]"), QStringLiteral("邮件 id 列表"), true)},
                                      {QStringLiteral("read"), arg(QStringLiteral("bool"), QStringLiteral("true 已读 / false 未读"), false, true)}}));
    methods.append(method(QStringLiteral("mail.label"), QStringLiteral("增删标签（内置或自定义标签）"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("邮件 id"), true)},
                                      {QStringLiteral("label"), arg(QStringLiteral("string"), QStringLiteral("标签 id，如 project 或 l-xxxx"), true)},
                                      {QStringLiteral("add"), arg(QStringLiteral("bool"), QStringLiteral("true 添加 / false 移除"), false, true)}}));
    methods.append(method(QStringLiteral("label.list"), QStringLiteral("列出全部标签及使用数量")));
    methods.append(method(QStringLiteral("label.create"), QStringLiteral("新建标签"),
                          QJsonObject{{QStringLiteral("name"), arg(QStringLiteral("string"), QStringLiteral("标签名称"), true)}}));
    methods.append(method(QStringLiteral("label.delete"), QStringLiteral("删除标签（同时从邮件移除）"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("标签 id"), true)}}));
    methods.append(method(QStringLiteral("account.list"), QStringLiteral("列出邮箱账户、当前账户与计数")));
    methods.append(method(QStringLiteral("account.create"), QStringLiteral("新建本地邮箱账户"),
                          QJsonObject{{QStringLiteral("name"), arg(QStringLiteral("string"), QStringLiteral("账户名称"), true)},
                                      {QStringLiteral("email"), arg(QStringLiteral("string"), QStringLiteral("邮箱地址"), true)},
                                      {QStringLiteral("color"), arg(QStringLiteral("string"), QStringLiteral("颜色，如 #1552E8"))},
                                      {QStringLiteral("switch"), arg(QStringLiteral("bool"), QStringLiteral("创建后切换过去"), false, false)}}));
    methods.append(method(QStringLiteral("account.update"), QStringLiteral("修改账户名称/邮箱/颜色/CalDAV 配置"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("账户 id"), true)},
                                      {QStringLiteral("name"), arg(QStringLiteral("string"), QStringLiteral("账户名称"))},
                                      {QStringLiteral("email"), arg(QStringLiteral("string"), QStringLiteral("邮箱地址"))},
                                      {QStringLiteral("color"), arg(QStringLiteral("string"), QStringLiteral("颜色"))},
                                      {QStringLiteral("syncUrl"), arg(QStringLiteral("string"), QStringLiteral("CalDAV 根地址"))},
                                      {QStringLiteral("syncUser"), arg(QStringLiteral("string"), QStringLiteral("CalDAV 用户名"))},
                                      {QStringLiteral("syncPassword"), arg(QStringLiteral("string"), QStringLiteral("CalDAV 密码/令牌"))},
                                      {QStringLiteral("syncCalendar"), arg(QStringLiteral("string"), QStringLiteral("CalDAV 日历 id"))},
                                      {QStringLiteral("syncEnabled"), arg(QStringLiteral("bool"), QStringLiteral("启用任务同步"))},
                                      {QStringLiteral("imapHost"), arg(QStringLiteral("string"), QStringLiteral("IMAP 服务器"))},
                                      {QStringLiteral("imapPort"), arg(QStringLiteral("int"), QStringLiteral("IMAP 端口"))},
                                      {QStringLiteral("imapSecurity"), arg(QStringLiteral("string"), QStringLiteral("ssl|starttls|none"))},
                                      {QStringLiteral("imapFolder"), arg(QStringLiteral("string"), QStringLiteral("收件箱文件夹，默认 INBOX"))},
                                      {QStringLiteral("smtpHost"), arg(QStringLiteral("string"), QStringLiteral("SMTP 服务器"))},
                                      {QStringLiteral("smtpPort"), arg(QStringLiteral("int"), QStringLiteral("SMTP 端口"))},
                                      {QStringLiteral("smtpSecurity"), arg(QStringLiteral("string"), QStringLiteral("ssl|starttls|none"))},
                                      {QStringLiteral("username"), arg(QStringLiteral("string"), QStringLiteral("IMAP/SMTP 用户名"))},
                                      {QStringLiteral("password"), arg(QStringLiteral("string"), QStringLiteral("密码/应用令牌"))},
                                      {QStringLiteral("mailSyncEnabled"), arg(QStringLiteral("bool"), QStringLiteral("启用 IMAP 收信/SMTP 发信"))}}));
    methods.append(method(QStringLiteral("account.delete"), QStringLiteral("删除空账户（仍有邮件或待办时拒绝）"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("账户 id"), true)}}));
    methods.append(method(QStringLiteral("account.switch"), QStringLiteral("切换当前账户"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("账户 id"), true)}}));
    methods.append(method(QStringLiteral("account.sync"), QStringLiteral("同步账户的 CalDAV 待办"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("账户 id"), true)}}));
    methods.append(method(QStringLiteral("account.mailSyncAll"), QStringLiteral("按顺序把全部启用 IMAP 的账户收一遍")));
    methods.append(method(QStringLiteral("account.mailSync"), QStringLiteral("通过 IMAP 拉取账户收件箱"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("账户 id"), true)}}));
    methods.append(method(QStringLiteral("todo.list"), QStringLiteral("列出待办"),
                          QJsonObject{{QStringLiteral("account"), arg(QStringLiteral("string"), QStringLiteral("账户 id，默认当前账户"))},
                                      {QStringLiteral("completed"), arg(QStringLiteral("bool"), QStringLiteral("true 只看已完成 / false 只看未完成，省略为全部"))}}));
    methods.append(method(QStringLiteral("todo.get"), QStringLiteral("读取单个待办"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("待办 id"), true)}}));
    methods.append(method(QStringLiteral("todo.create"), QStringLiteral("新建待办（可关联邮件）"),
                          QJsonObject{{QStringLiteral("title"), arg(QStringLiteral("string"), QStringLiteral("标题"), true)},
                                      {QStringLiteral("due"), arg(QStringLiteral("string"), QStringLiteral("截止时间 ISO8601，可省略"))},
                                      {QStringLiteral("notes"), arg(QStringLiteral("string"), QStringLiteral("备注"))},
                                      {QStringLiteral("mailId"), arg(QStringLiteral("string"), QStringLiteral("关联邮件 id"))},
                                      {QStringLiteral("priority"), arg(QStringLiteral("int"), QStringLiteral("0 低 / 1 中 / 2 高"), false, 1)},
                                      {QStringLiteral("account"), arg(QStringLiteral("string"), QStringLiteral("账户 id，默认当前账户"))}}));
    methods.append(method(QStringLiteral("todo.update"), QStringLiteral("修改待办字段"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("待办 id"), true)},
                                      {QStringLiteral("title"), arg(QStringLiteral("string"), QStringLiteral("标题"))},
                                      {QStringLiteral("due"), arg(QStringLiteral("string"), QStringLiteral("截止时间 ISO8601，空字符串清除"))},
                                      {QStringLiteral("notes"), arg(QStringLiteral("string"), QStringLiteral("备注"))},
                                      {QStringLiteral("priority"), arg(QStringLiteral("int"), QStringLiteral("0/1/2"))},
                                      {QStringLiteral("completed"), arg(QStringLiteral("bool"), QStringLiteral("完成状态"))},
                                      {QStringLiteral("mailId"), arg(QStringLiteral("string"), QStringLiteral("关联邮件 id，空字符串解除"))},
                                      {QStringLiteral("account"), arg(QStringLiteral("string"), QStringLiteral("移动到账户"))}}));
    methods.append(method(QStringLiteral("todo.complete"), QStringLiteral("完成 / 重新打开待办"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("待办 id"), true)},
                                      {QStringLiteral("completed"), arg(QStringLiteral("bool"), QStringLiteral("true 完成 / false 重新打开"), false, true)}}));
    methods.append(method(QStringLiteral("todo.delete"), QStringLiteral("删除待办"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("待办 id"), true)}}));
    methods.append(method(QStringLiteral("draft.save"), QStringLiteral("保存草稿（新建或更新）"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("已有草稿 id，可省略"))},
                                      {QStringLiteral("to"), arg(QStringLiteral("string[]|string"), QStringLiteral("收件人"))},
                                      {QStringLiteral("subject"), arg(QStringLiteral("string"), QStringLiteral("主题"))},
                                      {QStringLiteral("body"), arg(QStringLiteral("string"), QStringLiteral("正文"))},
                                      {QStringLiteral("attachments"), arg(QStringLiteral("array"), QStringLiteral("附件元数据"))},
                                      {QStringLiteral("html"), arg(QStringLiteral("bool"), QStringLiteral("草稿按 HTML 格式保存"), false)},
                                      {QStringLiteral("cc"), arg(QStringLiteral("string[]|string"), QStringLiteral("抄送人"))}}));
    methods.append(method(QStringLiteral("settings.get"), QStringLiteral("读取签名、会话视图、排序与自动收信设置")));
    methods.append(method(QStringLiteral("settings.set"), QStringLiteral("修改签名 / 会话视图 / 排序 / 自动收信"),
                          QJsonObject{{QStringLiteral("signature"), arg(QStringLiteral("string"), QStringLiteral("新签名"))},
                                      {QStringLiteral("threaded"), arg(QStringLiteral("bool"), QStringLiteral("按会话分组"))},
                                      {QStringLiteral("sort"), arg(QStringLiteral("int"), QStringLiteral("0 日期新→旧 / 1 日期旧→新 / 2 发件人 / 3 主题"))},
                                       {QStringLiteral("autoSync"), arg(QStringLiteral("bool"), QStringLiteral("每 5 分钟自动收信"))},
                                       {QStringLiteral("richText"), arg(QStringLiteral("bool"), QStringLiteral("阅读区用 HTML 排版显示"))},
                                       {QStringLiteral("monospace"), arg(QStringLiteral("bool"), QStringLiteral("阅读区用等宽字体"))},
                                       {QStringLiteral("noWrap"), arg(QStringLiteral("bool"), QStringLiteral("阅读区不自动换行"))},
                                       {QStringLiteral("syncLimit"), arg(QStringLiteral("int"), QStringLiteral("每次收信拉取数量（10–500，默认 30）"))},
                                       {QStringLiteral("assistantCommand"), arg(QStringLiteral("string"), QStringLiteral("AI 助手外部 Agent 命令模板，{prompt} 占位；空串恢复自动探测"))},
                                       {QStringLiteral("aiApiKey"), arg(QStringLiteral("string"), QStringLiteral("OpenAI-compatible API Key；留空保持现有值"))},
                                       {QStringLiteral("aiBaseUrl"), arg(QStringLiteral("string"), QStringLiteral("API Base URL，可空，默认 OpenAI 官方地址"))},
                                       {QStringLiteral("aiModel"), arg(QStringLiteral("string"), QStringLiteral("API 模型名"))}}));
    methods.append(method(QStringLiteral("ui.state"), QStringLiteral("读取当前界面状态（文件夹、选中邮件、打开的面板）")));
    methods.append(method(QStringLiteral("ui.select"), QStringLiteral("在界面中选中并展示某封邮件"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("邮件 id"), true)}}));
    methods.append(method(QStringLiteral("ui.folder"), QStringLiteral("切换界面当前文件夹"),
                          QJsonObject{{QStringLiteral("folder"), arg(QStringLiteral("string"), QStringLiteral("文件夹 id"), true)}}));
    methods.append(method(QStringLiteral("ui.search"), QStringLiteral("在界面中执行搜索"),
                          QJsonObject{{QStringLiteral("query"), arg(QStringLiteral("string"), QStringLiteral("关键词"), true)}}));
    methods.append(method(QStringLiteral("ui.view"), QStringLiteral("切换界面会话分组与排序"),
                          QJsonObject{{QStringLiteral("threaded"), arg(QStringLiteral("bool"), QStringLiteral("按会话分组"))},
                                      {QStringLiteral("sort"), arg(QStringLiteral("int"), QStringLiteral("排序模式"))}}));
    methods.append(method(QStringLiteral("ui.attachCompose"), QStringLiteral("给当前写邮件窗口添加附件"),
                          QJsonObject{{QStringLiteral("path"), arg(QStringLiteral("string"), QStringLiteral("本地文件路径"), true)}}));
    methods.append(method(QStringLiteral("ui.openDraft"), QStringLiteral("在写邮件窗口中打开草稿"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("草稿 id"), true)}}));
    methods.append(method(QStringLiteral("ui.compose"), QStringLiteral("打开写邮件窗口并预填内容"),
                          QJsonObject{{QStringLiteral("to"), arg(QStringLiteral("string[]|string"), QStringLiteral("收件人"))},
                                      {QStringLiteral("subject"), arg(QStringLiteral("string"), QStringLiteral("主题"))},
                                      {QStringLiteral("body"), arg(QStringLiteral("string"), QStringLiteral("正文"))}}));
    methods.append(method(QStringLiteral("ui.toast"), QStringLiteral("在界面中显示一条提示"),
                          QJsonObject{{QStringLiteral("text"), arg(QStringLiteral("string"), QStringLiteral("提示内容"), true)}}));
    methods.append(method(QStringLiteral("ui.screenshot"), QStringLiteral("截取当前窗口（agent 可用来自查界面）"),
                          QJsonObject{{QStringLiteral("path"), arg(QStringLiteral("string"), QStringLiteral("保存路径，省略则写到运行时目录"))}}));
    methods.append(method(QStringLiteral("ui.sendCompose"), QStringLiteral("发送当前写邮件窗口中预填的邮件")));
    methods.append(method(QStringLiteral("ui.dismiss"), QStringLiteral("关闭所有浮层（写邮件、设置、Agent 面板）")));
    methods.append(method(QStringLiteral("ui.agentPanel"), QStringLiteral("打开或关闭 Agent 活动面板"),
                          QJsonObject{{QStringLiteral("open"), arg(QStringLiteral("bool"), QStringLiteral("true 打开"), false, true)}}));
    methods.append(method(QStringLiteral("ui.labels"), QStringLiteral("打开或关闭标签面板"),
                          QJsonObject{{QStringLiteral("open"), arg(QStringLiteral("bool"), QStringLiteral("true 打开"), false, true)}}));
    methods.append(method(QStringLiteral("ui.settings"), QStringLiteral("打开或关闭设置面板"),
                          QJsonObject{{QStringLiteral("open"), arg(QStringLiteral("bool"), QStringLiteral("true 打开"), false, true)}}));
    methods.append(method(QStringLiteral("ui.todo"), QStringLiteral("打开或关闭待办视图"),
                          QJsonObject{{QStringLiteral("open"), arg(QStringLiteral("bool"), QStringLiteral("true 打开"), false, true)}}));
    methods.append(method(QStringLiteral("ui.convertToTodo"), QStringLiteral("把当前选中邮件转为待办")));
    methods.append(method(QStringLiteral("assistant.draftReply"), QStringLiteral("调用本机 Agent 为当前邮件起草回信（异步）"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("邮件 id，省略则用当前选中"))}}));
    methods.append(method(QStringLiteral("assistant.translate"), QStringLiteral("调用本机 Agent 翻译当前邮件（异步）"),
                          QJsonObject{{QStringLiteral("id"), arg(QStringLiteral("string"), QStringLiteral("邮件 id，省略则用当前选中"))}}));
    methods.append(method(QStringLiteral("assistant.result"), QStringLiteral("读取 AI 助手当前状态与结果")));
    methods.append(method(QStringLiteral("assistant.apply"), QStringLiteral("把当前 AI 草稿写入回信 / 复制译文")));
    methods.append(method(QStringLiteral("assistant.close"), QStringLiteral("关闭 AI 助手结果窗口")));
    methods.append(method(QStringLiteral("activity.list"), QStringLiteral("读取操作历史（含 agent 与用户操作）"),
                          QJsonObject{{QStringLiteral("limit"), arg(QStringLiteral("int"), QStringLiteral("返回上限"), false, 50)}}));
    methods.append(method(QStringLiteral("activity.subscribe"), QStringLiteral("订阅操作事件（JSON-RPC 通知）")));
    methods.append(method(QStringLiteral("undo"), QStringLiteral("撤销最近一次修改类操作")));

    QJsonObject out;
    out.insert(QStringLiteral("app"), QStringLiteral("见信 Dearline"));
    out.insert(QStringLiteral("version"), QCoreApplication::applicationVersion());
    out.insert(QStringLiteral("build"), QStringLiteral(DEARLINE_BUILD_STAMP));
    out.insert(QStringLiteral("apiVersion"), 1);
    out.insert(QStringLiteral("protocol"), QStringLiteral("jsonrpc-2.0 / newline-delimited"));
    out.insert(QStringLiteral("socket"), m_socketPath);
    out.insert(QStringLiteral("cli"), QStringLiteral("dearline-cli <command> --json"));
    out.insert(QStringLiteral("agentGuide"),
               QStringLiteral("先调用 account.list 与 folder.list/mail.list 了解邮箱；读取单封用 mail.get；待办用 todo.list/todo.create；修改后可用 activity.list 观察，undo 撤销最近一次修改。Agent 的修改会实时出现在界面并附带撤销提示。"));
    out.insert(QStringLiteral("methods"), methods);
    return out;
}

QJsonObject AgentServer::dispatch(const QString &methodName, const QJsonObject &params,
                                  int *errorCode, QString *errorMessage)
{
    auto fail = [&](int code, const QString &message) {
        if (errorCode)
            *errorCode = code;
        if (errorMessage)
            *errorMessage = message;
        return QJsonObject();
    };
    auto ok = [&](const QJsonObject &result) {
        if (errorCode)
            *errorCode = 0;
        return result;
    };

    if (methodName == QStringLiteral("system.ping")) {
        return ok(QJsonObject{{QStringLiteral("pong"), true},
                              {QStringLiteral("time"), QDateTime::currentDateTime().toString(Qt::ISODate)}});
    }
    if (methodName == QStringLiteral("system.capabilities"))
        return ok(capabilities());
    if (methodName == QStringLiteral("folder.list")) {
        QJsonArray folders;
        for (const QVariant &v : m_store->folderList())
            folders.append(QJsonObject::fromVariantMap(v.toMap()));
        return ok(QJsonObject{{QStringLiteral("folders"), folders},
                              {QStringLiteral("inboxUnread"), m_store->inboxUnread()}});
    }
    if (methodName == QStringLiteral("mail.list")) {
        const QString folder = params.value(QStringLiteral("folder")).toString(QStringLiteral("inbox"));
        const bool unread = params.value(QStringLiteral("unread")).toBool(false);
        const QString query = params.value(QStringLiteral("query")).toString();
        const int limit = params.value(QStringLiteral("limit")).toInt(50);
        const int offset = params.value(QStringLiteral("offset")).toInt(0);
        const QString accountId = params.value(QStringLiteral("account")).toString();
        QJsonArray mails;
        int count = 0;
        for (const QVariant &v : m_store->list(folder, unread, query, limit, offset, accountId)) {
            mails.append(QJsonObject::fromVariantMap(v.toMap()));
            ++count;
        }
        return ok(QJsonObject{{QStringLiteral("mails"), mails},
                              {QStringLiteral("count"), count},
                              {QStringLiteral("folder"), folder},
                              {QStringLiteral("account"), accountId.isEmpty() ? m_store->currentAccountId() : accountId}});
    }
    if (methodName == QStringLiteral("mail.search")) {
        const QString query = params.value(QStringLiteral("query")).toString();
        if (query.trimmed().isEmpty())
            return fail(-32602, QStringLiteral("query 不能为空"));
        const int limit = params.value(QStringLiteral("limit")).toInt(20);
        const QString accountId = params.value(QStringLiteral("account")).toString();
        QJsonArray mails;
        for (const QVariant &v : m_store->searchMails(query, limit, accountId))
            mails.append(QJsonObject::fromVariantMap(v.toMap()));
        return ok(QJsonObject{{QStringLiteral("mails"), mails}, {QStringLiteral("query"), query}});
    }
    if (methodName == QStringLiteral("mail.get")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        if (id.isEmpty())
            return fail(-32602, QStringLiteral("id 不能为空"));
        const QVariantMap mail = m_store->mail(id);
        if (mail.isEmpty())
            return fail(404, QStringLiteral("找不到邮件: %1").arg(id));
        return ok(QJsonObject{{QStringLiteral("mail"), QJsonObject::fromVariantMap(mail)}});
    }
    if (methodName == QStringLiteral("mail.thread")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        if (!m_store->contains(id))
            return fail(404, QStringLiteral("找不到邮件: %1").arg(id));
        QJsonArray messages;
        for (const QVariant &v : m_store->threadMails(id))
            messages.append(QJsonObject::fromVariantMap(v.toMap()));
        return ok(QJsonObject{{QStringLiteral("mails"), messages}});
    }
    if (methodName == QStringLiteral("mail.source")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        if (!m_store->contains(id))
            return fail(404, QStringLiteral("找不到邮件: %1").arg(id));
        return ok(QJsonObject{{QStringLiteral("source"), m_store->source(id)}});
    }
    if (methodName == QStringLiteral("mail.export")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        const QString path = params.value(QStringLiteral("path")).toString();
        if (id.isEmpty() || path.isEmpty())
            return fail(-32602, QStringLiteral("id 与 path 不能为空"));
        QString error;
        if (!m_store->exportEml(id, path, &error))
            return fail(404, error);
        return ok(QJsonObject{{QStringLiteral("path"), path}});
    }
    if (methodName == QStringLiteral("mail.send")) {
        const QStringList to = stringListFrom(params.value(QStringLiteral("to")));
        const QString subject = params.value(QStringLiteral("subject")).toString();
        const QString body = params.value(QStringLiteral("body")).toString();
        const bool html = params.value(QStringLiteral("html")).toBool(false);
        const QString htmlBody = html ? MimeParser::textToHtml(body) : QString();
        const QStringList cc = stringListFrom(params.value(QStringLiteral("cc")));
        QString error;
        const QString id = m_store->send(to, subject, body,
                                         attachmentsFromJson(params.value(QStringLiteral("attachments"))),
                                         QStringLiteral("agent"), &error, htmlBody, cc);
        if (id.isEmpty())
            return fail(-32602, error);
        return ok(QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("mail"), QJsonObject::fromVariantMap(m_store->mail(id))}});
    }
    if (methodName == QStringLiteral("mail.reply")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        const QString body = params.value(QStringLiteral("body")).toString();
        const bool all = params.value(QStringLiteral("all")).toBool(false);
        const bool toList = params.value(QStringLiteral("list")).toBool(false);
        if (!m_store->contains(id))
            return fail(404, QStringLiteral("找不到邮件: %1").arg(id));
        QString error;
        const QString replyId = m_store->reply(id, body, all, QStringLiteral("agent"), &error, toList);
        if (replyId.isEmpty())
            return fail(-32602, error);
        return ok(QJsonObject{{QStringLiteral("id"), replyId}});
    }
    if (methodName == QStringLiteral("mail.forward")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        const QStringList to = stringListFrom(params.value(QStringLiteral("to")));
        const QString body = params.value(QStringLiteral("body")).toString();
        if (!m_store->contains(id))
            return fail(404, QStringLiteral("找不到邮件: %1").arg(id));
        QString error;
        const QString fwdId = m_store->forward(id, to, body, QStringLiteral("agent"), &error);
        if (fwdId.isEmpty())
            return fail(-32602, error);
        return ok(QJsonObject{{QStringLiteral("id"), fwdId}});
    }
    if (methodName == QStringLiteral("mail.archive")) {
        const QStringList ids = idsParam(params);
        if (ids.isEmpty())
            return fail(-32602, QStringLiteral("ids 不能为空"));
        const bool changed = m_store->archive(ids, QStringLiteral("agent"));
        return ok(QJsonObject{{QStringLiteral("changed"), changed}, {QStringLiteral("count"), ids.size()}});
    }
    if (methodName == QStringLiteral("mail.trash")) {
        const QStringList ids = idsParam(params);
        if (ids.isEmpty())
            return fail(-32602, QStringLiteral("ids 不能为空"));
        const bool changed = m_store->trash(ids, QStringLiteral("agent"));
        return ok(QJsonObject{{QStringLiteral("changed"), changed}});
    }
    if (methodName == QStringLiteral("mail.delete")) {
        const QStringList ids = idsParam(params);
        if (ids.isEmpty())
            return fail(-32602, QStringLiteral("ids 不能为空"));
        const bool changed = m_store->deleteForever(ids, QStringLiteral("agent"));
        return ok(QJsonObject{{QStringLiteral("changed"), changed}});
    }
    if (methodName == QStringLiteral("mail.emptyTrash")) {
        const int count = m_store->emptyTrash(QStringLiteral("agent"));
        return ok(QJsonObject{{QStringLiteral("deleted"), count}});
    }
    if (methodName == QStringLiteral("mail.move")) {
        const QStringList ids = idsParam(params);
        const QString folder = params.value(QStringLiteral("folder")).toString();
        if (ids.isEmpty() || folder.isEmpty())
            return fail(-32602, QStringLiteral("ids 与 folder 不能为空"));
        const bool changed = m_store->move(ids, folder, QStringLiteral("agent"));
        return ok(QJsonObject{{QStringLiteral("changed"), changed}});
    }
    if (methodName == QStringLiteral("mail.star")) {
        const QStringList ids = idsParam(params);
        const bool starred = params.value(QStringLiteral("starred")).toBool(true);
        if (ids.isEmpty())
            return fail(-32602, QStringLiteral("ids 不能为空"));
        const bool changed = m_store->star(ids, starred, QStringLiteral("agent"));
        // 和界面一样把星标回写到 IMAP。
        if (changed && m_app) {
            for (const QString &id : ids)
                m_app->pushStarState(id);
        }
        return ok(QJsonObject{{QStringLiteral("changed"), changed}, {QStringLiteral("starred"), starred}});
    }
    if (methodName == QStringLiteral("mail.retrySend")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        const int requeued = m_store->retryOutbox(id);
        return ok(QJsonObject{{QStringLiteral("requeued"), requeued}});
    }
    if (methodName == QStringLiteral("mail.markRead")) {
        const QStringList ids = idsParam(params);
        const bool read = params.value(QStringLiteral("read")).toBool(true);
        if (ids.isEmpty())
            return fail(-32602, QStringLiteral("ids 不能为空"));
        const bool changed = m_store->markRead(ids, read, QStringLiteral("agent"));
        // 和界面里点开邮件一样，把已读/未读回写到 IMAP 服务器。
        if (changed && m_app)
            m_app->pushReadStates(ids);
        return ok(QJsonObject{{QStringLiteral("changed"), changed}});
    }
    if (methodName == QStringLiteral("mail.label")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        const QString label = params.value(QStringLiteral("label")).toString();
        const bool add = params.value(QStringLiteral("add")).toBool(true);
        if (id.isEmpty() || label.isEmpty())
            return fail(-32602, QStringLiteral("id 与 label 不能为空"));
        if (!m_store->contains(id))
            return fail(404, QStringLiteral("找不到邮件: %1").arg(id));
        if (!m_store->hasLabel(label))
            return fail(404, QStringLiteral("找不到标签: %1").arg(label));
        const bool changed = m_store->setLabel(id, label, add, QStringLiteral("agent"));
        return ok(QJsonObject{{QStringLiteral("changed"), changed}});
    }
    if (methodName == QStringLiteral("label.list")) {
        QJsonArray labels;
        for (const QVariant &v : m_store->labels())
            labels.append(QJsonObject::fromVariantMap(v.toMap()));
        return ok(QJsonObject{{QStringLiteral("labels"), labels}});
    }
    if (methodName == QStringLiteral("label.create")) {
        const QString name = params.value(QStringLiteral("name")).toString();
        if (name.trimmed().isEmpty())
            return fail(-32602, QStringLiteral("name 不能为空"));
        const QString id = m_store->createLabel(name, QStringLiteral("agent"));
        if (id.isEmpty())
            return fail(409, QStringLiteral("标签已存在"));
        return ok(QJsonObject{{QStringLiteral("id"), id}, {QStringLiteral("name"), name.trimmed()}});
    }
    if (methodName == QStringLiteral("label.delete")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        if (id.isEmpty())
            return fail(-32602, QStringLiteral("id 不能为空"));
        if (!m_store->deleteLabel(id, QStringLiteral("agent")))
            return fail(404, QStringLiteral("找不到标签: %1").arg(id));
        return ok(QJsonObject{{QStringLiteral("deleted"), id}});
    }

    if (methodName == QStringLiteral("account.list")) {
        QJsonArray accounts;
        for (const QVariant &v : m_store->accountList())
            accounts.append(QJsonObject::fromVariantMap(v.toMap()));
        return ok(QJsonObject{{QStringLiteral("accounts"), accounts},
                              {QStringLiteral("current"), m_store->currentAccountId()}});
    }
    if (methodName == QStringLiteral("account.create")) {
        const QString name = params.value(QStringLiteral("name")).toString();
        const QString email = params.value(QStringLiteral("email")).toString();
        const QString color = params.value(QStringLiteral("color")).toString();
        QString error;
        const QString id = m_store->createAccount(name, email, color, &error);
        if (id.isEmpty())
            return fail(-32602, error);
        if (params.value(QStringLiteral("switch")).toBool(false))
            m_app->setCurrentAccount(id);
        return ok(QJsonObject{{QStringLiteral("id"), id},
                              {QStringLiteral("account"), QJsonObject::fromVariantMap(m_store->account(id))}});
    }
    if (methodName == QStringLiteral("account.update")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        if (id.isEmpty())
            return fail(-32602, QStringLiteral("id 不能为空"));
        QVariantMap fields;
        for (const QString &key : {QStringLiteral("name"), QStringLiteral("email"),
                                   QStringLiteral("color"), QStringLiteral("syncUrl"),
                                   QStringLiteral("syncUser"), QStringLiteral("syncPassword"),
                                   QStringLiteral("syncCalendar"), QStringLiteral("imapHost"),
                                   QStringLiteral("imapSecurity"), QStringLiteral("imapFolder"),
                                   QStringLiteral("smtpHost"), QStringLiteral("smtpSecurity"),
                                   QStringLiteral("username"), QStringLiteral("password")}) {
            if (params.contains(key))
                fields.insert(key, params.value(key).toString());
        }
        if (params.contains(QStringLiteral("syncEnabled")))
            fields.insert(QStringLiteral("syncEnabled"), params.value(QStringLiteral("syncEnabled")).toBool());
        if (params.contains(QStringLiteral("mailSyncEnabled")))
            fields.insert(QStringLiteral("mailSyncEnabled"), params.value(QStringLiteral("mailSyncEnabled")).toBool());
        if (params.contains(QStringLiteral("imapPort")))
            fields.insert(QStringLiteral("imapPort"), params.value(QStringLiteral("imapPort")).toInt());
        if (params.contains(QStringLiteral("smtpPort")))
            fields.insert(QStringLiteral("smtpPort"), params.value(QStringLiteral("smtpPort")).toInt());
        QString error;
        if (!m_store->updateAccount(id, fields, &error))
            return fail(404, error);
        return ok(QJsonObject{{QStringLiteral("account"), QJsonObject::fromVariantMap(m_store->account(id))}});
    }
    if (methodName == QStringLiteral("account.delete")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        if (id.isEmpty())
            return fail(-32602, QStringLiteral("id 不能为空"));
        QString error;
        if (!m_store->deleteAccount(id, &error))
            return fail(409, error);
        return ok(QJsonObject{{QStringLiteral("deleted"), id},
                              {QStringLiteral("current"), m_store->currentAccountId()}});
    }
    if (methodName == QStringLiteral("account.switch")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        if (!m_app->setCurrentAccount(id))
            return fail(404, QStringLiteral("找不到账户: %1").arg(id));
        return ok(QJsonObject{{QStringLiteral("current"), m_store->currentAccountId()}});
    }
    if (methodName == QStringLiteral("account.sync")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        if (id.isEmpty())
            return fail(-32602, QStringLiteral("id 不能为空"));
        if (m_store->account(id).isEmpty())
            return fail(404, QStringLiteral("找不到账户: %1").arg(id));
        m_app->syncAccount(id);
        return ok(QJsonObject{{QStringLiteral("account"), id},
                              {QStringLiteral("syncing"), m_app->syncing()}});
    }
    if (methodName == QStringLiteral("account.mailSyncAll")) {
        m_app->syncAllMailAccounts();
        return ok(QJsonObject{{QStringLiteral("syncing"), m_app->mailSyncing()}});
    }
    if (methodName == QStringLiteral("account.mailSync")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        if (id.isEmpty())
            return fail(-32602, QStringLiteral("id 不能为空"));
        if (m_store->account(id).isEmpty())
            return fail(404, QStringLiteral("找不到账户: %1").arg(id));
        m_app->syncMailAccount(id);
        return ok(QJsonObject{{QStringLiteral("account"), id},
                              {QStringLiteral("syncing"), m_app->mailSyncing()}});
    }
    if (methodName == QStringLiteral("todo.list")) {
        const QString accountId = params.value(QStringLiteral("account")).toString();
        const QVariantList all = m_store->taskList(accountId);
        const bool filterCompleted = params.contains(QStringLiteral("completed"));
        const bool completed = params.value(QStringLiteral("completed")).toBool();
        QJsonArray tasks;
        for (const QVariant &v : all) {
            const QVariantMap t = v.toMap();
            if (filterCompleted && t.value(QStringLiteral("completed")).toBool() != completed)
                continue;
            tasks.append(QJsonObject::fromVariantMap(t));
        }
        return ok(QJsonObject{{QStringLiteral("tasks"), tasks},
                              {QStringLiteral("count"), tasks.size()},
                              {QStringLiteral("open"), m_store->openTaskCount(accountId)},
                              {QStringLiteral("account"), accountId.isEmpty() ? m_store->currentAccountId() : accountId}});
    }
    if (methodName == QStringLiteral("todo.get")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        const QVariantMap t = m_store->task(id);
        if (t.isEmpty())
            return fail(404, QStringLiteral("找不到待办: %1").arg(id));
        return ok(QJsonObject{{QStringLiteral("task"), QJsonObject::fromVariantMap(t)}});
    }
    if (methodName == QStringLiteral("todo.create")) {
        const QString title = params.value(QStringLiteral("title")).toString();
        const QString dueText = params.value(QStringLiteral("due")).toString();
        QDateTime due;
        if (!dueText.isEmpty()) {
            due = QDateTime::fromString(dueText, Qt::ISODate);
            if (!due.isValid())
                return fail(-32602, QStringLiteral("due 不是有效的 ISO8601 时间"));
            due = due.toLocalTime();
        }
        QString error;
        const QString id = m_store->createTask(
            title, due, params.value(QStringLiteral("notes")).toString(),
            params.value(QStringLiteral("mailId")).toString(),
            params.value(QStringLiteral("priority")).toInt(1),
            params.value(QStringLiteral("account")).toString(),
            QStringLiteral("agent"), &error);
        if (id.isEmpty())
            return fail(-32602, error);
        return ok(QJsonObject{{QStringLiteral("id"), id},
                              {QStringLiteral("task"), QJsonObject::fromVariantMap(m_store->task(id))}});
    }
    if (methodName == QStringLiteral("todo.update")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        if (m_store->task(id).isEmpty())
            return fail(404, QStringLiteral("找不到待办: %1").arg(id));
        QVariantMap fields;
        for (const QString &key : {QStringLiteral("title"), QStringLiteral("notes")}) {
            if (params.contains(key))
                fields.insert(key, params.value(key).toString());
        }
        if (params.contains(QStringLiteral("due"))) {
            const QString text = params.value(QStringLiteral("due")).toString();
            if (text.isEmpty()) {
                fields.insert(QStringLiteral("due"), QDateTime());
            } else {
                QDateTime due = QDateTime::fromString(text, Qt::ISODate);
                if (!due.isValid())
                    return fail(-32602, QStringLiteral("due 不是有效的 ISO8601 时间"));
                fields.insert(QStringLiteral("due"), due.toLocalTime());
            }
        }
        if (params.contains(QStringLiteral("priority")))
            fields.insert(QStringLiteral("priority"), params.value(QStringLiteral("priority")).toInt());
        if (params.contains(QStringLiteral("completed")))
            fields.insert(QStringLiteral("completed"), params.value(QStringLiteral("completed")).toBool());
        if (params.contains(QStringLiteral("mailId")))
            fields.insert(QStringLiteral("mailId"), params.value(QStringLiteral("mailId")).toString());
        if (params.contains(QStringLiteral("account")))
            fields.insert(QStringLiteral("accountId"), params.value(QStringLiteral("account")).toString());
        QString error;
        if (!m_store->updateTask(id, fields, QStringLiteral("agent"), &error))
            return fail(400, error);
        return ok(QJsonObject{{QStringLiteral("task"), QJsonObject::fromVariantMap(m_store->task(id))}});
    }
    if (methodName == QStringLiteral("todo.complete")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        if (m_store->task(id).isEmpty())
            return fail(404, QStringLiteral("找不到待办: %1").arg(id));
        const bool completed = params.value(QStringLiteral("completed")).toBool(true);
        const bool changed = m_store->completeTask(id, completed, QStringLiteral("agent"));
        return ok(QJsonObject{{QStringLiteral("changed"), changed},
                              {QStringLiteral("completed"), completed},
                              {QStringLiteral("task"), QJsonObject::fromVariantMap(m_store->task(id))}});
    }
    if (methodName == QStringLiteral("todo.delete")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        if (m_store->task(id).isEmpty())
            return fail(404, QStringLiteral("找不到待办: %1").arg(id));
        m_store->deleteTask(id, QStringLiteral("agent"));
        return ok(QJsonObject{{QStringLiteral("deleted"), id}});
    }

    if (methodName == QStringLiteral("draft.save")) {
        const QString draftId = params.value(QStringLiteral("id")).toString();
        const QStringList to = stringListFrom(params.value(QStringLiteral("to")));
        const QString subject = params.value(QStringLiteral("subject")).toString();
        const QString body = params.value(QStringLiteral("body")).toString();
        const bool html = params.value(QStringLiteral("html")).toBool(false);
        const QString htmlBody = html ? MimeParser::textToHtml(body) : QString();
        const QStringList cc = stringListFrom(params.value(QStringLiteral("cc")));
        const QString id = m_store->saveDraft(draftId, to, subject, body,
                                              attachmentsFromJson(params.value(QStringLiteral("attachments"))),
                                              QStringLiteral("agent"), htmlBody, cc);
        if (id.isEmpty())
            return fail(-32602, QStringLiteral("保存草稿失败：数据库写入失败"));
        return ok(QJsonObject{{QStringLiteral("id"), id}});
    }
    if (methodName == QStringLiteral("settings.get")) {
        QJsonArray labels;
        for (const QVariant &v : m_store->labels())
            labels.append(QJsonObject::fromVariantMap(v.toMap()));
        return ok(QJsonObject{{QStringLiteral("signature"), m_store->signature()},
                              {QStringLiteral("threaded"), m_store->threaded()},
                              {QStringLiteral("sort"), m_store->sortMode()},
                              {QStringLiteral("autoSync"), m_app->mailAutoSync()},
                              {QStringLiteral("richText"), m_app->mailRichText()},
                              {QStringLiteral("monospace"), m_app->mailMonospace()},
                              {QStringLiteral("noWrap"), m_app->mailNoWrap()},
                              {QStringLiteral("syncLimit"), m_app->syncLimit()},
                              {QStringLiteral("assistantCommand"), m_app->assistantCommand()},
                              {QStringLiteral("aiBaseUrl"), m_app->aiBaseUrl()},
                              {QStringLiteral("aiModel"), m_app->aiModel()},
                              {QStringLiteral("aiApiKeyConfigured"), m_app->aiApiKeyConfigured()},
                              {QStringLiteral("labels"), labels}});
    }
    if (methodName == QStringLiteral("settings.set")) {
        if (params.contains(QStringLiteral("signature")))
            m_store->setSignature(params.value(QStringLiteral("signature")).toString());
        if (params.contains(QStringLiteral("threaded")) || params.contains(QStringLiteral("sort"))) {
            m_store->setView(params.contains(QStringLiteral("threaded"))
                                 ? params.value(QStringLiteral("threaded")).toBool()
                                 : m_store->threaded(),
                             params.contains(QStringLiteral("sort"))
                                 ? params.value(QStringLiteral("sort")).toInt()
                                 : m_store->sortMode());
        }
        if (params.contains(QStringLiteral("richText")))
            m_app->setMailRichText(params.value(QStringLiteral("richText")).toBool());
        if (params.contains(QStringLiteral("monospace")))
            m_app->setMailMonospace(params.value(QStringLiteral("monospace")).toBool());
        if (params.contains(QStringLiteral("noWrap")))
            m_app->setMailNoWrap(params.value(QStringLiteral("noWrap")).toBool());
        if (params.contains(QStringLiteral("syncLimit")))
            m_app->setSyncLimit(params.value(QStringLiteral("syncLimit")).toInt());
        if (params.contains(QStringLiteral("autoSync")))
            m_app->setMailAutoSync(params.value(QStringLiteral("autoSync")).toBool());
        if (params.contains(QStringLiteral("assistantCommand")))
            m_app->setAssistantCommand(params.value(QStringLiteral("assistantCommand")).toString());
        if (params.contains(QStringLiteral("aiApiKey"))
            || params.contains(QStringLiteral("aiBaseUrl"))
            || params.contains(QStringLiteral("aiModel"))) {
            m_app->setAiProvider(params.value(QStringLiteral("aiApiKey")).toString(),
                                 params.value(QStringLiteral("aiBaseUrl")).toString(),
                                 params.value(QStringLiteral("aiModel")).toString());
        }
        return ok(QJsonObject{{QStringLiteral("signature"), m_store->signature()},
                              {QStringLiteral("threaded"), m_store->threaded()},
                              {QStringLiteral("sort"), m_store->sortMode()},
                              {QStringLiteral("autoSync"), m_app->mailAutoSync()},
                              {QStringLiteral("richText"), m_app->mailRichText()},
                              {QStringLiteral("monospace"), m_app->mailMonospace()},
                              {QStringLiteral("noWrap"), m_app->mailNoWrap()},
                              {QStringLiteral("syncLimit"), m_app->syncLimit()},
                              {QStringLiteral("assistantCommand"), m_app->assistantCommand()},
                              {QStringLiteral("aiBaseUrl"), m_app->aiBaseUrl()},
                              {QStringLiteral("aiModel"), m_app->aiModel()},
                              {QStringLiteral("aiApiKeyConfigured"), m_app->aiApiKeyConfigured()}});
    }
    if (methodName == QStringLiteral("ui.state")) {
        QJsonObject selected;
        if (!m_app->selectedId().isEmpty())
            selected = QJsonObject::fromVariantMap(m_app->selectedMail());
        QJsonArray folders;
        for (const QVariant &v : m_store->folderList())
            folders.append(QJsonObject::fromVariantMap(v.toMap()));
        return ok(QJsonObject{
            {QStringLiteral("folder"), m_app->folder()},
            {QStringLiteral("title"), m_app->listTitle()},
            {QStringLiteral("unreadOnly"), m_app->unreadOnly()},
            {QStringLiteral("query"), m_app->query()},
            {QStringLiteral("selectedId"), m_app->selectedId()},
            {QStringLiteral("selected"), selected},
            {QStringLiteral("threadMails"), QJsonArray::fromVariantList(m_app->threadMails())},
            {QStringLiteral("threaded"), m_store->threaded()},
            {QStringLiteral("sort"), m_store->sortMode()},
            {QStringLiteral("composeOpen"), m_app->composeVisible()},
            {QStringLiteral("agentPanelOpen"), m_app->agentPanelVisible()},
            {QStringLiteral("todoOpen"), m_app->todoVisible()},
            {QStringLiteral("currentAccount"), m_store->currentAccountId()},
            {QStringLiteral("accounts"), QJsonArray::fromVariantList(m_store->accountList())},
            {QStringLiteral("mailSyncing"), m_app->mailSyncing()},
            {QStringLiteral("mailAutoSync"), m_app->mailAutoSync()},
            {QStringLiteral("mailRichText"), m_app->mailRichText()},
            {QStringLiteral("mailMonospace"), m_app->mailMonospace()},
            {QStringLiteral("mailNoWrap"), m_app->mailNoWrap()},
            {QStringLiteral("syncLimit"), m_app->syncLimit()},
            {QStringLiteral("failedSends"), m_store->failedOutboxCount()},
            {QStringLiteral("mailSyncError"), m_app->mailSyncError()},
            {QStringLiteral("smtpSending"), m_app->smtpSending()},
            {QStringLiteral("pendingOutbox"), int(m_store->pendingOutbox().size())},
            {QStringLiteral("folders"), folders},
        });
    }
    if (methodName == QStringLiteral("ui.select")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        if (!m_app->selectMailByAgent(id))
            return fail(404, QStringLiteral("找不到邮件: %1").arg(id));
        return ok(QJsonObject{{QStringLiteral("selected"), id}});
    }
    if (methodName == QStringLiteral("ui.folder")) {
        const QString folder = params.value(QStringLiteral("folder")).toString();
        if (folder.isEmpty())
            return fail(-32602, QStringLiteral("folder 不能为空"));
        m_app->setFolder(folder);
        return ok(QJsonObject{{QStringLiteral("folder"), m_app->folder()}});
    }
    if (methodName == QStringLiteral("ui.search")) {
        const QString query = params.value(QStringLiteral("query")).toString();
        m_app->setQuery(query);
        return ok(QJsonObject{{QStringLiteral("query"), query}});
    }
    if (methodName == QStringLiteral("ui.view")) {
        m_store->setView(params.contains(QStringLiteral("threaded"))
                             ? params.value(QStringLiteral("threaded")).toBool()
                             : m_store->threaded(),
                         params.contains(QStringLiteral("sort"))
                             ? params.value(QStringLiteral("sort")).toInt()
                             : m_store->sortMode());
        return ok(QJsonObject{{QStringLiteral("threaded"), m_store->threaded()},
                              {QStringLiteral("sort"), m_store->sortMode()}});
    }
    if (methodName == QStringLiteral("ui.attachCompose")) {
        const QString path = params.value(QStringLiteral("path")).toString();
        if (path.isEmpty())
            return fail(-32602, QStringLiteral("path 不能为空"));
        m_app->addComposeAttachment(path);
        return ok(QJsonObject{{QStringLiteral("attached"), path}});
    }
    if (methodName == QStringLiteral("ui.openDraft")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        if (!m_store->contains(id))
            return fail(404, QStringLiteral("找不到草稿: %1").arg(id));
        if (m_store->mail(id).value(QStringLiteral("folder")).toString()
            != QStringLiteral("drafts")) {
            return fail(-32602, QStringLiteral("只能编辑草稿箱里的邮件"));
        }
        m_app->openDraft(id);
        return ok(QJsonObject{{QStringLiteral("composeOpen"), true},
                              {QStringLiteral("draftId"), id}});
    }
    if (methodName == QStringLiteral("ui.compose")) {
        const QStringList to = stringListFrom(params.value(QStringLiteral("to")));
        m_app->openComposeWith(to.join(QStringLiteral(", ")),
                               params.value(QStringLiteral("subject")).toString(),
                               params.value(QStringLiteral("body")).toString());
        return ok(QJsonObject{{QStringLiteral("composeOpen"), true}});
    }
    if (methodName == QStringLiteral("ui.toast")) {
        m_app->showToast(params.value(QStringLiteral("text")).toString(), false);
        return ok(QJsonObject{{QStringLiteral("shown"), true}});
    }
    if (methodName == QStringLiteral("ui.sendCompose")) {
        if (!m_app->sendOpenCompose(QStringLiteral("agent")))
            return fail(409, QStringLiteral("没有打开的写邮件窗口"));
        return ok(QJsonObject{{QStringLiteral("sent"), true}});
    }
    if (methodName == QStringLiteral("ui.dismiss")) {
        m_app->dismissOverlays();
        return ok(QJsonObject{{QStringLiteral("dismissed"), true}});
    }
    if (methodName == QStringLiteral("ui.agentPanel")) {
        m_app->setAgentPanelVisible(params.value(QStringLiteral("open")).toBool(true));
        return ok(QJsonObject{{QStringLiteral("agentPanelOpen"), m_app->agentPanelVisible()}});
    }
    if (methodName == QStringLiteral("ui.labels")) {
        if (params.value(QStringLiteral("open")).toBool(true))
            m_app->openLabels();
        else
            m_app->closeLabels();
        return ok(QJsonObject{{QStringLiteral("labelsVisible"), m_app->labelsVisible()}});
    }
    if (methodName == QStringLiteral("ui.settings")) {
        m_app->setSettingsVisible(params.value(QStringLiteral("open")).toBool(true));
        return ok(QJsonObject{{QStringLiteral("settingsVisible"), m_app->settingsVisible()}});
    }
    if (methodName == QStringLiteral("ui.todo")) {
        if (params.value(QStringLiteral("open")).toBool(true))
            m_app->openTodo();
        else
            m_app->closeTodo();
        return ok(QJsonObject{{QStringLiteral("todoOpen"), m_app->todoVisible()}});
    }
    if (methodName == QStringLiteral("ui.convertToTodo")) {
        const QString id = m_app->convertSelectedToTask();
        if (id.isEmpty())
            return fail(409, QStringLiteral("没有选中邮件"));
        return ok(QJsonObject{{QStringLiteral("id"), id},
                              {QStringLiteral("task"), QJsonObject::fromVariantMap(m_store->task(id))}});
    }
    if (methodName == QStringLiteral("assistant.draftReply")
        || methodName == QStringLiteral("assistant.translate")) {
        const QString id = params.value(QStringLiteral("id")).toString();
        if (!id.isEmpty() && !m_app->selectMailByAgent(id))
            return fail(404, QStringLiteral("邮件不存在"));
        if (!m_app->hasSelection())
            return fail(409, QStringLiteral("没有选中邮件"));
        if (methodName == QStringLiteral("assistant.draftReply"))
            m_app->startAiDraftReply();
        else
            m_app->startAiTranslation();
        return ok(QJsonObject{{QStringLiteral("accepted"), true},
                              {QStringLiteral("action"),
                               methodName == QStringLiteral("assistant.draftReply")
                                   ? QStringLiteral("draft") : QStringLiteral("translation")}});
    }
    if (methodName == QStringLiteral("assistant.result")) {
        return ok(QJsonObject{{QStringLiteral("visible"), m_app->aiVisible()},
                              {QStringLiteral("busy"), m_app->aiBusy()},
                              {QStringLiteral("title"), m_app->aiTitle()},
                              {QStringLiteral("status"), m_app->aiStatus()},
                              {QStringLiteral("result"), m_app->aiResult()},
                              {QStringLiteral("action"), m_app->aiAction()},
                              {QStringLiteral("command"), m_app->aiCommand()}});
    }
    if (methodName == QStringLiteral("assistant.apply")) {
        m_app->applyAiResult();
        return ok(QJsonObject{{QStringLiteral("applied"), true}});
    }
    if (methodName == QStringLiteral("assistant.close")) {
        m_app->closeAiResult();
        return ok(QJsonObject{{QStringLiteral("closed"), true}});
    }
    if (methodName == QStringLiteral("ui.screenshot")) {
        if (!m_window)
            return fail(503, QStringLiteral("界面尚未就绪"));
        QString path = params.value(QStringLiteral("path")).toString();
        if (path.isEmpty())
            path = runtimeDir() + QStringLiteral("/screenshot.png");
        const QImage image = m_window->grabWindow();
        if (image.isNull())
            return fail(500, QStringLiteral("截图失败"));
        if (!image.save(path))
            return fail(500, QStringLiteral("无法保存截图: %1").arg(path));
        return ok(QJsonObject{{QStringLiteral("path"), path},
                              {QStringLiteral("width"), image.width()},
                              {QStringLiteral("height"), image.height()}});
    }
    if (methodName == QStringLiteral("activity.list")) {
        const int limit = params.value(QStringLiteral("limit")).toInt(50);
        QJsonArray items;
        int n = 0;
        for (const QVariant &v : m_store->activities()) {
            if (n++ >= limit)
                break;
            items.append(QJsonObject::fromVariantMap(v.toMap()));
        }
        return ok(QJsonObject{{QStringLiteral("activities"), items}});
    }
    if (methodName == QStringLiteral("undo")) {
        QString label;
        if (!m_store->undoLast(QStringLiteral("agent"), &label))
            return fail(409, QStringLiteral("没有可撤销的操作"));
        return ok(QJsonObject{{QStringLiteral("undone"), label}});
    }

    return fail(-32601, QStringLiteral("未知方法: %1").arg(methodName));
}

} // namespace Dearline
