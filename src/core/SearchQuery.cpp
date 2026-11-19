#include "core/SearchQuery.h"

#include <QRegularExpression>
#include <QStringList>

namespace Dearline {

bool SearchQuery::isEmpty() const
{
    return text.isEmpty() && from.isEmpty() && to.isEmpty() && subject.isEmpty()
        && body.isEmpty() && label.isEmpty() && folder.isEmpty() && !unread && !read
        && !starred && !hasAttachment;
}

namespace {

QStringList tokenize(const QString &input)
{
    QStringList tokens;
    QString current;
    bool quoted = false;
    for (const QChar &c : input) {
        if (c == QLatin1Char('"')) {
            quoted = !quoted;
            continue;
        }
        if (!quoted && c.isSpace()) {
            if (!current.isEmpty()) {
                tokens << current;
                current.clear();
            }
            continue;
        }
        current += c;
    }
    if (!current.isEmpty())
        tokens << current;
    return tokens;
}

bool contains(const QString &haystack, const QString &needle)
{
    return !needle.isEmpty() && haystack.contains(needle, Qt::CaseInsensitive);
}

} // namespace

SearchQuery SearchQuery::parse(const QString &query)
{
    SearchQuery q;
    const QStringList tokens = tokenize(query.trimmed());
    for (const QString &token : tokens) {
        const int colon = token.indexOf(QLatin1Char(':'));
        if (colon <= 0 || colon == token.size() - 1) {
            q.text += (q.text.isEmpty() ? QString() : QStringLiteral(" ")) + token;
            continue;
        }
        const QString key = token.left(colon).toLower();
        const QString value = token.mid(colon + 1);
        if (key == QStringLiteral("from"))
            q.from = value;
        else if (key == QStringLiteral("to"))
            q.to = value;
        else if (key == QStringLiteral("subject"))
            q.subject = value;
        else if (key == QStringLiteral("body"))
            q.body = value;
        else if (key == QStringLiteral("label"))
            q.label = value;
        else if (key == QStringLiteral("folder"))
            q.folder = value;
        else if (key == QStringLiteral("has") && value.compare(QStringLiteral("attachment"), Qt::CaseInsensitive) == 0)
            q.hasAttachment = true;
        else if (key == QStringLiteral("is")) {
            if (value.compare(QStringLiteral("unread"), Qt::CaseInsensitive) == 0)
                q.unread = true;
            else if (value.compare(QStringLiteral("read"), Qt::CaseInsensitive) == 0)
                q.read = true;
            else if (value.compare(QStringLiteral("starred"), Qt::CaseInsensitive) == 0)
                q.starred = true;
            else
                q.text += (q.text.isEmpty() ? QString() : QStringLiteral(" ")) + token;
        } else {
            q.text += (q.text.isEmpty() ? QString() : QStringLiteral(" ")) + token;
        }
    }
    return q;
}

bool SearchQuery::matches(const Mail &mail) const
{
    if (!folder.isEmpty() && mail.folder.compare(folder, Qt::CaseInsensitive) != 0)
        return false;
    if (unread && !mail.unread)
        return false;
    if (read && mail.unread)
        return false;
    if (starred && !mail.starred)
        return false;
    if (hasAttachment && mail.attachments.isEmpty())
        return false;
    if (!label.isEmpty()) {
        bool found = false;
        for (const QString &l : mail.labels) {
            if (l.compare(label, Qt::CaseInsensitive) == 0
                || labelDisplayName(l).compare(label, Qt::CaseInsensitive) == 0) {
                found = true;
                break;
            }
        }
        if (!found)
            return false;
    }
    if (!from.isEmpty() && !contains(mail.fromName, from) && !contains(mail.fromEmail, from))
        return false;
    if (!to.isEmpty() && !contains(mail.to.join(QLatin1Char(' ')), to))
        return false;
    if (!subject.isEmpty() && !contains(mail.subject, subject))
        return false;
    if (!body.isEmpty() && !contains(mail.body, body))
        return false;
    if (!text.isEmpty()) {
        const QString haystack = mail.subject + QLatin1Char('\n') + mail.body + QLatin1Char('\n')
            + mail.fromName + QLatin1Char('\n') + mail.fromEmail + QLatin1Char('\n')
            + mail.to.join(QLatin1Char(' '));
        if (!haystack.contains(text, Qt::CaseInsensitive))
            return false;
    }
    return true;
}

} // namespace Dearline
