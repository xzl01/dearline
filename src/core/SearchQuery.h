#pragma once

#include "core/MailTypes.h"

#include <QString>

namespace Dearline {

struct SearchQuery
{
    QString text;
    QString from;
    QString to;
    QString subject;
    QString body;
    QString label;
    QString folder;
    bool unread = false;
    bool read = false;
    bool starred = false;
    bool hasAttachment = false;

    bool isEmpty() const;
    bool matches(const Mail &mail) const;
    static SearchQuery parse(const QString &query);
};

} // namespace Dearline
