#include "core/Task.h"

#include <QDate>

namespace Dearline {

bool Task::isOverdue(const QDateTime &now) const
{
    return !completed && due.isValid() && due < now;
}

QString Task::dueLabel() const
{
    if (!due.isValid())
        return {};
    const QDate today = QDate::currentDate();
    const QDate d = due.date();
    const QString time = due.toString(QStringLiteral("hh:mm"));
    if (d == today)
        return QStringLiteral("今天 %1").arg(time);
    if (d == today.addDays(1))
        return QStringLiteral("明天 %1").arg(time);
    if (d == today.addDays(-1))
        return QStringLiteral("昨天 %1").arg(time);
    if (d.year() == today.year())
        return QStringLiteral("%1月%2日 %3").arg(d.month()).arg(d.day()).arg(time);
    return QStringLiteral("%1年%2月%3日 %4").arg(d.year()).arg(d.month()).arg(d.day()).arg(time);
}

QString Task::priorityLabel() const
{
    if (priority >= 2)
        return QStringLiteral("高");
    if (priority <= 0)
        return QStringLiteral("低");
    return QStringLiteral("中");
}

QJsonObject Task::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("id"), id);
    o.insert(QStringLiteral("uid"), uid);
    o.insert(QStringLiteral("accountId"), accountId);
    o.insert(QStringLiteral("title"), title);
    o.insert(QStringLiteral("notes"), notes);
    o.insert(QStringLiteral("due"), due.isValid() ? due.toUTC().toString(Qt::ISODate) : QString());
    o.insert(QStringLiteral("priority"), priority);
    o.insert(QStringLiteral("completed"), completed);
    if (completedAt.isValid())
        o.insert(QStringLiteral("completedAt"), completedAt.toUTC().toString(Qt::ISODate));
    o.insert(QStringLiteral("mailId"), mailId);
    o.insert(QStringLiteral("threadId"), threadId);
    o.insert(QStringLiteral("created"), created.toUTC().toString(Qt::ISODate));
    o.insert(QStringLiteral("updated"), updated.toUTC().toString(Qt::ISODate));
    o.insert(QStringLiteral("dirty"), dirty);
    o.insert(QStringLiteral("etag"), etag);
    o.insert(QStringLiteral("href"), href);
    o.insert(QStringLiteral("calendarId"), calendarId);
    o.insert(QStringLiteral("deleted"), deleted);
    o.insert(QStringLiteral("remindedFor"), remindedFor);
    return o;
}

Task Task::fromJson(const QJsonObject &obj)
{
    Task t;
    t.id = obj.value(QStringLiteral("id")).toString();
    t.uid = obj.value(QStringLiteral("uid")).toString();
    if (t.uid.isEmpty())
        t.uid = t.id;
    t.accountId = obj.value(QStringLiteral("accountId")).toString(QStringLiteral("team"));
    t.title = obj.value(QStringLiteral("title")).toString();
    t.notes = obj.value(QStringLiteral("notes")).toString();
    t.due = QDateTime::fromString(obj.value(QStringLiteral("due")).toString(), Qt::ISODate);
    if (t.due.isValid())
        t.due = t.due.toLocalTime();
    t.priority = obj.value(QStringLiteral("priority")).toInt(1);
    t.completed = obj.value(QStringLiteral("completed")).toBool();
    t.completedAt = QDateTime::fromString(obj.value(QStringLiteral("completedAt")).toString(), Qt::ISODate);
    if (t.completedAt.isValid())
        t.completedAt = t.completedAt.toLocalTime();
    t.mailId = obj.value(QStringLiteral("mailId")).toString();
    t.threadId = obj.value(QStringLiteral("threadId")).toString();
    t.created = QDateTime::fromString(obj.value(QStringLiteral("created")).toString(), Qt::ISODate);
    t.updated = QDateTime::fromString(obj.value(QStringLiteral("updated")).toString(), Qt::ISODate);
    if (t.created.isValid()) t.created = t.created.toLocalTime();
    if (t.updated.isValid()) t.updated = t.updated.toLocalTime();
    t.dirty = obj.value(QStringLiteral("dirty")).toBool(true);
    t.etag = obj.value(QStringLiteral("etag")).toString();
    t.href = obj.value(QStringLiteral("href")).toString();
    t.calendarId = obj.value(QStringLiteral("calendarId")).toString();
    t.deleted = obj.value(QStringLiteral("deleted")).toBool();
    t.remindedFor = obj.value(QStringLiteral("remindedFor")).toString();
    return t;
}

} // namespace Dearline
