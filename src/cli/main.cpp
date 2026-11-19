#include "agent/AgentClient.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QTextStream>
#include <cstdio>

using namespace Dearline;

namespace {

QTextStream out(stdout);
QTextStream err(stderr);

QString readBody(const QCommandLineParser &parser, const QCommandLineOption &bodyOpt,
                 const QCommandLineOption &fileOpt)
{
    if (parser.isSet(bodyOpt))
        return parser.value(bodyOpt);
    if (parser.isSet(fileOpt)) {
        QFile file(parser.value(fileOpt));
        if (file.open(QIODevice::ReadOnly))
            return QString::fromUtf8(file.readAll());
        err << "无法读取文件: " << parser.value(fileOpt) << Qt::endl;
    }
    QTextStream in(stdin);
    return in.readAll();
}

void printJson(const QJsonObject &obj)
{
    out << QString::fromUtf8(QJsonDocument(obj).toJson(QJsonDocument::Indented)) << Qt::endl;
}

void printMailRow(const QJsonObject &mail)
{
    const QString flags = QStringLiteral("%1%2%3")
                              .arg(mail.value(QStringLiteral("unread")).toBool() ? QStringLiteral("●") : QStringLiteral(" "),
                                   mail.value(QStringLiteral("starred")).toBool() ? QStringLiteral("★") : QStringLiteral(" "),
                                   mail.value(QStringLiteral("hasAttachment")).toBool() ? QStringLiteral("📎") : QStringLiteral(" "));
    out << mail.value(QStringLiteral("id")).toString().leftJustified(14)
        << mail.value(QStringLiteral("fromName")).toString().leftJustified(12)
        << mail.value(QStringLiteral("subject")).toString().leftJustified(40)
        << mail.value(QStringLiteral("time")).toString().leftJustified(8)
        << flags << Qt::endl;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("dearline-cli"));
    QCoreApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("见信 Dearline - agent 命令行接口"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("command"), QStringLiteral(
        "status | caps | folders | list | search | read | send | reply | forward | archive | trash | empty-trash | "
        "delete | star | unstar | mark-read | mark-unread | move | label | unlabel | select | "
        "ui-folder | ui-search | compose | activity | undo | watch | rpc | "
        "todo | todo-add | todo-done | todo-delete | accounts | account-add | account-use | account-sync | mail-sync"));
    parser.addPositionalArgument(QStringLiteral("args"), QStringLiteral("命令参数"), QStringLiteral("[args...]"));

    QCommandLineOption jsonOpt(QStringLiteral("json"), QStringLiteral("输出原始 JSON"));
    QCommandLineOption socketOpt(QStringLiteral("socket"), QStringLiteral("agent socket 路径"), QStringLiteral("path"));
    QCommandLineOption folderOpt(QStringLiteral("folder"), QStringLiteral("文件夹"), QStringLiteral("folder"), QStringLiteral("inbox"));
    QCommandLineOption unreadOpt(QStringLiteral("unread"), QStringLiteral("只看未读"));
    QCommandLineOption queryOpt(QStringLiteral("query"), QStringLiteral("关键词"), QStringLiteral("query"));
    QCommandLineOption limitOpt(QStringLiteral("limit"), QStringLiteral("条数上限"), QStringLiteral("n"), QStringLiteral("50"));
    QCommandLineOption toOpt(QStringLiteral("to"), QStringLiteral("收件人（逗号分隔）"), QStringLiteral("emails"));
    QCommandLineOption subjectOpt(QStringLiteral("subject"), QStringLiteral("主题"), QStringLiteral("text"));
    QCommandLineOption bodyOpt(QStringLiteral("body"), QStringLiteral("正文（省略则从 stdin 读取）"), QStringLiteral("text"));
    QCommandLineOption fileOpt(QStringLiteral("file"), QStringLiteral("从文件读取正文"), QStringLiteral("path"));
    QCommandLineOption allOpt(QStringLiteral("all"), QStringLiteral("回复全部"));
    QCommandLineOption attachOpt(QStringLiteral("attach"), QStringLiteral("附件路径"), QStringLiteral("path"));
    QCommandLineOption threadedOpt(QStringLiteral("threaded"), QStringLiteral("按会话分组"));
    QCommandLineOption unthreadedOpt(QStringLiteral("unthreaded"), QStringLiteral("关闭会话分组"));
    QCommandLineOption sortOpt(QStringLiteral("sort"), QStringLiteral("排序：0 日期↓ / 1 日期↑ / 2 发件人 / 3 主题"), QStringLiteral("n"));
    QCommandLineOption limitActivityOpt(QStringLiteral("count"), QStringLiteral("活动条数"), QStringLiteral("n"), QStringLiteral("20"));
    QCommandLineOption dueOpt(QStringLiteral("due"), QStringLiteral("截止时间 ISO8601"), QStringLiteral("time"));
    QCommandLineOption notesOpt(QStringLiteral("notes"), QStringLiteral("备注"), QStringLiteral("text"));
    QCommandLineOption priorityOpt(QStringLiteral("priority"), QStringLiteral("优先级 0/1/2"), QStringLiteral("n"), QStringLiteral("1"));
    QCommandLineOption accountOpt(QStringLiteral("account"), QStringLiteral("账户 id"), QStringLiteral("id"));
    QCommandLineOption reopenOpt(QStringLiteral("reopen"), QStringLiteral("重新打开待办"));
    parser.addOptions({jsonOpt, socketOpt, folderOpt, unreadOpt, queryOpt, limitOpt, toOpt, subjectOpt,
                       bodyOpt, fileOpt, allOpt, limitActivityOpt, attachOpt, threadedOpt, unthreadedOpt, sortOpt,
                       dueOpt, notesOpt, priorityOpt, accountOpt, reopenOpt});

    parser.process(app);
    const QStringList pos = parser.positionalArguments();
    if (pos.isEmpty()) {
        parser.showHelp(0);
    }

    const QString command = pos.first();
    const QStringList rest = pos.mid(1);
    const bool json = parser.isSet(jsonOpt);

    AgentClient client;
    QString connectError;
    const QString socketPath = parser.isSet(socketOpt) ? parser.value(socketOpt) : AgentClient::discoverSocket();
    if (!client.connectToServer(socketPath, &connectError)) {
        err << connectError << Qt::endl;
        return 1;
    }

    auto request = [&](const QString &method, const QJsonObject &params = QJsonObject()) {
        QString error;
        const QJsonObject result = client.call(method, params, &error);
        if (!error.isEmpty()) {
            if (json)
                printJson(QJsonObject{{QStringLiteral("error"), error}});
            else
                err << "错误: " << error << Qt::endl;
            return false;
        }
        if (json)
            printJson(result);
        return true;
    };

    if (command == QStringLiteral("status") || command == QStringLiteral("caps")) {
        QString error;
        const QJsonObject caps = client.call(QStringLiteral("system.capabilities"), {}, &error);
        if (!error.isEmpty()) {
            err << "错误: " << error << Qt::endl;
            return 1;
        }
        if (json) {
            printJson(caps);
        } else {
            out << caps.value(QStringLiteral("app")).toString() << " "
                << caps.value(QStringLiteral("version")).toString() << " ("
                << caps.value(QStringLiteral("build")).toString() << ")" << Qt::endl;
            out << "socket: " << socketPath << Qt::endl;
            out << "接口: " << caps.value(QStringLiteral("methods")).toArray().size() << " 个" << Qt::endl;
            for (const QJsonValue &v : caps.value(QStringLiteral("methods")).toArray()) {
                const QJsonObject m = v.toObject();
                out << "  " << m.value(QStringLiteral("name")).toString().leftJustified(22)
                    << m.value(QStringLiteral("summary")).toString() << Qt::endl;
            }
        }
        return 0;
    }

    if (command == QStringLiteral("folders")) {
        QString error;
        const QJsonObject result = client.call(QStringLiteral("folder.list"), {}, &error);
        if (!error.isEmpty()) {
            err << "错误: " << error << Qt::endl;
            return 1;
        }
        if (json) {
            printJson(result);
        } else {
            for (const QJsonValue &v : result.value(QStringLiteral("folders")).toArray()) {
                const QJsonObject f = v.toObject();
                out << f.value(QStringLiteral("id")).toString().leftJustified(22)
                    << f.value(QStringLiteral("name")).toString().leftJustified(10)
                    << "总数 " << f.value(QStringLiteral("count")).toInt()
                    << " · 未读 " << f.value(QStringLiteral("badge")).toInt() << Qt::endl;
            }
        }
        return 0;
    }

    if (command == QStringLiteral("list")) {
        QJsonObject params{{QStringLiteral("folder"), parser.value(folderOpt)},
                           {QStringLiteral("limit"), parser.value(limitOpt).toInt()}};
        if (parser.isSet(unreadOpt))
            params.insert(QStringLiteral("unread"), true);
        if (parser.isSet(queryOpt))
            params.insert(QStringLiteral("query"), parser.value(queryOpt));
        QString error;
        const QJsonObject result = client.call(QStringLiteral("mail.list"), params, &error);
        if (!error.isEmpty()) {
            err << "错误: " << error << Qt::endl;
            return 1;
        }
        if (json) {
            printJson(result);
        } else {
            const QJsonArray mails = result.value(QStringLiteral("mails")).toArray();
            out << result.value(QStringLiteral("folder")).toString() << " · " << mails.size() << " 封" << Qt::endl;
            for (const QJsonValue &v : mails)
                printMailRow(v.toObject());
        }
        return 0;
    }

    if (command == QStringLiteral("search")) {
        const QString query = rest.value(0);
        QJsonObject params{{QStringLiteral("query"), query}, {QStringLiteral("limit"), parser.value(limitOpt).toInt()}};
        QString error;
        const QJsonObject result = client.call(QStringLiteral("mail.search"), params, &error);
        if (!error.isEmpty()) {
            err << "错误: " << error << Qt::endl;
            return 1;
        }
        if (json) {
            printJson(result);
        } else {
            const QJsonArray mails = result.value(QStringLiteral("mails")).toArray();
            out << "搜索「" << query << "」 · " << mails.size() << " 封" << Qt::endl;
            for (const QJsonValue &v : mails)
                printMailRow(v.toObject());
        }
        return 0;
    }

    if (command == QStringLiteral("read")) {
        const QString id = rest.value(0);
        QString error;
        const QJsonObject result = client.call(QStringLiteral("mail.get"), {{QStringLiteral("id"), id}}, &error);
        if (!error.isEmpty()) {
            err << "错误: " << error << Qt::endl;
            return 1;
        }
        if (json) {
            printJson(result);
        } else {
            const QJsonObject mail = result.value(QStringLiteral("mail")).toObject();
            out << "主题: " << mail.value(QStringLiteral("subject")).toString() << Qt::endl;
            out << "发件人: " << mail.value(QStringLiteral("fromName")).toString()
                << " <" << mail.value(QStringLiteral("fromEmail")).toString() << ">" << Qt::endl;
            out << "时间: " << mail.value(QStringLiteral("dateLabel")).toString() << Qt::endl;
            out << "文件夹: " << mail.value(QStringLiteral("folder")).toString() << Qt::endl;
            const QJsonArray atts = mail.value(QStringLiteral("attachments")).toArray();
            if (!atts.isEmpty()) {
                out << "附件: ";
                QStringList names;
                for (const QJsonValue &v : atts) {
                    const QJsonObject a = v.toObject();
                    names << QStringLiteral("%1 (%2)").arg(a.value(QStringLiteral("name")).toString(),
                                                           a.value(QStringLiteral("sizeLabel")).toString());
                }
                out << names.join(QStringLiteral(", ")) << Qt::endl;
            }
            out << QString(60, QLatin1Char('-')) << Qt::endl;
            out << mail.value(QStringLiteral("body")).toString() << Qt::endl;
        }
        return 0;
    }

    if (command == QStringLiteral("send")) {
        QString body = readBody(parser, bodyOpt, fileOpt);
        QJsonObject params{{QStringLiteral("to"), parser.value(toOpt)},
                           {QStringLiteral("subject"), parser.value(subjectOpt)},
                           {QStringLiteral("body"), body}};
        return request(QStringLiteral("mail.send"), params) ? 0 : 1;
    }

    if (command == QStringLiteral("reply")) {
        const QString id = rest.value(0);
        QString body = readBody(parser, bodyOpt, fileOpt);
        QJsonObject params{{QStringLiteral("id"), id},
                           {QStringLiteral("body"), body},
                           {QStringLiteral("all"), parser.isSet(allOpt)}};
        return request(QStringLiteral("mail.reply"), params) ? 0 : 1;
    }

    if (command == QStringLiteral("forward")) {
        const QString id = rest.value(0);
        QString body = readBody(parser, bodyOpt, fileOpt);
        QJsonObject params{{QStringLiteral("id"), id},
                           {QStringLiteral("to"), parser.value(toOpt)},
                           {QStringLiteral("body"), body}};
        return request(QStringLiteral("mail.forward"), params) ? 0 : 1;
    }

    if (command == QStringLiteral("empty-trash")) {
        QString error;
        const QJsonObject result = client.call(QStringLiteral("mail.emptyTrash"), {}, &error);
        if (!error.isEmpty()) {
            err << "错误: " << error << Qt::endl;
            return 1;
        }
        if (json)
            printJson(result);
        else
            out << "已清空回收站: " << result.value(QStringLiteral("deleted")).toInt() << " 封"
                << Qt::endl;
        return 0;
    }
    if (command == QStringLiteral("archive") || command == QStringLiteral("trash")
        || command == QStringLiteral("delete") || command == QStringLiteral("mark-read")
        || command == QStringLiteral("mark-unread") || command == QStringLiteral("star")
        || command == QStringLiteral("unstar")) {
        if (rest.isEmpty()) {
            err << "需要至少一个邮件 id" << Qt::endl;
            return 2;
        }
        QString method;
        QJsonObject params;
        params.insert(QStringLiteral("ids"), QJsonArray::fromStringList(rest));
        if (command == QStringLiteral("archive"))
            method = QStringLiteral("mail.archive");
        else if (command == QStringLiteral("trash"))
            method = QStringLiteral("mail.trash");
        else if (command == QStringLiteral("delete"))
            method = QStringLiteral("mail.delete");
        else if (command == QStringLiteral("star")) {
            method = QStringLiteral("mail.star");
            params.insert(QStringLiteral("starred"), true);
        } else if (command == QStringLiteral("unstar")) {
            method = QStringLiteral("mail.star");
            params.insert(QStringLiteral("starred"), false);
        } else {
            method = QStringLiteral("mail.markRead");
            params.insert(QStringLiteral("read"), command == QStringLiteral("mark-read"));
        }
        return request(method, params) ? 0 : 1;
    }

    if (command == QStringLiteral("move")) {
        const QString folder = rest.value(0);
        QStringList ids = rest.mid(1);
        if (folder.isEmpty() || ids.isEmpty()) {
            err << "用法: move <folder> <id...>" << Qt::endl;
            return 2;
        }
        return request(QStringLiteral("mail.move"),
                       {{QStringLiteral("ids"), QJsonArray::fromStringList(ids)},
                        {QStringLiteral("folder"), folder}}) ? 0 : 1;
    }

    if (command == QStringLiteral("label") || command == QStringLiteral("unlabel")) {
        const QString label = rest.value(0);
        const QStringList ids = rest.mid(1);
        if (label.isEmpty() || ids.isEmpty()) {
            err << "用法: label <label> <id...>" << Qt::endl;
            return 2;
        }
        for (const QString &id : ids) {
            if (!request(QStringLiteral("mail.label"),
                         {{QStringLiteral("id"), id},
                          {QStringLiteral("label"), label},
                          {QStringLiteral("add"), command == QStringLiteral("label")}}))
                return 1;
        }
        return 0;
    }

    if (command == QStringLiteral("select")) {
        return request(QStringLiteral("ui.select"), {{QStringLiteral("id"), rest.value(0)}}) ? 0 : 1;
    }
    if (command == QStringLiteral("ui-folder")) {
        return request(QStringLiteral("ui.folder"), {{QStringLiteral("folder"), rest.value(0)}}) ? 0 : 1;
    }
    if (command == QStringLiteral("ui-search")) {
        return request(QStringLiteral("ui.search"), {{QStringLiteral("query"), rest.value(0)}}) ? 0 : 1;
    }
    if (command == QStringLiteral("compose")) {
        QJsonObject params{{QStringLiteral("to"), parser.value(toOpt)},
                           {QStringLiteral("subject"), parser.value(subjectOpt)},
                           {QStringLiteral("body"), readBody(parser, bodyOpt, fileOpt)}};
        if (!request(QStringLiteral("ui.compose"), params))
            return 1;
        if (parser.isSet(attachOpt)) {
            for (const QString &path : parser.value(attachOpt).split(QLatin1Char(','), Qt::SkipEmptyParts)) {
                QString attachError;
                client.call(QStringLiteral("ui.attachCompose"), {{QStringLiteral("path"), path.trimmed()}}, &attachError);
                if (!attachError.isEmpty()) {
                    err << "附件失败: " << attachError << Qt::endl;
                    return 1;
                }
            }
        }
        return 0;
    }
    if (command == QStringLiteral("draft")) {
        return request(QStringLiteral("ui.openDraft"), {{QStringLiteral("id"), rest.value(0)}}) ? 0 : 1;
    }
    if (command == QStringLiteral("labels")) {
        QString error;
        const QJsonObject result = client.call(QStringLiteral("label.list"), {}, &error);
        if (!error.isEmpty()) {
            err << "错误: " << error << Qt::endl;
            return 1;
        }
        if (json) {
            printJson(result);
        } else {
            for (const QJsonValue &v : result.value(QStringLiteral("labels")).toArray()) {
                const QJsonObject l = v.toObject();
                out << l.value(QStringLiteral("id")).toString().leftJustified(18)
                    << l.value(QStringLiteral("name")).toString().leftJustified(12)
                    << l.value(QStringLiteral("count")).toInt() << " 封" << Qt::endl;
            }
        }
        return 0;
    }
    if (command == QStringLiteral("label-create")) {
        const QString name = rest.value(0);
        if (name.isEmpty()) {
            err << "用法: label-create <name>" << Qt::endl;
            return 2;
        }
        return request(QStringLiteral("label.create"), {{QStringLiteral("name"), name}}) ? 0 : 1;
    }
    if (command == QStringLiteral("label-delete")) {
        const QString id = rest.value(0);
        if (id.isEmpty()) {
            err << "用法: label-delete <id>" << Qt::endl;
            return 2;
        }
        return request(QStringLiteral("label.delete"), {{QStringLiteral("id"), id}}) ? 0 : 1;
    }
    if (command == QStringLiteral("thread")) {
        const QString id = rest.value(0);
        QString error;
        const QJsonObject result = client.call(QStringLiteral("mail.thread"), {{QStringLiteral("id"), id}}, &error);
        if (!error.isEmpty()) {
            err << "错误: " << error << Qt::endl;
            return 1;
        }
        if (json) {
            printJson(result);
        } else {
            for (const QJsonValue &v : result.value(QStringLiteral("mails")).toArray()) {
                const QJsonObject m = v.toObject();
                out << m.value(QStringLiteral("dateLabel")).toString().leftJustified(20)
                    << m.value(QStringLiteral("fromName")).toString().leftJustified(10)
                    << m.value(QStringLiteral("subject")).toString() << Qt::endl;
            }
        }
        return 0;
    }
    if (command == QStringLiteral("source")) {
        const QString id = rest.value(0);
        QString error;
        const QJsonObject result = client.call(QStringLiteral("mail.source"), {{QStringLiteral("id"), id}}, &error);
        if (!error.isEmpty()) {
            err << "错误: " << error << Qt::endl;
            return 1;
        }
        if (json)
            printJson(result);
        else
            out << result.value(QStringLiteral("source")).toString() << Qt::endl;
        return 0;
    }
    if (command == QStringLiteral("export")) {
        const QString id = rest.value(0);
        const QString path = rest.value(1);
        if (id.isEmpty() || path.isEmpty()) {
            err << "用法: export <id> <path.eml>" << Qt::endl;
            return 2;
        }
        return request(QStringLiteral("mail.export"), {{QStringLiteral("id"), id}, {QStringLiteral("path"), path}}) ? 0 : 1;
    }
    if (command == QStringLiteral("settings")) {
        return request(QStringLiteral("settings.get")) ? 0 : 1;
    }
    if (command == QStringLiteral("signature")) {
        const QString signature = readBody(parser, bodyOpt, fileOpt);
        return request(QStringLiteral("settings.set"), {{QStringLiteral("signature"), signature}}) ? 0 : 1;
    }
    if (command == QStringLiteral("view")) {
        QJsonObject params;
        if (parser.isSet(threadedOpt))
            params.insert(QStringLiteral("threaded"), true);
        if (parser.isSet(unthreadedOpt))
            params.insert(QStringLiteral("threaded"), false);
        if (parser.isSet(sortOpt))
            params.insert(QStringLiteral("sort"), parser.value(sortOpt).toInt());
        return request(QStringLiteral("ui.view"), params) ? 0 : 1;
    }
    if (command == QStringLiteral("activity")) {
        QString error;
        const QJsonObject result = client.call(QStringLiteral("activity.list"),
                                               {{QStringLiteral("limit"), parser.value(limitActivityOpt).toInt()}}, &error);
        if (!error.isEmpty()) {
            err << "错误: " << error << Qt::endl;
            return 1;
        }
        if (json) {
            printJson(result);
        } else {
            for (const QJsonValue &v : result.value(QStringLiteral("activities")).toArray()) {
                const QJsonObject a = v.toObject();
                out << a.value(QStringLiteral("time")).toString() << "  ["
                    << (a.value(QStringLiteral("actor")).toString() == QStringLiteral("agent")
                            ? QStringLiteral("agent") : QStringLiteral("你"))
                    << "] " << a.value(QStringLiteral("summary")).toString() << Qt::endl;
            }
        }
        return 0;
    }
    auto callOrReport = [&](const QString &method, const QJsonObject &params,
                             QJsonObject *result) -> bool {
        QString error;
        const QJsonObject value = client.call(method, params, &error);
        if (!error.isEmpty()) {
            err << "错误: " << error << Qt::endl;
            return false;
        }
        if (result)
            *result = value;
        return true;
    };

    if (command == QStringLiteral("accounts")) {
        QJsonObject result;
        if (!callOrReport(QStringLiteral("account.list"), {}, &result))
            return 1;
        if (json) {
            printJson(result);
        } else {
            for (const QJsonValue &v : result.value(QStringLiteral("accounts")).toArray()) {
                const QJsonObject a = v.toObject();
                out << a.value(QStringLiteral("id")).toString().leftJustified(12)
                    << (a.value(QStringLiteral("current")).toBool() ? "* " : "  ")
                    << a.value(QStringLiteral("name")).toString().leftJustified(16)
                    << a.value(QStringLiteral("email")).toString() << Qt::endl;
            }
        }
        return 0;
    }
    if (command == QStringLiteral("account-add")) {
        if (rest.size() < 2) {
            err << "用法: account-add <名称> <邮箱>" << Qt::endl;
            return 1;
        }
        QJsonObject result;
        if (!callOrReport(QStringLiteral("account.create"),
                          QJsonObject{{QStringLiteral("name"), rest.at(0)},
                                      {QStringLiteral("email"), rest.at(1)}},
                          &result))
            return 1;
        if (json)
            printJson(result);
        else
            out << result.value(QStringLiteral("id")).toString() << Qt::endl;
        return 0;
    }
    if (command == QStringLiteral("account-use")) {
        if (rest.isEmpty()) {
            err << "用法: account-use <账户 id>" << Qt::endl;
            return 1;
        }
        QJsonObject result;
        if (!callOrReport(QStringLiteral("account.switch"),
                          QJsonObject{{QStringLiteral("id"), rest.at(0)}}, &result))
            return 1;
        if (json)
            printJson(result);
        else
            out << "当前账户: " << result.value(QStringLiteral("current")).toString() << Qt::endl;
        return 0;
    }
    if (command == QStringLiteral("mail-sync")) {
        if (rest.isEmpty()) {
            err << "用法: mail-sync <账户 id>" << Qt::endl;
            return 1;
        }
        QJsonObject result;
        if (!callOrReport(QStringLiteral("account.mailSync"),
                          QJsonObject{{QStringLiteral("id"), rest.at(0)}}, &result))
            return 1;
        if (json)
            printJson(result);
        else
            out << "已开始收信: " << result.value(QStringLiteral("account")).toString() << Qt::endl;
        return 0;
    }
    if (command == QStringLiteral("account-sync")) {
        if (rest.isEmpty()) {
            err << "用法: account-sync <账户 id>" << Qt::endl;
            return 1;
        }
        QJsonObject result;
        if (!callOrReport(QStringLiteral("account.sync"),
                          QJsonObject{{QStringLiteral("id"), rest.at(0)}}, &result))
            return 1;
        if (json)
            printJson(result);
        else
            out << "已开始同步: " << result.value(QStringLiteral("account")).toString() << Qt::endl;
        return 0;
    }
    if (command == QStringLiteral("todo")) {
        QJsonObject params;
        if (parser.isSet(accountOpt))
            params.insert(QStringLiteral("account"), parser.value(accountOpt));
        QJsonObject result;
        if (!callOrReport(QStringLiteral("todo.list"), params, &result))
            return 1;
        if (json) {
            printJson(result);
        } else {
            for (const QJsonValue &v : result.value(QStringLiteral("tasks")).toArray()) {
                const QJsonObject t = v.toObject();
                out << t.value(QStringLiteral("id")).toString().leftJustified(12)
                    << (t.value(QStringLiteral("completed")).toBool() ? "[x] " : "[ ] ")
                    << t.value(QStringLiteral("title")).toString().leftJustified(32)
                    << t.value(QStringLiteral("dueLabel")).toString() << Qt::endl;
            }
            out << "未完成: " << result.value(QStringLiteral("open")).toInt() << Qt::endl;
        }
        return 0;
    }
    if (command == QStringLiteral("todo-add")) {
        if (rest.isEmpty()) {
            err << "用法: todo-add <标题> [--due ISO] [--notes 备注] [--priority 0|1|2]" << Qt::endl;
            return 1;
        }
        QJsonObject params{{QStringLiteral("title"), rest.join(QLatin1Char(' '))},
                           {QStringLiteral("priority"), parser.value(priorityOpt).toInt()}};
        if (parser.isSet(dueOpt))
            params.insert(QStringLiteral("due"), parser.value(dueOpt));
        if (parser.isSet(notesOpt))
            params.insert(QStringLiteral("notes"), parser.value(notesOpt));
        if (parser.isSet(accountOpt))
            params.insert(QStringLiteral("account"), parser.value(accountOpt));
        QJsonObject result;
        if (!callOrReport(QStringLiteral("todo.create"), params, &result))
            return 1;
        if (json)
            printJson(result);
        else
            out << result.value(QStringLiteral("id")).toString() << Qt::endl;
        return 0;
    }
    if (command == QStringLiteral("todo-done")) {
        if (rest.isEmpty()) {
            err << "用法: todo-done <待办 id> [--reopen]" << Qt::endl;
            return 1;
        }
        QJsonObject result;
        if (!callOrReport(QStringLiteral("todo.complete"),
                          QJsonObject{{QStringLiteral("id"), rest.at(0)},
                                      {QStringLiteral("completed"), !parser.isSet(reopenOpt)}},
                          &result))
            return 1;
        if (json)
            printJson(result);
        else
            out << (result.value(QStringLiteral("completed")).toBool() ? "已完成" : "已重新打开")
                << Qt::endl;
        return 0;
    }
    if (command == QStringLiteral("todo-delete")) {
        if (rest.isEmpty()) {
            err << "用法: todo-delete <待办 id>" << Qt::endl;
            return 1;
        }
        QJsonObject result;
        if (!callOrReport(QStringLiteral("todo.delete"),
                          QJsonObject{{QStringLiteral("id"), rest.at(0)}}, &result))
            return 1;
        if (json)
            printJson(result);
        else
            out << "已删除" << Qt::endl;
        return 0;
    }

    if (command == QStringLiteral("undo")) {
        return request(QStringLiteral("undo")) ? 0 : 1;
    }
    if (command == QStringLiteral("rpc")) {
        const QString method = rest.value(0);
        const QString paramsJson = rest.value(1);
        const QJsonObject params = paramsJson.isEmpty() ? QJsonObject()
                                                        : QJsonDocument::fromJson(paramsJson.toUtf8()).object();
        QString error;
        const QJsonObject result = client.call(method, params, &error);
        if (!error.isEmpty()) {
            err << "错误: " << error << Qt::endl;
            return 1;
        }
        printJson(result);
        return 0;
    }
    if (command == QStringLiteral("watch")) {
        QLocalSocket socket;
        socket.connectToServer(socketPath);
        if (!socket.waitForConnected(2000)) {
            err << "无法连接 agent 服务: " << socketPath << Qt::endl;
            return 1;
        }
        socket.write("{\"jsonrpc\":\"2.0\",\"id\":1,\"method\":\"events.subscribe\"}\n");
        socket.waitForBytesWritten(1000);
        err << "监听中… Ctrl+C 退出" << Qt::endl;
        for (;;) {
            if (socket.bytesAvailable() > 0 || socket.waitForReadyRead(1000)) {
                const QByteArray data = socket.readAll();
                out << QString::fromUtf8(data);
                out.flush();
            }
            if (socket.state() != QLocalSocket::ConnectedState)
                break;
        }
        return 0;
    }

    err << "未知命令: " << command << Qt::endl;
    parser.showHelp(2);
    return 2;
}
