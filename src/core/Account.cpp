#include "core/Account.h"

namespace Dearline {

QJsonObject Account::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("id"), id);
    o.insert(QStringLiteral("name"), name);
    o.insert(QStringLiteral("email"), email);
    o.insert(QStringLiteral("color"), color);
    o.insert(QStringLiteral("kind"), kind);
    o.insert(QStringLiteral("syncUrl"), syncUrl);
    o.insert(QStringLiteral("syncUser"), syncUser);
    o.insert(QStringLiteral("syncPassword"), syncPassword);
    o.insert(QStringLiteral("syncCalendar"), syncCalendar);
    o.insert(QStringLiteral("syncEnabled"), syncEnabled);
    if (lastSync.isValid())
        o.insert(QStringLiteral("lastSync"), lastSync.toUTC().toString(Qt::ISODate));
    return o;
}

Account Account::fromJson(const QJsonObject &obj)
{
    Account a;
    a.id = obj.value(QStringLiteral("id")).toString();
    a.name = obj.value(QStringLiteral("name")).toString();
    a.email = obj.value(QStringLiteral("email")).toString();
    a.color = obj.value(QStringLiteral("color")).toString(QStringLiteral("#1552E8"));
    a.kind = obj.value(QStringLiteral("kind")).toString(QStringLiteral("local"));
    a.syncUrl = obj.value(QStringLiteral("syncUrl")).toString();
    a.syncUser = obj.value(QStringLiteral("syncUser")).toString();
    a.syncPassword = obj.value(QStringLiteral("syncPassword")).toString();
    a.syncCalendar = obj.value(QStringLiteral("syncCalendar")).toString();
    a.syncEnabled = obj.value(QStringLiteral("syncEnabled")).toBool();
    a.lastSync = QDateTime::fromString(obj.value(QStringLiteral("lastSync")).toString(), Qt::ISODate);
    if (a.lastSync.isValid())
        a.lastSync = a.lastSync.toLocalTime();
    return a;
}

} // namespace Dearline
