#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QString>

namespace Dearline {

struct Account
{
    QString id;
    QString name;
    QString email;
    QString color = QStringLiteral("#1552E8");
    QString kind = QStringLiteral("local");
    QString syncUrl;
    QString syncUser;
    QString syncPassword;
    QString syncCalendar;
    QDateTime lastSync;
    bool syncEnabled = false;

    QString imapHost;
    int imapPort = 993;
    QString imapSecurity = QStringLiteral("ssl"); // ssl | starttls | none
    QString imapFolder = QStringLiteral("INBOX");
    QString smtpHost;
    int smtpPort = 465;
    QString smtpSecurity = QStringLiteral("ssl");
    QString username;
    QString password;
    bool mailSyncEnabled = false;
    QDateTime lastMailSync;

    QJsonObject toJson() const;
    static Account fromJson(const QJsonObject &obj);
};

} // namespace Dearline
