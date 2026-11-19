#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QString>

namespace Dearline {

struct Task
{
    QString id;
    QString uid;
    QString accountId = QStringLiteral("team");
    QString title;
    QString notes;
    QDateTime due;
    int priority = 1; // 0 low, 1 normal, 2 high
    bool completed = false;
    QDateTime completedAt;
    QString mailId;
    QString threadId;
    QDateTime created;
    QDateTime updated;
    bool dirty = true;
    QString etag;
    QString href;
    QString calendarId;
    bool deleted = false;
    QString remindedFor;

    bool isOverdue(const QDateTime &now = QDateTime::currentDateTime()) const;
    QString dueLabel() const;
    QString priorityLabel() const;
    QJsonObject toJson() const;
    static Task fromJson(const QJsonObject &obj);
};

} // namespace Dearline
