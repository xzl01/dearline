#include "agent/AgentClient.h"

#include <QCoreApplication>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <iostream>
#include <string>

using namespace Dearline;

namespace {

QJsonObject schema(const QJsonObject &properties, const QJsonArray &required = {})
{
    QJsonObject s;
    s.insert(QStringLiteral("type"), QStringLiteral("object"));
    s.insert(QStringLiteral("properties"), properties);
    if (!required.isEmpty())
        s.insert(QStringLiteral("required"), required);
    return s;
}

QJsonObject prop(const QString &type, const QString &description, const QJsonArray &enumValues = {})
{
    QJsonObject p;
    p.insert(QStringLiteral("type"), type);
    p.insert(QStringLiteral("description"), description);
    if (!enumValues.isEmpty())
        p.insert(QStringLiteral("enum"), enumValues);
    return p;
}

QJsonArray strArray(const std::initializer_list<QString> &items)
{
    QJsonArray a;
    for (const QString &s : items)
        a.append(s);
    return a;
}

QJsonObject tool(const QString &name, const QString &description, const QJsonObject &inputSchema)
{
    return QJsonObject{{QStringLiteral("name"), name},
                       {QStringLiteral("description"), description},
                       {QStringLiteral("inputSchema"), inputSchema}};
}

QJsonObject textResult(const QJsonObject &payload, bool isError = false)
{
    QJsonObject content;
    content.insert(QStringLiteral("type"), QStringLiteral("text"));
    content.insert(QStringLiteral("text"), QString::fromUtf8(QJsonDocument(payload).toJson(QJsonDocument::Indented)));
    return QJsonObject{{QStringLiteral("content"), QJsonArray{content}},
                       {QStringLiteral("isError"), isError}};
}

void writeMessage(const QJsonObject &message)
{
    std::cout << QJsonDocument(message).toJson(QJsonDocument::Compact).toStdString() << std::endl;
}

QJsonObject toolList()
{
    QJsonArray tools;

    const QJsonArray folders = strArray({QStringLiteral("inbox"), QStringLiteral("starred"),
                                         QStringLiteral("drafts"), QStringLiteral("sent"),
                                         QStringLiteral("archive"), QStringLiteral("trash"),
                                         QStringLiteral("spam"), QStringLiteral("label:project"),
                                         QStringLiteral("label:subscription"), QStringLiteral("all")});

    tools.append(tool(QStringLiteral("list_folders"), QStringLiteral("列出邮箱文件夹、标签与未读数"), schema({})));
    tools.append(tool(QStringLiteral("list_mail"), QStringLiteral("列出邮件（不含正文）"),
                      schema(QJsonObject{
                                 {QStringLiteral("folder"), prop(QStringLiteral("string"), QStringLiteral("文件夹 id"), folders)},
                                 {QStringLiteral("unread"), prop(QStringLiteral("boolean"), QStringLiteral("只看未读"))},
                                 {QStringLiteral("query"), prop(QStringLiteral("string"), QStringLiteral("关键词"))},
                                 {QStringLiteral("limit"), prop(QStringLiteral("integer"), QStringLiteral("条数上限"))},
                             })));
    tools.append(tool(QStringLiteral("read_mail"), QStringLiteral("读取单封邮件（含正文、附件）"),
                      schema(QJsonObject{{QStringLiteral("id"), prop(QStringLiteral("string"), QStringLiteral("邮件 id"))}},
                             QJsonArray{QStringLiteral("id")})));
    tools.append(tool(QStringLiteral("search_mail"), QStringLiteral("全局搜索邮件"),
                      schema(QJsonObject{{QStringLiteral("query"), prop(QStringLiteral("string"), QStringLiteral("关键词"))},
                                         {QStringLiteral("limit"), prop(QStringLiteral("integer"), QStringLiteral("条数上限"))}},
                             QJsonArray{QStringLiteral("query")})));
    tools.append(tool(QStringLiteral("send_mail"), QStringLiteral("发送邮件"),
                      schema(QJsonObject{{QStringLiteral("to"), QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                                                                           {QStringLiteral("items"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}},
                                                                           {QStringLiteral("description"), QStringLiteral("收件人列表")}}},
                                         {QStringLiteral("subject"), prop(QStringLiteral("string"), QStringLiteral("主题"))},
                                         {QStringLiteral("body"), prop(QStringLiteral("string"), QStringLiteral("正文"))},
                                         {QStringLiteral("html"), prop(QStringLiteral("boolean"), QStringLiteral("以 HTML 格式发送（multipart/alternative）"))},
                                         {QStringLiteral("cc"), prop(QStringLiteral("array"), QStringLiteral("抄送人"))}},
                             QJsonArray{QStringLiteral("to"), QStringLiteral("subject"), QStringLiteral("body")})));
    tools.append(tool(QStringLiteral("reply_mail"), QStringLiteral("回复邮件"),
                      schema(QJsonObject{{QStringLiteral("id"), prop(QStringLiteral("string"), QStringLiteral("原邮件 id"))},
                                         {QStringLiteral("body"), prop(QStringLiteral("string"), QStringLiteral("回复正文"))},
                                         {QStringLiteral("all"), prop(QStringLiteral("boolean"), QStringLiteral("回复全部"))}},
                             QJsonArray{QStringLiteral("id"), QStringLiteral("body")})));
    tools.append(tool(QStringLiteral("forward_mail"), QStringLiteral("转发邮件"),
                      schema(QJsonObject{{QStringLiteral("id"), prop(QStringLiteral("string"), QStringLiteral("原邮件 id"))},
                                         {QStringLiteral("to"), QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                                                                            {QStringLiteral("items"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}}}},
                                         {QStringLiteral("body"), prop(QStringLiteral("string"), QStringLiteral("附言"))}},
                             QJsonArray{QStringLiteral("id"), QStringLiteral("to")})));
    tools.append(tool(QStringLiteral("archive_mail"), QStringLiteral("归档邮件"),
                      schema(QJsonObject{{QStringLiteral("ids"), QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                                                                            {QStringLiteral("items"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}}}}},
                             QJsonArray{QStringLiteral("ids")})));
    tools.append(tool(QStringLiteral("trash_mail"), QStringLiteral("移入回收站"),
                      schema(QJsonObject{{QStringLiteral("ids"), QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                                                                            {QStringLiteral("items"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}}}}},
                             QJsonArray{QStringLiteral("ids")})));
    tools.append(tool(QStringLiteral("empty_trash"), QStringLiteral("清空回收站"), schema({}, QJsonArray{})));
    tools.append(tool(QStringLiteral("star_mail"), QStringLiteral("加/取消星标"),
                      schema(QJsonObject{{QStringLiteral("ids"), QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                                                                            {QStringLiteral("items"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}}}},
                                         {QStringLiteral("starred"), prop(QStringLiteral("boolean"), QStringLiteral("true 加星"))}},
                             QJsonArray{QStringLiteral("ids")})));
    tools.append(tool(QStringLiteral("mark_read"), QStringLiteral("标记已读/未读"),
                      schema(QJsonObject{{QStringLiteral("ids"), QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                                                                            {QStringLiteral("items"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}}}},
                                         {QStringLiteral("read"), prop(QStringLiteral("boolean"), QStringLiteral("true 已读"))}},
                             QJsonArray{QStringLiteral("ids")})));
    tools.append(tool(QStringLiteral("move_mail"), QStringLiteral("移动邮件到文件夹"),
                      schema(QJsonObject{{QStringLiteral("ids"), QJsonObject{{QStringLiteral("type"), QStringLiteral("array")},
                                                                            {QStringLiteral("items"), QJsonObject{{QStringLiteral("type"), QStringLiteral("string")}}}}},
                                         {QStringLiteral("folder"), prop(QStringLiteral("string"), QStringLiteral("目标文件夹"), folders)}},
                             QJsonArray{QStringLiteral("ids"), QStringLiteral("folder")})));
    tools.append(tool(QStringLiteral("label_mail"), QStringLiteral("增删邮件标签"),
                      schema(QJsonObject{{QStringLiteral("id"), prop(QStringLiteral("string"), QStringLiteral("邮件 id"))},
                                         {QStringLiteral("label"), prop(QStringLiteral("string"), QStringLiteral("标签"), strArray({QStringLiteral("project"), QStringLiteral("subscription")}))},
                                         {QStringLiteral("add"), prop(QStringLiteral("boolean"), QStringLiteral("true 添加"))}},
                             QJsonArray{QStringLiteral("id"), QStringLiteral("label")})));
    tools.append(tool(QStringLiteral("select_mail"), QStringLiteral("在界面中打开并展示邮件"),
                      schema(QJsonObject{{QStringLiteral("id"), prop(QStringLiteral("string"), QStringLiteral("邮件 id"))}},
                             QJsonArray{QStringLiteral("id")})));
    tools.append(tool(QStringLiteral("get_state"), QStringLiteral("读取界面当前状态"), schema({})));
    tools.append(tool(QStringLiteral("list_labels"), QStringLiteral("列出标签及使用数量"), schema({})));
    tools.append(tool(QStringLiteral("create_label"), QStringLiteral("新建标签"),
                      schema(QJsonObject{{QStringLiteral("name"), prop(QStringLiteral("string"), QStringLiteral("标签名称"))}},
                             QJsonArray{QStringLiteral("name")})));
    tools.append(tool(QStringLiteral("thread"), QStringLiteral("读取同一会话的全部邮件"),
                      schema(QJsonObject{{QStringLiteral("id"), prop(QStringLiteral("string"), QStringLiteral("邮件 id"))}},
                             QJsonArray{QStringLiteral("id")})));
    tools.append(tool(QStringLiteral("get_source"), QStringLiteral("读取原始邮件（头信息 + 正文）"),
                      schema(QJsonObject{{QStringLiteral("id"), prop(QStringLiteral("string"), QStringLiteral("邮件 id"))}},
                             QJsonArray{QStringLiteral("id")})));
    tools.append(tool(QStringLiteral("set_signature"), QStringLiteral("设置邮件签名"),
                      schema(QJsonObject{{QStringLiteral("signature"), prop(QStringLiteral("string"), QStringLiteral("新签名"))}},
                             QJsonArray{QStringLiteral("signature")})));
    tools.append(tool(QStringLiteral("get_settings"), QStringLiteral("读取签名、会话分组、排序与自动收信设置"), schema({})));
    tools.append(tool(QStringLiteral("set_view"), QStringLiteral("设置会话分组与排序"),
                      schema(QJsonObject{{QStringLiteral("threaded"), prop(QStringLiteral("boolean"), QStringLiteral("按会话分组"))},
                                         {QStringLiteral("sort"), prop(QStringLiteral("integer"), QStringLiteral("0 日期↓ / 1 日期↑ / 2 发件人 / 3 主题"))}})));
    tools.append(tool(QStringLiteral("set_auto_sync"), QStringLiteral("开关每 5 分钟自动收信"),
                      schema(QJsonObject{{QStringLiteral("enabled"), prop(QStringLiteral("boolean"), QStringLiteral("true 开启"))}},
                             QJsonArray{QStringLiteral("enabled")})));
    tools.append(tool(QStringLiteral("screenshot"), QStringLiteral("截取当前界面，返回图片路径"),
                      schema(QJsonObject{{QStringLiteral("path"), prop(QStringLiteral("string"), QStringLiteral("保存路径，省略则写入运行时目录"))}})));
    tools.append(tool(QStringLiteral("open_compose"), QStringLiteral("打开写邮件窗口并预填"),
                      schema(QJsonObject{{QStringLiteral("to"), prop(QStringLiteral("string"), QStringLiteral("收件人"))},
                                         {QStringLiteral("subject"), prop(QStringLiteral("string"), QStringLiteral("主题"))},
                                         {QStringLiteral("body"), prop(QStringLiteral("string"), QStringLiteral("正文"))}})));
    tools.append(tool(QStringLiteral("list_accounts"), QStringLiteral("列出邮箱账户与当前账户"), schema({})));
    tools.append(tool(QStringLiteral("list_todos"), QStringLiteral("列出待办"),
                      schema(QJsonObject{{QStringLiteral("account"), prop(QStringLiteral("string"), QStringLiteral("账户 id"))},
                                         {QStringLiteral("completed"), prop(QStringLiteral("boolean"), QStringLiteral("只看已完成/未完成，省略为全部"))}})));
    tools.append(tool(QStringLiteral("create_todo"), QStringLiteral("新建待办，可关联邮件"),
                      schema(QJsonObject{{QStringLiteral("title"), prop(QStringLiteral("string"), QStringLiteral("标题"))},
                                         {QStringLiteral("due"), prop(QStringLiteral("string"), QStringLiteral("截止时间 ISO8601"))},
                                         {QStringLiteral("notes"), prop(QStringLiteral("string"), QStringLiteral("备注"))},
                                         {QStringLiteral("mailId"), prop(QStringLiteral("string"), QStringLiteral("关联邮件 id"))},
                                         {QStringLiteral("priority"), prop(QStringLiteral("integer"), QStringLiteral("0 低 / 1 中 / 2 高"))},
                                         {QStringLiteral("account"), prop(QStringLiteral("string"), QStringLiteral("账户 id"))}},
                              QJsonArray{QStringLiteral("title")})));
    tools.append(tool(QStringLiteral("complete_todo"), QStringLiteral("完成或重新打开待办"),
                      schema(QJsonObject{{QStringLiteral("id"), prop(QStringLiteral("string"), QStringLiteral("待办 id"))},
                                         {QStringLiteral("completed"), prop(QStringLiteral("boolean"), QStringLiteral("true 完成 / false 重新打开"))}},
                              QJsonArray{QStringLiteral("id")})));
    tools.append(tool(QStringLiteral("delete_todo"), QStringLiteral("删除待办"),
                      schema(QJsonObject{{QStringLiteral("id"), prop(QStringLiteral("string"), QStringLiteral("待办 id"))}},
                              QJsonArray{QStringLiteral("id")})));
    tools.append(tool(QStringLiteral("sync_mail"), QStringLiteral("通过 IMAP 拉取账户收件箱"),
                      schema(QJsonObject{{QStringLiteral("id"), prop(QStringLiteral("string"), QStringLiteral("账户 id"))}},
                             QJsonArray{QStringLiteral("id")})));
    tools.append(tool(QStringLiteral("sync_all_mail"), QStringLiteral("按顺序把全部账户收一遍"), schema({})));
    tools.append(tool(QStringLiteral("sync_account"), QStringLiteral("同步账户的 CalDAV 待办"),
                      schema(QJsonObject{{QStringLiteral("id"), prop(QStringLiteral("string"), QStringLiteral("账户 id"))}},
                              QJsonArray{QStringLiteral("id")})));
    tools.append(tool(QStringLiteral("retry_send"), QStringLiteral("重新发送发送失败的邮件"),
                      schema(QJsonObject{{QStringLiteral("id"), prop(QStringLiteral("string"), QStringLiteral("邮件 id，省略则重试全部"))}})));
    tools.append(tool(QStringLiteral("convert_to_todo"), QStringLiteral("把当前选中邮件转为待办"), schema({})));
    tools.append(tool(QStringLiteral("undo"), QStringLiteral("撤销最近一次修改"), schema({})));

    QJsonObject result;
    result.insert(QStringLiteral("tools"), tools);
    return result;
}

QJsonObject callTool(AgentClient &client, const QString &name, const QJsonObject &args)
{
    struct Mapping { const char *tool; const char *method; };
    static const Mapping mappings[] = {
        {"list_folders", "folder.list"},
        {"list_mail", "mail.list"},
        {"read_mail", "mail.get"},
        {"search_mail", "mail.search"},
        {"send_mail", "mail.send"},
        {"reply_mail", "mail.reply"},
        {"forward_mail", "mail.forward"},
        {"archive_mail", "mail.archive"},
        {"trash_mail", "mail.trash"},
        {"empty_trash", "mail.emptyTrash"},
        {"star_mail", "mail.star"},
        {"mark_read", "mail.markRead"},
        {"move_mail", "mail.move"},
        {"label_mail", "mail.label"},
        {"select_mail", "ui.select"},
        {"get_state", "ui.state"},
        {"list_labels", "label.list"},
        {"create_label", "label.create"},
        {"thread", "mail.thread"},
        {"get_source", "mail.source"},
        {"set_signature", "settings.set"},
        {"get_settings", "settings.get"},
        {"set_view", "settings.set"},
        {"set_auto_sync", "settings.set"},
        {"screenshot", "ui.screenshot"},
        {"open_compose", "ui.compose"},
        {"list_accounts", "account.list"},
        {"list_todos", "todo.list"},
        {"create_todo", "todo.create"},
        {"complete_todo", "todo.complete"},
        {"delete_todo", "todo.delete"},
        {"sync_all_mail", "account.mailSyncAll"},
        {"sync_account", "account.sync"},
        {"sync_mail", "account.mailSync"},
        {"retry_send", "mail.retrySend"},
        {"convert_to_todo", "ui.convertToTodo"},
        {"undo", "undo"},
    };
    QString method;
    for (const Mapping &m : mappings) {
        if (name == QLatin1String(m.tool)) {
            method = QLatin1String(m.method);
            break;
        }
    }
    if (method.isEmpty()) {
        return textResult(QJsonObject{{QStringLiteral("error"), QStringLiteral("未知工具: %1").arg(name)}}, true);
    }
    if (!client.isConnected()) {
        QString error;
        if (!client.connectToServer(AgentClient::discoverSocket(), &error))
            return textResult(QJsonObject{{QStringLiteral("error"), error}}, true);
    }
    // set_auto_sync 的入参是 enabled，转成 settings.set 的 autoSync。
    QJsonObject arguments = args;
    if (name == QStringLiteral("set_auto_sync"))
        arguments = QJsonObject{{QStringLiteral("autoSync"),
                                 args.value(QStringLiteral("enabled")).toBool(true)}};
    QString error;
    const QJsonObject result = client.call(method, arguments, &error);
    if (!error.isEmpty())
        return textResult(QJsonObject{{QStringLiteral("error"), error}}, true);
    return textResult(result);
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("dearline-mcp"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    AgentClient client;
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line.empty())
            continue;
        const QJsonDocument doc = QJsonDocument::fromJson(QByteArray::fromStdString(line));
        if (!doc.isObject())
            continue;
        const QJsonObject request = doc.object();
        const QJsonValue id = request.value(QStringLiteral("id"));
        const QString method = request.value(QStringLiteral("method")).toString();

        if (!id.isUndefined()) {
            QJsonObject response;
            response.insert(QStringLiteral("jsonrpc"), QStringLiteral("2.0"));
            response.insert(QStringLiteral("id"), id);

            if (method == QStringLiteral("initialize")) {
                QJsonObject result;
                result.insert(QStringLiteral("protocolVersion"), QStringLiteral("2024-11-05"));
                result.insert(QStringLiteral("capabilities"), QJsonObject{{QStringLiteral("tools"), QJsonObject{}}});
                result.insert(QStringLiteral("serverInfo"),
                              QJsonObject{{QStringLiteral("name"), QStringLiteral("dearline")},
                                          {QStringLiteral("version"), QStringLiteral("0.1.0")}});
                response.insert(QStringLiteral("result"), result);
            } else if (method == QStringLiteral("tools/list")) {
                response.insert(QStringLiteral("result"), toolList());
            } else if (method == QStringLiteral("tools/call")) {
                const QJsonObject params = request.value(QStringLiteral("params")).toObject();
                const QString toolName = params.value(QStringLiteral("name")).toString();
                const QJsonObject arguments = params.value(QStringLiteral("arguments")).toObject();
                response.insert(QStringLiteral("result"), callTool(client, toolName, arguments));
            } else if (method == QStringLiteral("ping")) {
                response.insert(QStringLiteral("result"), QJsonObject{});
            } else {
                response.insert(QStringLiteral("error"),
                                QJsonObject{{QStringLiteral("code"), -32601},
                                            {QStringLiteral("message"), QStringLiteral("Method not found: %1").arg(method)}});
            }
            writeMessage(response);
        }
    }
    return 0;
}
