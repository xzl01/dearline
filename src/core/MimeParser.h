#pragma once

#include "core/MailTypes.h"

#include <QByteArray>
#include <QString>

namespace Dearline {

class MimeParser
{
public:
    static Mail parse(const QByteArray &raw, const QString &accountId,
                      const QString &folder, QString *error = nullptr);
    static QByteArray build(const Mail &mail, const QString &fromName,
                            const QString &fromEmail);

    // 把纯文本转成简单 HTML（段落 + 换行 + 链接），用于「HTML 格式发送」。
    static QString textToHtml(const QString &text);

    // 从原始邮件里取出指定文件名的附件内容（按文件名精确匹配）。
    // occurrence 用于同名附件：0 是第一个，1 是第二个……
    static bool extractAttachment(const QByteArray &raw, const QString &name, QByteArray *data,
                                  QString *mime = nullptr, int occurrence = 0);
};

} // namespace Dearline
