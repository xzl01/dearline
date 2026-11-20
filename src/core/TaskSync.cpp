#include "core/TaskSync.h"

#include "core/MailStore.h"

#include <QDebug>
#include <QHash>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimeZone>
#include <QUrl>
#include <QXmlStreamReader>

namespace Dearline {

namespace {

QString icalEscape(const QString &value)
{
    QString out = value;
    out.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    out.replace(QLatin1Char(';'), QStringLiteral("\\;"));
    out.replace(QLatin1Char(','), QStringLiteral("\\,"));
    out.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    out.replace(QLatin1Char('\r'), QString());
    return out;
}

QString icalUnescape(const QString &value)
{
    QString out;
    for (int i = 0; i < value.size(); ++i) {
        if (value.at(i) == QLatin1Char('\\') && i + 1 < value.size()) {
            const QChar n = value.at(++i);
            if (n == QLatin1Char('n') || n == QLatin1Char('N'))
                out += QLatin1Char('\n');
            else
                out += n;
        } else {
            out += value.at(i);
        }
    }
    return out;
}

QDateTime variantTime(const QVariant &value)
{
    if (value.canConvert<QDateTime>())
        return value.toDateTime();
    return QDateTime::fromString(value.toString(), Qt::ISODate);
}

bool sameOrigin(const QUrl &url, const QUrl &base);

bool sameCollection(const QUrl &url, const QUrl &base)
{
    if (!sameOrigin(url, base))
        return false;
    QString basePath = base.path();
    if (!basePath.endsWith(QLatin1Char('/')))
        basePath += QLatin1Char('/');
    return url.path().startsWith(basePath);
}

bool sameOrigin(const QUrl &url, const QUrl &base)
{
    if (!url.isValid() || !base.isValid() || url.host().isEmpty() || base.host().isEmpty())
        return false;
    auto effectivePort = [](const QUrl &u) {
        if (u.port() > 0)
            return u.port();
        return u.scheme() == QStringLiteral("https") ? 443 : 80;
    };
    return url.scheme().compare(base.scheme(), Qt::CaseInsensitive) == 0
        && url.host().compare(base.host(), Qt::CaseInsensitive) == 0
        && effectivePort(url) == effectivePort(base);
}

QDateTime parseIcsTime(const QString &value)
{
    QString text = value.trimmed();
    if (text.isEmpty())
        return {};
    const bool utc = text.endsWith(QLatin1Char('Z'));
    if (utc)
        text.chop(1);
    const QStringList formats = {QStringLiteral("yyyyMMdd'T'HHmmss"),
                                 QStringLiteral("yyyyMMdd'T'HHmm"),
                                 QStringLiteral("yyyyMMdd")};
    for (const QString &format : formats) {
        QDateTime dt = QDateTime::fromString(text, format);
        if (dt.isValid()) {
            if (utc) {
                dt.setTimeZone(QTimeZone::UTC);
                return dt.toLocalTime();
            }
            return dt;
        }
    }
    return {};
}

} // namespace

TaskSync::TaskSync(MailStore *store, QObject *parent)
    : QObject(parent)
    , m_store(store)
{
}

void TaskSync::syncAccount(const QString &accountId)
{
    if (m_busy)
        return;
    const QVariantMap data = m_store->accountConfig(accountId);
    if (data.isEmpty()) {
        emit finished(accountId, false, QStringLiteral("找不到账户"), 0, 0);
        return;
    }
    m_account = Account::fromJson(QJsonObject::fromVariantMap(data));
    if (!m_account.syncEnabled || m_account.syncUrl.trimmed().isEmpty()) {
        emit finished(accountId, false, QStringLiteral("该账户尚未配置 CalDAV 同步"), 0, 0);
        return;
    }
    m_busy = true;
    m_uploaded = 0;
    m_downloaded = 0;
    m_pending.clear();
    emit started(accountId);
    fetch();
}

void TaskSync::fetch()
{
    QUrl url(m_account.syncUrl);
    if (!url.isValid()) {
        finish(false, QStringLiteral("同步地址无效"));
        return;
    }
    QNetworkRequest request(url);
    request.setTransferTimeout(15000);
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/xml; charset=utf-8"));
    // RFC 4791 §7.8：集合上的 calendar-query 默认 Depth:0（只查集合本身）。
    // 不显式发 Depth:1，标准服务器会返回空日历。
    request.setRawHeader("Depth", "1");
    if (!m_account.syncUser.isEmpty()) {
        const QByteArray token = (m_account.syncUser + QLatin1Char(':') + m_account.syncPassword)
                                    .toUtf8().toBase64();
        request.setRawHeader("Authorization", "Basic " + token);
    }
    const QByteArray body =
        "<?xml version=\"1.0\" encoding=\"utf-8\" ?>\n"
        "<c:calendar-query xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:caldav\">\n"
        "  <d:prop><d:getetag/><c:calendar-data/></d:prop>\n"
        "  <c:filter><c:comp-filter name=\"VCALENDAR\"><c:comp-filter name=\"VTODO\"/></c:comp-filter></c:filter>\n"
        "</c:calendar-query>";
    m_reply = m_nam.sendCustomRequest(request, "REPORT", body);
    connect(m_reply, &QNetworkReply::finished, this, [this]() { onFetchFinished(m_reply); });
}

void TaskSync::onFetchFinished(QNetworkReply *reply)
{
    if (!reply)
        return;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray payload = reply->readAll();
    m_reply = nullptr;
    reply->deleteLater();

    if (status >= 400) {
        finish(false, QStringLiteral("CalDAV 返回 HTTP %1").arg(status));
        return;
    }
    if (reply->error() != QNetworkReply::NoError) {
        finish(false, QStringLiteral("同步失败：%1").arg(reply->errorString()));
        return;
    }
    if (status != 207 && (status < 200 || status >= 300)) {
        finish(false, QStringLiteral("CalDAV 返回 HTTP %1").arg(status));
        return;
    }

    QList<RemoteTask> remoteTasks;
    QString error;
    if (!parseMultiStatus(payload, &remoteTasks, &error)) {
        finish(false, error);
        return;
    }

    QHash<QString, QVariantMap> localByUid;
    for (const QVariant &v : m_store->syncTasks(m_account.id)) {
        const QVariantMap map = v.toMap();
        localByUid.insert(map.value(QStringLiteral("uid")).toString(), map);
    }

    for (const RemoteTask &remote : remoteTasks) {
        Task task;
        task.accountId = m_account.id;
        task.uid = remote.uid;
        task.title = remote.title;
        task.notes = remote.notes;
        task.due = remote.due;
        task.updated = remote.updated;
        task.completedAt = remote.completedAt;
        task.completed = remote.completed;
        task.priority = remote.priority;
        task.etag = remote.etag;
        task.href = remote.href;
        task.dirty = false;

        const QVariantMap local = localByUid.value(remote.uid);
        if (!local.isEmpty() && local.value(QStringLiteral("dirty")).toBool()) {
            const QDateTime localUpdated =
                QDateTime::fromString(local.value(QStringLiteral("updated")).toString(), Qt::ISODate);
            if (!remote.updated.isValid() || localUpdated >= remote.updated) {
                // 本地内容更新、暂不上传时，也要记录服务器刚确认的 ETag/href，
                // 否则之后的 PUT 没有 If-Match，服务器会持续返回 412。
                m_store->updateTaskRemoteInfo(local.value(QStringLiteral("id")).toString(),
                                              remote.etag, remote.href);
                continue;
            }
        }
        m_store->applyRemoteTask(task);
        ++m_downloaded;
    }

    for (const QVariant &v : m_store->syncTasks(m_account.id)) {
        const QVariantMap map = v.toMap();
        if (map.value(QStringLiteral("dirty")).toBool())
            m_pending.enqueue(map);
    }
    if (m_pending.isEmpty()) {
        finish(true, QStringLiteral("同步完成"));
        return;
    }
    uploadNext();
}

void TaskSync::uploadNext()
{
    if (m_pending.isEmpty()) {
        finish(true, QStringLiteral("同步完成"));
        return;
    }
    const QVariantMap task = m_pending.dequeue();
    m_uploading = task;
    QUrl base(m_account.syncUrl);
    QString path = base.path();
    if (!path.endsWith(QLatin1Char('/')))
        path += QLatin1Char('/');
    base.setPath(path);
    const QString uid = task.value(QStringLiteral("uid")).toString();
    const QString existingHref = task.value(QStringLiteral("href")).toString();
    const QUrl existingUrl = existingHref.isEmpty() ? QUrl()
                                                    : base.resolved(QUrl(existingHref));
    // 历史 href 可能指向别的服务器或同一服务器下的旧日历（用户换过 CalDAV
    // 地址/集合）。不能把当前凭据发到其他 origin，也不能把任务写回旧日历。
    const bool existingUsable = sameCollection(existingUrl, base);
    if (!existingHref.isEmpty() && !existingUsable)
        qWarning().noquote() << "忽略不属于当前 CalDAV 集合的旧 href:" << existingHref;
    const QUrl url = existingUsable ? existingUrl : base.resolved(QUrl(uid + QStringLiteral(".ics")));

    QNetworkRequest request(url);
    request.setTransferTimeout(15000);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("text/calendar; charset=utf-8"));
    if (!m_account.syncUser.isEmpty() && sameOrigin(url, base)) {
        const QByteArray token = (m_account.syncUser + QLatin1Char(':') + m_account.syncPassword)
                                    .toUtf8().toBase64();
        request.setRawHeader("Authorization", "Basic " + token);
    }
    const QString etag = task.value(QStringLiteral("etag")).toString();
    if (existingUsable && !etag.isEmpty())
        request.setRawHeader("If-Match", etag.toUtf8());
    else if (!existingUsable)
        request.setRawHeader("If-None-Match", "*");

    m_reply = m_nam.put(request, buildICal(task).toUtf8());
    connect(m_reply, &QNetworkReply::finished, this, [this]() { onPutFinished(m_reply); });
}

void TaskSync::onPutFinished(QNetworkReply *reply)
{
    if (!reply)
        return;
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray payload = reply->readAll();
    Q_UNUSED(payload)
    const QUrl uploadedUrl = reply->request().url();
    const QByteArray uploadedEtag = reply->rawHeader("ETag");
    m_reply = nullptr;
    reply->deleteLater();

    if (status >= 400) {
        finish(false, QStringLiteral("上传返回 HTTP %1").arg(status));
        return;
    }
    if (reply->error() != QNetworkReply::NoError) {
        finish(false, QStringLiteral("上传失败：%1").arg(reply->errorString()));
        return;
    }
    if (status < 200 || status >= 300) {
        finish(false, QStringLiteral("上传返回 HTTP %1").arg(status));
        return;
    }
    if (!m_uploading.isEmpty()) {
        const qint64 expectedUpdatedMs =
            m_uploading.value(QStringLiteral("updatedMs")).toLongLong();
        if (m_store->markTaskSyncedIfVersion(m_uploading.value(QStringLiteral("id")).toString(),
                                             expectedUpdatedMs, QString::fromUtf8(uploadedEtag),
                                             uploadedUrl.toString())) {
            ++m_uploaded;
        } else {
            qWarning().noquote() << "任务在上传期间被修改，保留 dirty 等待下一轮同步";
        }
        m_uploading.clear();
    }
    uploadNext();
}

void TaskSync::finish(bool ok, const QString &message)
{
    if (ok) {
        m_store->updateAccount(m_account.id,
                               QVariantMap{{QStringLiteral("lastSync"), QDateTime::currentDateTime()}});
    }
    m_busy = false;
    m_pending.clear();
    m_uploading.clear();
    emit finished(m_account.id, ok, message, m_uploaded, m_downloaded);
}

bool TaskSync::parseMultiStatus(const QByteArray &data, QList<RemoteTask> *tasks, QString *error)
{
    QXmlStreamReader xml(data);
    RemoteTask current;
    QString currentCalendar;
    bool inResponse = false;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement()) {
            const QString name = xml.name().toString();
            if (name == QStringLiteral("response")) {
                current = RemoteTask();
                currentCalendar.clear();
                inResponse = true;
            } else if (inResponse && name == QStringLiteral("href")) {
                current.href = xml.readElementText();
            } else if (inResponse && name == QStringLiteral("getetag")) {
                current.etag = xml.readElementText().trimmed();
            } else if (inResponse && name == QStringLiteral("calendar-data")) {
                // 先缓存，等整个 response 解析完再组装：服务器可能把
                // getetag 放在 calendar-data 之后。
                currentCalendar = xml.readElementText();
            }
        } else if (xml.isEndElement() && xml.name() == QStringLiteral("response")) {
            if (inResponse && !currentCalendar.isEmpty()) {
                RemoteTask parsed;
                if (parseICal(currentCalendar, &parsed)) {
                    if (parsed.href.isEmpty())
                        parsed.href = current.href;
                    if (parsed.etag.isEmpty())
                        parsed.etag = current.etag;
                    tasks->append(parsed);
                }
            }
            inResponse = false;
        }
    }
    if (xml.hasError()) {
        if (error)
            *error = QStringLiteral("CalDAV 响应解析失败：%1").arg(xml.errorString());
        return false;
    }
    return true;
}

bool TaskSync::parseICal(const QString &data, RemoteTask *task)
{
    QStringList raw = data.split(QLatin1Char('\n'));
    QStringList lines;
    for (QString line : raw) {
        if (line.endsWith(QLatin1Char('\r')))
            line.chop(1);
        if (!line.isEmpty() && (line.startsWith(QLatin1Char(' ')) || line.startsWith(QLatin1Char('\t')))
            && !lines.isEmpty())
            lines.last() += line.mid(1);
        else
            lines << line;
    }

    bool inTodo = false;
    bool hasUid = false;
    for (const QString &line : lines) {
        const int colon = line.indexOf(QLatin1Char(':'));
        if (colon <= 0)
            continue;
        QString key = line.left(colon);
        const int semi = key.indexOf(QLatin1Char(';'));
        if (semi >= 0)
            key = key.left(semi);
        key = key.toUpper();
        const QString value = line.mid(colon + 1);
        if (key == QStringLiteral("BEGIN") && value == QStringLiteral("VTODO")) {
            inTodo = true;
            *task = RemoteTask();
        } else if (key == QStringLiteral("END") && value == QStringLiteral("VTODO")) {
            return inTodo && hasUid;
        } else if (!inTodo) {
            continue;
        } else if (key == QStringLiteral("UID")) {
            task->uid = value.trimmed();
            hasUid = !task->uid.isEmpty();
        } else if (key == QStringLiteral("SUMMARY")) {
            task->title = icalUnescape(value);
        } else if (key == QStringLiteral("DESCRIPTION")) {
            task->notes = icalUnescape(value);
        } else if (key == QStringLiteral("DUE")) {
            task->due = parseIcsTime(value);
        } else if (key == QStringLiteral("COMPLETED")) {
            task->completedAt = parseIcsTime(value);
            task->completed = task->completedAt.isValid();
        } else if (key == QStringLiteral("STATUS")) {
            if (value.compare(QStringLiteral("COMPLETED"), Qt::CaseInsensitive) == 0)
                task->completed = true;
        } else if (key == QStringLiteral("PRIORITY")) {
            const int p = value.toInt();
            if (p >= 1 && p <= 4)
                task->priority = 2;
            else if (p == 5)
                task->priority = 1;
            else if (p >= 6 && p <= 9)
                task->priority = 0;
        } else if (key == QStringLiteral("LAST-MODIFIED")) {
            task->updated = parseIcsTime(value);
        } else if (key == QStringLiteral("DTSTAMP") && !task->updated.isValid()) {
            task->updated = parseIcsTime(value);
        }
    }
    return false;
}

QString TaskSync::buildICal(const QVariantMap &task)
{
    const QString uid = task.value(QStringLiteral("uid")).toString().isEmpty()
        ? task.value(QStringLiteral("id")).toString()
        : task.value(QStringLiteral("uid")).toString();
    const QDateTime now = QDateTime::currentDateTimeUtc();
    QString out;
    out += QStringLiteral("BEGIN:VCALENDAR\r\n");
    out += QStringLiteral("VERSION:2.0\r\n");
    out += QStringLiteral("PRODID:-//Dearline//Tasks//EN\r\n");
    out += QStringLiteral("BEGIN:VTODO\r\n");
    out += QStringLiteral("UID:") + uid + QStringLiteral("\r\n");
    out += QStringLiteral("DTSTAMP:") + now.toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'")) + QStringLiteral("\r\n");
    out += QStringLiteral("LAST-MODIFIED:") + now.toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'")) + QStringLiteral("\r\n");
    out += QStringLiteral("SUMMARY:") + icalEscape(task.value(QStringLiteral("title")).toString()) + QStringLiteral("\r\n");
    const QString notes = task.value(QStringLiteral("notes")).toString();
    if (!notes.isEmpty())
        out += QStringLiteral("DESCRIPTION:") + icalEscape(notes) + QStringLiteral("\r\n");
    const QDateTime due = variantTime(task.value(QStringLiteral("due")));
    if (due.isValid())
        out += QStringLiteral("DUE:") + due.toUTC().toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'")) + QStringLiteral("\r\n");
    const int priority = task.value(QStringLiteral("priority")).toInt();
    out += QStringLiteral("PRIORITY:") + QString::number(priority >= 2 ? 1 : (priority <= 0 ? 9 : 5)) + QStringLiteral("\r\n");
    if (task.value(QStringLiteral("completed")).toBool()) {
        out += QStringLiteral("STATUS:COMPLETED\r\n");
        QDateTime completed = variantTime(task.value(QStringLiteral("completedAt")));
        if (!completed.isValid())
            completed = QDateTime::currentDateTime();
        out += QStringLiteral("COMPLETED:") + completed.toUTC().toString(QStringLiteral("yyyyMMdd'T'HHmmss'Z'")) + QStringLiteral("\r\n");
    } else {
        out += QStringLiteral("STATUS:NEEDS-ACTION\r\n");
    }
    out += QStringLiteral("END:VTODO\r\n");
    out += QStringLiteral("END:VCALENDAR\r\n");
    return out;
}

} // namespace Dearline
