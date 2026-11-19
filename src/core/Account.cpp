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
    o.insert(QStringLiteral("imapHost"), imapHost);
    o.insert(QStringLiteral("imapPort"), imapPort);
    o.insert(QStringLiteral("imapSecurity"), imapSecurity);
    o.insert(QStringLiteral("imapFolder"), imapFolder);
    o.insert(QStringLiteral("smtpHost"), smtpHost);
    o.insert(QStringLiteral("smtpPort"), smtpPort);
    o.insert(QStringLiteral("smtpSecurity"), smtpSecurity);
    o.insert(QStringLiteral("username"), username);
    o.insert(QStringLiteral("password"), password);
    o.insert(QStringLiteral("mailSyncEnabled"), mailSyncEnabled);
    if (lastMailSync.isValid())
        o.insert(QStringLiteral("lastMailSync"), lastMailSync.toUTC().toString(Qt::ISODate));
    if (!lastMailError.isEmpty())
        o.insert(QStringLiteral("lastMailError"), lastMailError);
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
    a.imapHost = obj.value(QStringLiteral("imapHost")).toString();
    a.imapPort = obj.value(QStringLiteral("imapPort")).toInt(993);
    a.imapSecurity = obj.value(QStringLiteral("imapSecurity")).toString(QStringLiteral("ssl"));
    a.imapFolder = obj.value(QStringLiteral("imapFolder")).toString(QStringLiteral("INBOX"));
    a.smtpHost = obj.value(QStringLiteral("smtpHost")).toString();
    a.smtpPort = obj.value(QStringLiteral("smtpPort")).toInt(465);
    a.smtpSecurity = obj.value(QStringLiteral("smtpSecurity")).toString(QStringLiteral("ssl"));
    a.username = obj.value(QStringLiteral("username")).toString();
    a.password = obj.value(QStringLiteral("password")).toString();
    a.mailSyncEnabled = obj.value(QStringLiteral("mailSyncEnabled")).toBool();
    a.lastMailError = obj.value(QStringLiteral("lastMailError")).toString();
    a.lastMailSync = QDateTime::fromString(obj.value(QStringLiteral("lastMailSync")).toString(), Qt::ISODate);
    if (a.lastMailSync.isValid())
        a.lastMailSync = a.lastMailSync.toLocalTime();
    a.lastSync = QDateTime::fromString(obj.value(QStringLiteral("lastSync")).toString(), Qt::ISODate);
    if (a.lastSync.isValid())
        a.lastSync = a.lastSync.toLocalTime();
    return a;
}

} // namespace Dearline
