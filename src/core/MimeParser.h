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

    // 从原始邮件里取出指定文件名的附件内容（按文件名精确匹配）。
    static bool extractAttachment(const QByteArray &raw, const QString &name, QByteArray *data,
                                  QString *mime = nullptr);
};

} // namespace Dearline
