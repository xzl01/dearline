#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

namespace Dearline {

struct Attachment
{
    QString name;
    QString mime;
    qint64 size = 0;
    QString localPath;

    QString sizeLabel() const;
    QJsonObject toJson() const;
    static Attachment fromJson(const QJsonObject &obj);
};

struct Mail
{
    QString id;
    QString accountId = QStringLiteral("team");
    QString remoteUid;
    QString remoteFolder;
    QString messageId;
    QString inReplyTo;
    QStringList references;
    QString smtpStatus;
    QString smtpError;
    QString threadId;
    QString fromName;
    QString fromEmail;
    QStringList to;
    QStringList cc;
    QString subject;
    QString body;
    QString bodyHtml; // 原始 HTML 正文（已清洗），阅读区可切换 HTML/纯文本显示
    QDateTime date;
    QString folder = QStringLiteral("inbox");
    QStringList labels;
    bool unread = false;
    bool starred = false;
    QList<Attachment> attachments;
    QString avatar;

    QString avatarText() const;
    QString preview(int maxChars = 160) const;
    QString timeLabel() const;
    QString dateLabel() const;
    QString recipientsLabel() const;

    QJsonObject toJson() const;
    static Mail fromJson(const QJsonObject &obj);
};

QString folderDisplayName(const QString &folder);
QString folderIconName(const QString &folder);
QString labelDisplayName(const QString &label);
QString humanSize(qint64 bytes);

} // namespace Dearline
