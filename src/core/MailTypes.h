#pragma once

#include <QByteArray>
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
    QString smtpAttempt; // 每次入队/重试的唯一投递版本，防止撤销后旧任务回写新邮件
    QString threadId;
    QString fromName;
    QString fromEmail;
    QStringList to;
    QStringList cc;
    QString subject;
    QString body;
    QString bodyHtml; // 拍平后的 HTML 正文（已清洗），供 Qt 富文本回退
    QString bodyHtmlWeb; // 保留原始布局/签名的 HTML，供 WebEngine 渲染
    QString replyTo;  // Reply-To（回复优先发到这里）
    QString listId;   // List-Id（邮件列表标识，如 linux-kernel.vger.kernel.org）
    QString listPost; // List-Post 里的列表发信地址（回复列表用）
    QDateTime date;
    QString folder = QStringLiteral("inbox");
    QStringList labels;
    bool unread = false;
    bool starred = false;
    QList<Attachment> attachments;
    QByteArray rawMime; // 收到的原始 MIME（不写进 JSON，单独存 raw_mime 表）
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
