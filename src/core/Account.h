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

    QJsonObject toJson() const;
    static Account fromJson(const QJsonObject &obj);
};

} // namespace Dearline
