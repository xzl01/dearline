#include "core/MailTypes.h"

#include <QJsonArray>
#include <QRegularExpression>

namespace Dearline {

QString humanSize(qint64 bytes)
{
    if (bytes <= 0)
        return QString();
    if (bytes < 1024)
        return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1 KB").arg(QString::number(bytes / 1024.0, 'f', 1));
    return QStringLiteral("%1 MB").arg(QString::number(bytes / (1024.0 * 1024.0), 'f', 1));
}

QString Attachment::sizeLabel() const
{
    return humanSize(size);
}

QJsonObject Attachment::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("name"), name);
    o.insert(QStringLiteral("mime"), mime);
    o.insert(QStringLiteral("size"), static_cast<double>(size));
    o.insert(QStringLiteral("sizeLabel"), sizeLabel());
    if (!localPath.isEmpty())
        o.insert(QStringLiteral("path"), localPath);
    return o;
}

Attachment Attachment::fromJson(const QJsonObject &obj)
{
    Attachment a;
    a.name = obj.value(QStringLiteral("name")).toString();
    a.mime = obj.value(QStringLiteral("mime")).toString();
    a.size = static_cast<qint64>(obj.value(QStringLiteral("size")).toDouble());
    a.localPath = obj.value(QStringLiteral("path")).toString();
    return a;
}

QString Mail::avatarText() const
{
    // avatar 正常应只有 1–2 个字符；历史数据/旧解析可能存的是完整发件人名，
    // 这时退回按 fromName 生成缩写，避免头像圈里画出整串名字。
    const QString custom = avatar.trimmed();
    if (!custom.isEmpty() && custom.size() <= 2)
        return custom;
    const QString trimmed = fromName.trimmed();
    if (trimmed.isEmpty())
        return QStringLiteral("?");
    bool ascii = true;
    for (const QChar &c : trimmed) {
        if (c.unicode() > 127) {
            ascii = false;
            break;
        }
    }
    if (!ascii)
        return trimmed.left(1);
    const QStringList parts = trimmed.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    QString out;
    for (const QString &p : parts) {
        if (out.size() >= 2)
            break;
        out += p.left(1).toUpper();
    }
    return out.isEmpty() ? trimmed.left(1).toUpper() : out;
}

QString Mail::preview(int maxChars) const
{
    QString text = body;
    text.replace(QRegularExpression(QStringLiteral("[\\r\\n]+")), QStringLiteral(" "));
    text.replace(QRegularExpression(QStringLiteral("[ \\t]+")), QStringLiteral(" "));
    text = text.trimmed();
    if (maxChars > 0 && text.size() > maxChars)
        text = text.left(maxChars);
    return text;
}

QString Mail::timeLabel() const
{
    const QDate today = QDate::currentDate();
    const QDate d = date.date();
    if (d == today)
        return date.toString(QStringLiteral("hh:mm"));
    if (d == today.addDays(-1))
        return QStringLiteral("昨天");
    if (d.year() == today.year())
        return QStringLiteral("%1月%2日").arg(d.month()).arg(d.day());
    return QStringLiteral("%1年%2月%3日").arg(d.year()).arg(d.month()).arg(d.day());
}

QString Mail::dateLabel() const
{
    const QDate d = date.date();
    if (d.year() == QDate::currentDate().year())
        return QStringLiteral("%1月%2日 %3").arg(d.month()).arg(d.day()).arg(date.toString(QStringLiteral("hh:mm")));
    return QStringLiteral("%1年%2月%3日 %4")
        .arg(d.year()).arg(d.month()).arg(d.day()).arg(date.toString(QStringLiteral("hh:mm")));
}

QString Mail::recipientsLabel() const
{
    return to.join(QStringLiteral(", "));
}

QJsonObject Mail::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("id"), id);
    o.insert(QStringLiteral("accountId"), accountId);
    o.insert(QStringLiteral("remoteUid"), remoteUid);
    o.insert(QStringLiteral("remoteFolder"), remoteFolder);
    o.insert(QStringLiteral("messageId"), messageId);
    if (!inReplyTo.isEmpty())
        o.insert(QStringLiteral("inReplyTo"), inReplyTo);
    if (!references.isEmpty())
        o.insert(QStringLiteral("references"), QJsonArray::fromStringList(references));
    o.insert(QStringLiteral("smtpStatus"), smtpStatus);
    o.insert(QStringLiteral("smtpError"), smtpError);
    if (!smtpAttempt.isEmpty())
        o.insert(QStringLiteral("smtpAttempt"), smtpAttempt);
    o.insert(QStringLiteral("threadId"), threadId);
    o.insert(QStringLiteral("fromName"), fromName);
    o.insert(QStringLiteral("fromEmail"), fromEmail);
    o.insert(QStringLiteral("to"), QJsonArray::fromStringList(to));
    o.insert(QStringLiteral("cc"), QJsonArray::fromStringList(cc));
    o.insert(QStringLiteral("subject"), subject);
    o.insert(QStringLiteral("body"), body);
    if (!bodyHtml.isEmpty())
        o.insert(QStringLiteral("bodyHtml"), bodyHtml);
    if (!bodyHtmlWeb.isEmpty())
        o.insert(QStringLiteral("bodyHtmlWeb"), bodyHtmlWeb);
    if (!replyTo.isEmpty())
        o.insert(QStringLiteral("replyTo"), replyTo);
    if (!listId.isEmpty())
        o.insert(QStringLiteral("listId"), listId);
    if (!listPost.isEmpty())
        o.insert(QStringLiteral("listPost"), listPost);
    o.insert(QStringLiteral("date"), date.toUTC().toString(Qt::ISODate));
    o.insert(QStringLiteral("folder"), folder);
    o.insert(QStringLiteral("labels"), QJsonArray::fromStringList(labels));
    QJsonArray labelNames;
    for (const QString &l : labels)
        labelNames.append(labelDisplayName(l));
    o.insert(QStringLiteral("labelNames"), labelNames);
    o.insert(QStringLiteral("unread"), unread);
    o.insert(QStringLiteral("starred"), starred);
    o.insert(QStringLiteral("avatar"), avatarText());
    o.insert(QStringLiteral("preview"), preview());
    o.insert(QStringLiteral("time"), timeLabel());
    o.insert(QStringLiteral("dateLabel"), dateLabel());
    o.insert(QStringLiteral("recipients"), recipientsLabel());
    o.insert(QStringLiteral("hasAttachment"), !attachments.isEmpty());

    QJsonArray atts;
    for (const Attachment &a : attachments)
        atts.append(a.toJson());
    o.insert(QStringLiteral("attachments"), atts);
    return o;
}

Mail Mail::fromJson(const QJsonObject &obj)
{
    Mail m;
    m.id = obj.value(QStringLiteral("id")).toString();
    m.accountId = obj.value(QStringLiteral("accountId")).toString(QStringLiteral("team"));
    m.remoteUid = obj.value(QStringLiteral("remoteUid")).toString();
    m.remoteFolder = obj.value(QStringLiteral("remoteFolder")).toString();
    m.messageId = obj.value(QStringLiteral("messageId")).toString();
    m.inReplyTo = obj.value(QStringLiteral("inReplyTo")).toString();
    for (const QJsonValue &v : obj.value(QStringLiteral("references")).toArray())
        m.references << v.toString();
    m.smtpStatus = obj.value(QStringLiteral("smtpStatus")).toString();
    m.smtpError = obj.value(QStringLiteral("smtpError")).toString();
    m.smtpAttempt = obj.value(QStringLiteral("smtpAttempt")).toString();
    m.threadId = obj.value(QStringLiteral("threadId")).toString();
    m.fromName = obj.value(QStringLiteral("fromName")).toString();
    m.fromEmail = obj.value(QStringLiteral("fromEmail")).toString();
    for (const QJsonValue &v : obj.value(QStringLiteral("to")).toArray())
        m.to << v.toString();
    for (const QJsonValue &v : obj.value(QStringLiteral("cc")).toArray())
        m.cc << v.toString();
    m.subject = obj.value(QStringLiteral("subject")).toString();
    m.body = obj.value(QStringLiteral("body")).toString();
    m.bodyHtml = obj.value(QStringLiteral("bodyHtml")).toString();
    m.bodyHtmlWeb = obj.value(QStringLiteral("bodyHtmlWeb")).toString();
    m.replyTo = obj.value(QStringLiteral("replyTo")).toString();
    m.listId = obj.value(QStringLiteral("listId")).toString();
    m.listPost = obj.value(QStringLiteral("listPost")).toString();
    m.date = QDateTime::fromString(obj.value(QStringLiteral("date")).toString(), Qt::ISODate);
    if (!m.date.isValid())
        m.date = QDateTime::currentDateTime();
    else
        m.date = m.date.toLocalTime();
    m.folder = obj.value(QStringLiteral("folder")).toString(QStringLiteral("inbox"));
    for (const QJsonValue &v : obj.value(QStringLiteral("labels")).toArray())
        m.labels << v.toString();
    m.unread = obj.value(QStringLiteral("unread")).toBool();
    m.starred = obj.value(QStringLiteral("starred")).toBool();
    m.avatar = obj.value(QStringLiteral("avatar")).toString();
    for (const QJsonValue &v : obj.value(QStringLiteral("attachments")).toArray())
        m.attachments << Attachment::fromJson(v.toObject());
    return m;
}

QString folderDisplayName(const QString &folder)
{
    static const QHash<QString, QString> names = {
        {QStringLiteral("inbox"), QStringLiteral("收件箱")},
        {QStringLiteral("starred"), QStringLiteral("星标邮件")},
        {QStringLiteral("drafts"), QStringLiteral("草稿箱")},
        {QStringLiteral("sent"), QStringLiteral("已发送")},
        {QStringLiteral("archive"), QStringLiteral("归档")},
        {QStringLiteral("trash"), QStringLiteral("回收站")},
        {QStringLiteral("spam"), QStringLiteral("垃圾邮件")},
    };
    if (folder.startsWith(QStringLiteral("label:")))
        return labelDisplayName(folder.mid(6));
    return names.value(folder, folder);
}

QString folderIconName(const QString &folder)
{
    if (folder == QStringLiteral("inbox")) return QStringLiteral("inbox");
    if (folder == QStringLiteral("starred")) return QStringLiteral("star");
    if (folder == QStringLiteral("drafts")) return QStringLiteral("draft");
    if (folder == QStringLiteral("sent")) return QStringLiteral("send");
    if (folder == QStringLiteral("archive")) return QStringLiteral("archive");
    if (folder == QStringLiteral("trash") || folder == QStringLiteral("spam")) return QStringLiteral("alert");
    if (folder.startsWith(QStringLiteral("label:"))) return QStringLiteral("tag");
    return QStringLiteral("folder");
}

QString labelDisplayName(const QString &label)
{
    if (label == QStringLiteral("project")) return QStringLiteral("项目");
    if (label == QStringLiteral("subscription")) return QStringLiteral("订阅");
    return label;
}

} // namespace Dearline
