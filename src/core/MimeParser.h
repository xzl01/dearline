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
};

} // namespace Dearline
