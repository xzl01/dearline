#include "core/MailStore.h"
#include "core/SeedData.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <algorithm>

namespace Dearline {

namespace {

const QString kDefaultSignature = QStringLiteral("-- \n见信团队\nme@dearline.app");

bool accepts(const Mail &m, const QString &folder, bool unreadOnly, const SearchQuery &query)
{
    const bool searching = !query.isEmpty();
    if (searching) {
        if (query.folder.isEmpty()
            && (m.folder == QStringLiteral("trash") || m.folder == QStringLiteral("spam")))
            return false;
    } else if (folder == QStringLiteral("starred")) {
        if (!m.starred || m.folder == QStringLiteral("trash") || m.folder == QStringLiteral("spam"))
            return false;
    } else if (folder.startsWith(QStringLiteral("label:"))) {
        if (!m.labels.contains(folder.mid(6)))
            return false;
    } else if (!folder.isEmpty() && folder != QStringLiteral("all")) {
        if (m.folder != folder)
            return false;
    }
    if (unreadOnly && !m.unread)
        return false;
    return query.matches(m);
}

bool mailLess(const Mail &a, const Mail &b, int mode)
{
    switch (mode) {
    case 1:
        if (a.date == b.date)
            return a.id < b.id;
        return a.date < b.date;
    case 2: {
        const int c = QString::localeAwareCompare(a.fromName, b.fromName);
        if (c != 0)
            return c < 0;
        return a.date > b.date;
    }
    case 3: {
        const int c = QString::localeAwareCompare(a.subject, b.subject);
        if (c != 0)
            return c < 0;
        return a.date > b.date;
    }
    default:
        if (a.date == b.date)
            return a.id > b.id;
        return a.date > b.date;
    }
}

QString quoteBody(const QString &body)
{
    QString out;
    const QStringList lines = body.split(QLatin1Char('\n'));
    for (const QString &line : lines)
        out += QStringLiteral("> ") + line + QLatin1Char('\n');
    return out.trimmed();
}

QString subjectWithPrefix(const QString &subject, const QString &prefix)
{
    const QStringList existing = {QStringLiteral("Re:"), QStringLiteral("Fwd:"), QStringLiteral("Fw:")};
    for (const QString &p : existing) {
        if (subject.startsWith(p, Qt::CaseInsensitive))
            return subject;
    }
    return prefix + QLatin1Char(' ') + subject;
}

QList<Attachment> cleanAttachments(const QList<Attachment> &attachments)
{
    QList<Attachment> out;
    for (const Attachment &a : attachments) {
        if (!a.name.trimmed().isEmpty())
            out << a;
    }
    return out;
}

} // namespace

MailStore::MailStore(QObject *parent)
    : QObject(parent)
{
    m_model = new MailListModel(this);
    m_signature = kDefaultSignature;
}

MailStore::~MailStore()
{
    close();
}

bool MailStore::open(const QString &dataDir, QString *error)
{
    close();
    m_dataDir = dataDir;
    QDir dir(dataDir);
    if (!dir.exists() && !dir.mkpath(QStringLiteral("."))) {
        if (error)
            *error = QStringLiteral("无法创建数据目录: %1").arg(dataDir);
        return false;
    }

    m_connectionName = QStringLiteral("dearline_%1").arg(reinterpret_cast<quintptr>(this));
    m_db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
    m_db.setDatabaseName(dir.filePath(QStringLiteral("mail.db")));
    if (!m_db.open()) {
        if (error)
            *error = QStringLiteral("无法打开数据库: %1").arg(m_db.lastError().text());
        return false;
    }

    QSqlQuery pragma(m_db);
    pragma.exec(QStringLiteral("PRAGMA journal_mode=WAL"));
    QSqlQuery schema(m_db);
    if (!schema.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS mails (id TEXT PRIMARY KEY, data TEXT NOT NULL)"))) {
        if (error)
            *error = schema.lastError().text();
        return false;
    }
    schema.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS meta (key TEXT PRIMARY KEY, value TEXT)"));
    schema.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS labels (id TEXT PRIMARY KEY, name TEXT NOT NULL, sort INTEGER DEFAULT 0)"));

    loadLabels();
    loadSettings();
    loadAll();
    if (m_mails.isEmpty()) {
        m_mails = buildSeed();
        for (const Mail &m : m_mails)
            saveMail(m);
    }
    rebuild();
    return true;
}

void MailStore::close()
{
    if (m_db.isOpen())
        m_db.close();
    m_db = QSqlDatabase();
    if (!m_connectionName.isEmpty()) {
        QSqlDatabase::removeDatabase(m_connectionName);
        m_connectionName.clear();
    }
}

void MailStore::loadAll()
{
    m_mails.clear();
    QSqlQuery query(m_db);
    query.setForwardOnly(true);
    if (!query.exec(QStringLiteral("SELECT data FROM mails")))
        return;
    while (query.next()) {
        const QJsonObject obj = QJsonDocument::fromJson(query.value(0).toString().toUtf8()).object();
        const Mail m = Mail::fromJson(obj);
        if (!m.id.isEmpty())
            m_mails << m;
    }
}

void MailStore::loadLabels()
{
    m_labels.clear();
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral("SELECT id, name FROM labels ORDER BY sort, name")))
        return;
    while (query.next())
        m_labels.append({query.value(0).toString(), query.value(1).toString()});

    if (m_labels.isEmpty()) {
        const QVector<QPair<QString, QString>> defaults = {
            {QStringLiteral("project"), QStringLiteral("项目")},
            {QStringLiteral("subscription"), QStringLiteral("订阅")},
        };
        QSqlQuery insert(m_db);
        insert.prepare(QStringLiteral("INSERT INTO labels (id, name, sort) VALUES (?, ?, ?)"));
        int sort = 0;
        for (const auto &label : defaults) {
            insert.bindValue(0, label.first);
            insert.bindValue(1, label.second);
            insert.bindValue(2, sort++);
            insert.exec();
            m_labels.append(label);
        }
    }
}

void MailStore::loadSettings()
{
    const QString threaded = meta(QStringLiteral("threaded"));
    m_threaded = threaded == QStringLiteral("1");
    m_sortMode = meta(QStringLiteral("sort"), QStringLiteral("0")).toInt();
    m_signature = meta(QStringLiteral("signature"), kDefaultSignature);
}

QString MailStore::meta(const QString &key, const QString &defaultValue) const
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("SELECT value FROM meta WHERE key = ?"));
    query.addBindValue(key);
    if (query.exec() && query.next())
        return query.value(0).toString();
    return defaultValue;
}

void MailStore::setMeta(const QString &key, const QString &value)
{
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO meta (key, value) VALUES (?, ?)"));
    query.addBindValue(key);
    query.addBindValue(value);
    query.exec();
}

void MailStore::saveMail(const Mail &mail)
{
    if (!m_db.isOpen())
        return;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO mails (id, data) VALUES (?, ?)"));
    query.addBindValue(mail.id);
    query.addBindValue(QString::fromUtf8(QJsonDocument(mail.toJson()).toJson(QJsonDocument::Compact)));
    query.exec();
}

void MailStore::removeMailRow(const QString &id)
{
    if (!m_db.isOpen())
        return;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("DELETE FROM mails WHERE id = ?"));
    query.addBindValue(id);
    query.exec();
}

Mail *MailStore::findMail(const QString &id)
{
    for (Mail &m : m_mails) {
        if (m.id == id)
            return &m;
    }
    return nullptr;
}

const Mail *MailStore::findMail(const QString &id) const
{
    for (const Mail &m : m_mails) {
        if (m.id == id)
            return &m;
    }
    return nullptr;
}

bool MailStore::upsertInMemory(const Mail &mail)
{
    for (Mail &m : m_mails) {
        if (m.id == mail.id) {
            m = mail;
            return true;
        }
    }
    m_mails << mail;
    return true;
}

QString MailStore::newId(const QString &prefix) const
{
    QString id;
    do {
        id = prefix + QLatin1Char('-')
            + QString::number(QDateTime::currentMSecsSinceEpoch(), 36)
            + QLatin1Char('-') + QUuid::createUuid().toString(QUuid::WithoutBraces).left(4);
    } while (findMail(id));
    return id;
}

QHash<QString, QString> MailStore::labelNames() const
{
    QHash<QString, QString> names;
    for (const auto &label : m_labels)
        names.insert(label.first, label.second);
    return names;
}

SearchQuery MailStore::normalizeQuery(SearchQuery query) const
{
    if (query.label.isEmpty())
        return query;
    bool isId = false;
    for (const auto &label : m_labels) {
        if (label.first == query.label) {
            isId = true;
            break;
        }
    }
    if (isId)
        return query;
    for (const auto &label : m_labels) {
        if (label.second.compare(query.label, Qt::CaseInsensitive) == 0) {
            query.label = label.first;
            break;
        }
    }
    return query;
}

QVariantMap MailStore::enrich(QVariantMap map, const Mail &mail) const
{
    QStringList names;
    for (const QString &l : mail.labels)
        names << labelName(l);
    map.insert(QStringLiteral("labelNames"), names);
    map.insert(QStringLiteral("threadId"), mail.threadId.isEmpty() ? mail.id : mail.threadId);
    return map;
}

void MailStore::rebuild()
{
    QVector<Mail> filtered;
    filtered.reserve(m_mails.size());
    const SearchQuery parsed = normalizeQuery(SearchQuery::parse(m_query));
    for (const Mail &m : m_mails) {
        if (accepts(m, m_folder, m_unreadOnly, parsed))
            filtered << m;
    }

    QVector<MailListModel::Row> rows;
    if (!m_threaded) {
        std::sort(filtered.begin(), filtered.end(), [this](const Mail &a, const Mail &b) {
            return mailLess(a, b, m_sortMode);
        });
        for (const Mail &m : filtered) {
            MailListModel::Row row;
            row.mail = m;
            row.threadCount = 1;
            row.threadUnread = m.unread ? 1 : 0;
            row.threadIds = {m.id};
            rows << row;
        }
    } else {
        std::sort(filtered.begin(), filtered.end(), [](const Mail &a, const Mail &b) {
            return mailLess(a, b, 0);
        });
        QHash<QString, int> byThread;
        for (const Mail &m : filtered) {
            const QString key = m.threadId.isEmpty() ? m.id : m.threadId;
            auto it = byThread.find(key);
            if (it == byThread.end()) {
                MailListModel::Row row;
                row.mail = m;
                row.threadCount = 1;
                row.threadUnread = m.unread ? 1 : 0;
                row.threadIds = {m.id};
                rows << row;
                byThread.insert(key, int(rows.size()) - 1);
            } else {
                MailListModel::Row &row = rows[*it];
                ++row.threadCount;
                row.threadUnread += m.unread ? 1 : 0;
                row.threadIds << m.id;
            }
        }
        std::sort(rows.begin(), rows.end(), [this](const MailListModel::Row &a, const MailListModel::Row &b) {
            return mailLess(a.mail, b.mail, m_sortMode);
        });
    }

    m_model->setRows(rows, labelNames());
    emit changed();
}

void MailStore::setFolder(const QString &folder)
{
    setFilter(folder, m_unreadOnly, QString());
}

void MailStore::setUnreadOnly(bool unreadOnly)
{
    setFilter(m_folder, unreadOnly, m_query);
}

void MailStore::setQuery(const QString &query)
{
    setFilter(m_folder, m_unreadOnly, query);
}

void MailStore::setFilter(const QString &folder, bool unreadOnly, const QString &query)
{
    const QString newFolder = folder.isEmpty() ? QStringLiteral("inbox") : folder;
    if (m_folder == newFolder && m_unreadOnly == unreadOnly && m_query == query)
        return;
    m_folder = newFolder;
    m_unreadOnly = unreadOnly;
    m_query = query;
    emit filterChanged();
    rebuild();
}

void MailStore::setThreaded(bool threaded)
{
    if (m_threaded == threaded)
        return;
    m_threaded = threaded;
    setMeta(QStringLiteral("threaded"), threaded ? QStringLiteral("1") : QStringLiteral("0"));
    emit viewChanged();
    rebuild();
}

void MailStore::setSortMode(int mode)
{
    const int clamped = qBound(0, mode, 3);
    if (m_sortMode == clamped)
        return;
    m_sortMode = clamped;
    setMeta(QStringLiteral("sort"), QString::number(clamped));
    emit viewChanged();
    rebuild();
}

void MailStore::setView(bool threaded, int sortMode)
{
    const int clamped = qBound(0, sortMode, 3);
    if (m_threaded == threaded && m_sortMode == clamped)
        return;
    m_threaded = threaded;
    m_sortMode = clamped;
    setMeta(QStringLiteral("threaded"), threaded ? QStringLiteral("1") : QStringLiteral("0"));
    setMeta(QStringLiteral("sort"), QString::number(clamped));
    emit viewChanged();
    rebuild();
}

QString MailStore::listTitle() const
{
    if (!m_query.trimmed().isEmpty())
        return QStringLiteral("搜索结果");
    if (m_folder.startsWith(QStringLiteral("label:")))
        return labelName(m_folder.mid(6));
    return folderDisplayName(m_folder);
}

int MailStore::folderCount(const QString &folder) const
{
    int n = 0;
    for (const Mail &m : m_mails) {
        if (m.folder == folder)
            ++n;
    }
    return n;
}

int MailStore::inboxUnread() const
{
    int n = 0;
    for (const Mail &m : m_mails) {
        if (m.folder == QStringLiteral("inbox") && m.unread)
            ++n;
    }
    return n;
}

QString MailStore::labelName(const QString &id) const
{
    for (const auto &label : m_labels) {
        if (label.first == id)
            return label.second;
    }
    return labelDisplayName(id);
}

QVariantList MailStore::labels() const
{
    QVariantList out;
    for (const auto &label : m_labels) {
        int count = 0;
        for (const Mail &m : m_mails) {
            if (m.labels.contains(label.first))
                ++count;
        }
        out << QVariantMap{{QStringLiteral("id"), label.first},
                           {QStringLiteral("name"), label.second},
                           {QStringLiteral("count"), count}};
    }
    return out;
}

QVariantList MailStore::folderList() const
{
    auto make = [](const QString &id, const QString &name, const QString &icon,
                   int count, int badge, const QString &kind) {
        QVariantMap map;
        map.insert(QStringLiteral("id"), id);
        map.insert(QStringLiteral("name"), name);
        map.insert(QStringLiteral("icon"), icon);
        map.insert(QStringLiteral("count"), count);
        map.insert(QStringLiteral("badge"), badge);
        map.insert(QStringLiteral("kind"), kind);
        return map;
    };

    int starred = 0;
    int drafts = 0;
    int sent = 0;
    int archiveCount = 0;
    for (const Mail &m : m_mails) {
        if (m.starred && m.folder != QStringLiteral("trash") && m.folder != QStringLiteral("spam"))
            ++starred;
        if (m.folder == QStringLiteral("drafts")) ++drafts;
        if (m.folder == QStringLiteral("sent")) ++sent;
        if (m.folder == QStringLiteral("archive")) ++archiveCount;
    }

    QVariantList list;
    list << make(QStringLiteral("inbox"), QStringLiteral("收件箱"), QStringLiteral("inbox"),
                 folderCount(QStringLiteral("inbox")), inboxUnread(), QStringLiteral("folder"));
    list << make(QStringLiteral("starred"), QStringLiteral("星标邮件"), QStringLiteral("star"),
                 starred, 0, QStringLiteral("folder"));
    list << make(QStringLiteral("drafts"), QStringLiteral("草稿箱"), QStringLiteral("draft"),
                 drafts, 0, QStringLiteral("folder"));
    list << make(QStringLiteral("sent"), QStringLiteral("已发送"), QStringLiteral("send"),
                 sent, 0, QStringLiteral("folder"));
    list << make(QStringLiteral("archive"), QStringLiteral("归档"), QStringLiteral("archive"),
                 archiveCount, 0, QStringLiteral("folder"));
    list << make(QStringLiteral("spam"), QStringLiteral("垃圾邮件"), QStringLiteral("alert"),
                 0, 0, QStringLiteral("folder"));

    for (const auto &label : m_labels) {
        int count = 0;
        for (const Mail &m : m_mails) {
            if (m.labels.contains(label.first))
                ++count;
        }
        list << make(QStringLiteral("label:") + label.first, label.second,
                     QStringLiteral("folder"), count, 0, QStringLiteral("label"));
    }
    return list;
}

QVariantList MailStore::list(const QString &folder, bool unreadOnly, const QString &query,
                             int limit, int offset) const
{
    const SearchQuery parsed = normalizeQuery(SearchQuery::parse(query));
    QVector<Mail> filtered;
    for (const Mail &m : m_mails) {
        if (accepts(m, folder, unreadOnly, parsed))
            filtered << m;
    }
    std::sort(filtered.begin(), filtered.end(), [](const Mail &a, const Mail &b) {
        return mailLess(a, b, 0);
    });
    QHash<QString, int> threadCounts;
    QHash<QString, int> threadUnread;
    for (const Mail &m : std::as_const(filtered)) {
        const QString threadKey = m.threadId.isEmpty() ? m.id : m.threadId;
        threadCounts[threadKey] += 1;
        if (m.unread)
            threadUnread[threadKey] += 1;
    }

    QVariantList out;
    for (int i = qMax(0, offset); i < filtered.size(); ++i) {
        if (limit > 0 && out.size() >= limit)
            break;
        const Mail &m = filtered.at(i);
        QVariantMap map = enrich(m.toJson().toVariantMap(), m);
        map.remove(QStringLiteral("body"));
        const QString threadKey = m.threadId.isEmpty() ? m.id : m.threadId;
        map.insert(QStringLiteral("threadCount"), threadCounts.value(threadKey));
        map.insert(QStringLiteral("threadUnread"), threadUnread.value(threadKey));
        out << map;
    }
    return out;
}

QVariantList MailStore::searchMails(const QString &query, int limit) const
{
    return list(QStringLiteral("all"), false, query, limit, 0);
}

QVariantMap MailStore::mail(const QString &id) const
{
    const Mail *m = findMail(id);
    if (!m)
        return {};
    QVariantMap map = enrich(m->toJson().toVariantMap(), *m);
    map.insert(QStringLiteral("toText"), m->to.join(QStringLiteral(", ")));
    return map;
}

QVariantList MailStore::threadMails(const QString &id) const
{
    const Mail *m = findMail(id);
    if (!m)
        return {};
    const QString key = m->threadId.isEmpty() ? m->id : m->threadId;
    QVector<Mail> messages;
    for (const Mail &other : m_mails) {
        const QString otherKey = other.threadId.isEmpty() ? other.id : other.threadId;
        if (otherKey == key && other.folder != QStringLiteral("trash") && other.folder != QStringLiteral("spam"))
            messages << other;
    }
    std::sort(messages.begin(), messages.end(), [](const Mail &a, const Mail &b) {
        return a.date < b.date;
    });
    QVariantList out;
    for (const Mail &message : messages) {
        out << QVariantMap{{QStringLiteral("id"), message.id},
                           {QStringLiteral("fromName"), message.fromName},
                           {QStringLiteral("avatar"), message.avatarText()},
                           {QStringLiteral("subject"), message.subject},
                           {QStringLiteral("dateLabel"), message.dateLabel()},
                           {QStringLiteral("folder"), message.folder},
                           {QStringLiteral("unread"), message.unread},
                           {QStringLiteral("selected"), message.id == id}};
    }
    return out;
}

bool MailStore::contains(const QString &id) const
{
    return findMail(id) != nullptr;
}

void MailStore::recordActivity(const QString &actor, const QString &action, const QString &summary,
                               bool undoable)
{
    QVariantMap entry;
    entry.insert(QStringLiteral("id"), QStringLiteral("a-%1").arg(++m_activitySeq));
    entry.insert(QStringLiteral("at"), QDateTime::currentDateTime().toString(Qt::ISODate));
    entry.insert(QStringLiteral("time"), QTime::currentTime().toString(QStringLiteral("HH:mm")));
    entry.insert(QStringLiteral("actor"), actor);
    entry.insert(QStringLiteral("action"), action);
    entry.insert(QStringLiteral("summary"), summary);
    entry.insert(QStringLiteral("undoable"), undoable);
    m_activities.prepend(entry);
    while (m_activities.size() > 100)
        m_activities.removeLast();
    emit activity(entry);
}

void MailStore::notifyCounts()
{
    emit countsChanged();
}

void MailStore::pushUndo(UndoRecord record)
{
    m_undo.append(record);
    while (m_undo.size() > 30)
        m_undo.removeFirst();
}

QString MailStore::undoLabel() const
{
    return m_undo.isEmpty() ? QString() : m_undo.last().label;
}

bool MailStore::undoLast(const QString &actor, QString *summary)
{
    Q_UNUSED(actor)
    if (m_undo.isEmpty())
        return false;
    const UndoRecord record = m_undo.takeLast();
    for (const QString &id : record.created) {
        for (int i = m_mails.size() - 1; i >= 0; --i) {
            if (m_mails.at(i).id == id) {
                m_mails.removeAt(i);
                break;
            }
        }
        removeMailRow(id);
    }
    for (const Mail &m : record.before) {
        upsertInMemory(m);
        saveMail(m);
        emit mailUpdated(m.id);
    }
    rebuild();
    notifyCounts();
    recordActivity(actor, QStringLiteral("undo"), QStringLiteral("已撤销：%1").arg(record.label));
    if (summary)
        *summary = record.label;
    return true;
}

bool MailStore::archive(const QStringList &ids, const QString &actor)
{
    QVector<Mail> before;
    QStringList changed;
    for (const QString &id : ids) {
        Mail *m = findMail(id);
        if (!m || m->folder == QStringLiteral("archive") || m->folder == QStringLiteral("trash"))
            continue;
        before << *m;
        m->folder = QStringLiteral("archive");
        saveMail(*m);
        emit mailUpdated(m->id);
        changed << m->id;
    }
    if (changed.isEmpty())
        return false;
    UndoRecord rec;
    rec.label = QStringLiteral("归档 %1 封邮件").arg(changed.size());
    rec.actor = actor;
    rec.action = QStringLiteral("archive");
    rec.before = before;
    pushUndo(rec);
    rebuild();
    notifyCounts();
    recordActivity(actor, QStringLiteral("archive"),
                   changed.size() == 1 ? QStringLiteral("已归档 1 封邮件")
                                       : QStringLiteral("已归档 %1 封邮件").arg(changed.size()));
    return true;
}

bool MailStore::trash(const QStringList &ids, const QString &actor)
{
    QVector<Mail> before;
    QStringList changed;
    for (const QString &id : ids) {
        Mail *m = findMail(id);
        if (!m || m->folder == QStringLiteral("trash"))
            continue;
        before << *m;
        m->folder = QStringLiteral("trash");
        saveMail(*m);
        emit mailUpdated(m->id);
        changed << m->id;
    }
    if (changed.isEmpty())
        return false;
    UndoRecord rec;
    rec.label = QStringLiteral("删除 %1 封邮件").arg(changed.size());
    rec.actor = actor;
    rec.action = QStringLiteral("trash");
    rec.before = before;
    pushUndo(rec);
    rebuild();
    notifyCounts();
    recordActivity(actor, QStringLiteral("trash"),
                   changed.size() == 1 ? QStringLiteral("已删除 1 封邮件")
                                       : QStringLiteral("已删除 %1 封邮件").arg(changed.size()));
    return true;
}

bool MailStore::move(const QStringList &ids, const QString &folder, const QString &actor)
{
    static const QStringList validFolders = {
        QStringLiteral("inbox"), QStringLiteral("drafts"), QStringLiteral("sent"),
        QStringLiteral("archive"), QStringLiteral("trash"), QStringLiteral("spam")
    };
    if (!validFolders.contains(folder))
        return false;
    QVector<Mail> before;
    QStringList changed;
    for (const QString &id : ids) {
        Mail *m = findMail(id);
        if (!m || m->folder == folder)
            continue;
        before << *m;
        m->folder = folder;
        saveMail(*m);
        emit mailUpdated(m->id);
        changed << m->id;
    }
    if (changed.isEmpty())
        return false;
    UndoRecord rec;
    rec.label = QStringLiteral("移动到「%1」").arg(folderDisplayName(folder));
    rec.actor = actor;
    rec.action = QStringLiteral("move");
    rec.before = before;
    pushUndo(rec);
    rebuild();
    notifyCounts();
    recordActivity(actor, QStringLiteral("move"),
                   QStringLiteral("已将 %1 封邮件移动到「%2」").arg(changed.size()).arg(folderDisplayName(folder)));
    return true;
}

bool MailStore::star(const QStringList &ids, bool starred, const QString &actor)
{
    QVector<Mail> before;
    QStringList changed;
    for (const QString &id : ids) {
        Mail *m = findMail(id);
        if (!m || m->starred == starred)
            continue;
        before << *m;
        m->starred = starred;
        saveMail(*m);
        emit mailUpdated(m->id);
        changed << m->id;
    }
    if (changed.isEmpty())
        return false;
    UndoRecord rec;
    rec.label = starred ? QStringLiteral("加星标") : QStringLiteral("取消星标");
    rec.actor = actor;
    rec.action = QStringLiteral("star");
    rec.before = before;
    pushUndo(rec);
    rebuild();
    notifyCounts();
    recordActivity(actor, QStringLiteral("star"),
                   starred ? QStringLiteral("已加星标") : QStringLiteral("已取消星标"));
    return true;
}

bool MailStore::markRead(const QStringList &ids, bool read, const QString &actor)
{
    QVector<Mail> before;
    QStringList changed;
    for (const QString &id : ids) {
        Mail *m = findMail(id);
        if (!m || m->unread == !read)
            continue;
        before << *m;
        m->unread = !read;
        saveMail(*m);
        emit mailUpdated(m->id);
        changed << m->id;
    }
    if (changed.isEmpty())
        return false;
    UndoRecord rec;
    rec.label = read ? QStringLiteral("标为已读") : QStringLiteral("标为未读");
    rec.actor = actor;
    rec.action = QStringLiteral("mark_read");
    rec.before = before;
    pushUndo(rec);
    rebuild();
    notifyCounts();
    recordActivity(actor, QStringLiteral("mark_read"),
                   read ? QStringLiteral("已标为已读") : QStringLiteral("已标为未读"));
    return true;
}

bool MailStore::hasLabel(const QString &id) const
{
    for (const auto &label : m_labels) {
        if (label.first == id)
            return true;
    }
    return false;
}

bool MailStore::setLabel(const QString &id, const QString &label, bool add, const QString &actor)
{
    Mail *m = findMail(id);
    if (!m || !hasLabel(label))
        return false;
    if (add == m->labels.contains(label))
        return false;
    UndoRecord rec;
    rec.label = add ? QStringLiteral("添加标签") : QStringLiteral("移除标签");
    rec.actor = actor;
    rec.action = QStringLiteral("label");
    rec.before = {*m};
    if (add)
        m->labels << label;
    else
        m->labels.removeAll(label);
    saveMail(*m);
    pushUndo(rec);
    rebuild();
    notifyCounts();
    emit mailUpdated(m->id);
    recordActivity(actor, QStringLiteral("label"),
                   QStringLiteral("%1标签「%2」").arg(add ? QStringLiteral("已添加") : QStringLiteral("已移除"),
                                               labelName(label)));
    return true;
}

QString MailStore::createLabel(const QString &name, const QString &actor)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return {};
    for (const auto &label : m_labels) {
        if (label.second.compare(trimmed, Qt::CaseInsensitive) == 0)
            return label.first;
    }
    const QString id = QStringLiteral("l-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    QSqlQuery insert(m_db);
    insert.prepare(QStringLiteral("INSERT INTO labels (id, name, sort) VALUES (?, ?, ?)"));
    insert.addBindValue(id);
    insert.addBindValue(trimmed);
    insert.addBindValue(int(m_labels.size()));
    if (!insert.exec())
        return {};
    m_labels.append({id, trimmed});
    notifyCounts();
    recordActivity(actor, QStringLiteral("label_create"),
                   QStringLiteral("新建标签「%1」").arg(trimmed), false);
    return id;
}

bool MailStore::deleteLabel(const QString &id, const QString &actor)
{
    QString name;
    for (int i = 0; i < m_labels.size(); ++i) {
        if (m_labels.at(i).first == id) {
            name = m_labels.at(i).second;
            m_labels.removeAt(i);
            break;
        }
    }
    if (name.isEmpty())
        return false;

    QSqlQuery remove(m_db);
    remove.prepare(QStringLiteral("DELETE FROM labels WHERE id = ?"));
    remove.addBindValue(id);
    remove.exec();

    for (Mail &m : m_mails) {
        if (m.labels.removeAll(id) > 0) {
            saveMail(m);
            emit mailUpdated(m.id);
        }
    }
    if (m_folder == QStringLiteral("label:") + id) {
        m_folder = QStringLiteral("inbox");
        emit filterChanged();
    }
    rebuild();
    notifyCounts();
    recordActivity(actor, QStringLiteral("label_delete"),
                   QStringLiteral("删除标签「%1」").arg(name), false);
    return true;
}

bool MailStore::deleteForever(const QStringList &ids, const QString &actor)
{
    QVector<Mail> before;
    for (const QString &id : ids) {
        const Mail *m = findMail(id);
        if (m)
            before << *m;
    }
    if (before.isEmpty())
        return false;
    for (const Mail &m : before) {
        for (int i = m_mails.size() - 1; i >= 0; --i) {
            if (m_mails.at(i).id == m.id) {
                m_mails.removeAt(i);
                break;
            }
        }
        removeMailRow(m.id);
    }
    UndoRecord rec;
    rec.label = QStringLiteral("永久删除 %1 封邮件").arg(before.size());
    rec.actor = actor;
    rec.action = QStringLiteral("delete");
    rec.before = before;
    pushUndo(rec);
    rebuild();
    notifyCounts();
    recordActivity(actor, QStringLiteral("delete"),
                   QStringLiteral("已永久删除 %1 封邮件").arg(before.size()));
    return true;
}

QString MailStore::buildSource(const Mail &m) const
{
    QString source;
    source += QStringLiteral("From: %1 <%2>\n").arg(m.fromName, m.fromEmail);
    source += QStringLiteral("To: %1\n").arg(m.to.join(QStringLiteral(", ")));
    if (!m.cc.isEmpty())
        source += QStringLiteral("Cc: %1\n").arg(m.cc.join(QStringLiteral(", ")));
    source += QStringLiteral("Subject: %1\n").arg(m.subject);
    source += QStringLiteral("Date: %1\n").arg(m.date.toString(Qt::RFC2822Date));
    source += QStringLiteral("Message-ID: <%1@dearline.local>\n").arg(m.id);
    source += QStringLiteral("X-Dearline-Folder: %1\n").arg(m.folder);
    if (!m.labels.isEmpty()) {
        QStringList names;
        for (const QString &l : m.labels)
            names << labelName(l);
        source += QStringLiteral("X-Dearline-Labels: %1\n").arg(names.join(QStringLiteral(", ")));
    }
    for (const Attachment &a : m.attachments) {
        source += QStringLiteral("X-Dearline-Attachment: %1 (%2)\n").arg(a.name, a.sizeLabel());
    }
    source += QLatin1Char('\n');
    source += m.body;
    return source;
}

QString MailStore::source(const QString &id) const
{
    const Mail *m = findMail(id);
    return m ? buildSource(*m) : QString();
}

bool MailStore::exportEml(const QString &id, const QString &path, QString *error) const
{
    const Mail *m = findMail(id);
    if (!m) {
        if (error)
            *error = QStringLiteral("找不到邮件: %1").arg(id);
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("无法写入: %1").arg(path);
        return false;
    }
    file.write(buildSource(*m).toUtf8());
    file.close();
    return true;
}

QString MailStore::send(const QStringList &to, const QString &subject, const QString &body,
                        const QString &actor, QString *error)
{
    return send(to, subject, body, {}, actor, error);
}

QString MailStore::send(const QStringList &to, const QString &subject, const QString &body,
                        const QList<Attachment> &attachments, const QString &actor, QString *error)
{
    QStringList recipients;
    for (const QString &r : to) {
        const QString t = r.trimmed();
        if (!t.isEmpty())
            recipients << t;
    }
    if (recipients.isEmpty()) {
        if (error)
            *error = QStringLiteral("收件人不能为空");
        return {};
    }

    Mail m;
    m.id = newId(QStringLiteral("m"));
    m.threadId = m.id;
    m.fromName = QStringLiteral("我");
    m.fromEmail = QStringLiteral("me@dearline.app");
    m.to = recipients;
    m.subject = subject.trimmed().isEmpty() ? QStringLiteral("(无主题)") : subject.trimmed();
    m.body = body;
    m.date = QDateTime::currentDateTime();
    m.folder = QStringLiteral("sent");
    m.avatar = QStringLiteral("我");
    m.attachments = cleanAttachments(attachments);

    upsertInMemory(m);
    saveMail(m);
    UndoRecord rec;
    rec.label = QStringLiteral("发送邮件");
    rec.actor = actor;
    rec.action = QStringLiteral("send");
    rec.created = {m.id};
    pushUndo(rec);
    rebuild();
    notifyCounts();
    recordActivity(actor, QStringLiteral("send"),
                   QStringLiteral("已发送邮件给 %1").arg(recipients.join(QStringLiteral("、"))));
    return m.id;
}

QString MailStore::sendDraft(const QString &draftId, const QStringList &to, const QString &subject,
                             const QString &body, const QList<Attachment> &attachments,
                             const QString &actor, QString *error)
{
    Mail *draft = findMail(draftId);
    if (!draft) {
        if (error)
            *error = QStringLiteral("找不到草稿: %1").arg(draftId);
        return {};
    }
    QStringList recipients;
    for (const QString &r : to) {
        const QString t = r.trimmed();
        if (!t.isEmpty())
            recipients << t;
    }
    if (recipients.isEmpty()) {
        if (error)
            *error = QStringLiteral("收件人不能为空");
        return {};
    }

    const Mail before = *draft;
    draft->to = recipients;
    draft->subject = subject.trimmed().isEmpty() ? QStringLiteral("(无主题)") : subject.trimmed();
    draft->body = body;
    draft->date = QDateTime::currentDateTime();
    draft->folder = QStringLiteral("sent");
    draft->attachments = cleanAttachments(attachments);
    saveMail(*draft);

    UndoRecord rec;
    rec.label = QStringLiteral("发送草稿");
    rec.actor = actor;
    rec.action = QStringLiteral("send");
    rec.before = {before};
    pushUndo(rec);
    rebuild();
    notifyCounts();
    recordActivity(actor, QStringLiteral("send"),
                   QStringLiteral("已发送草稿「%1」").arg(draft->subject));
    return draft->id;
}

QString MailStore::reply(const QString &id, const QString &body, bool replyAll,
                         const QString &actor, QString *error)
{
    const Mail *found = findMail(id);
    if (!found) {
        if (error)
            *error = QStringLiteral("找不到原邮件: %1").arg(id);
        return {};
    }
    // Copy: upserting the new reply may reallocate the mail vector.
    const Mail original = *found;
    Mail replyMail;
    replyMail.id = newId(QStringLiteral("m"));
    replyMail.threadId = original.threadId.isEmpty() ? original.id : original.threadId;
    replyMail.fromName = QStringLiteral("我");
    replyMail.fromEmail = QStringLiteral("me@dearline.app");
    replyMail.to = {QStringLiteral("%1 <%2>").arg(original.fromName, original.fromEmail)};
    if (replyAll) {
        for (const QString &r : original.to) {
            if (!r.contains(QStringLiteral("me@dearline.app")) && !replyMail.to.contains(r))
                replyMail.to << r;
        }
    }
    replyMail.subject = subjectWithPrefix(original.subject, QStringLiteral("Re:"));
    replyMail.body = body;
    if (!replyMail.body.endsWith(QLatin1Char('\n')))
        replyMail.body += QLatin1Char('\n');
    replyMail.body += QStringLiteral("\n------------------\n在 %1，%2 写道：\n%3")
                          .arg(original.dateLabel(), original.fromName, quoteBody(original.body));
    replyMail.date = QDateTime::currentDateTime();
    replyMail.folder = QStringLiteral("sent");
    replyMail.avatar = QStringLiteral("我");

    upsertInMemory(replyMail);
    saveMail(replyMail);
    if (original.unread) {
        Mail updated = original;
        updated.unread = false;
        upsertInMemory(updated);
        saveMail(updated);
        emit mailUpdated(updated.id);
    }
    UndoRecord rec;
    rec.label = QStringLiteral("回复邮件");
    rec.actor = actor;
    rec.action = QStringLiteral("reply");
    rec.created = {replyMail.id};
    if (original.unread)
        rec.before = {original};
    pushUndo(rec);
    rebuild();
    notifyCounts();
    recordActivity(actor, QStringLiteral("reply"),
                   QStringLiteral("已回复「%1」").arg(original.subject));
    return replyMail.id;
}

QString MailStore::forward(const QString &id, const QStringList &to, const QString &body,
                           const QString &actor, QString *error)
{
    const Mail *found = findMail(id);
    if (!found) {
        if (error)
            *error = QStringLiteral("找不到原邮件: %1").arg(id);
        return {};
    }
    const Mail original = *found;
    QStringList recipients;
    for (const QString &r : to) {
        if (!r.trimmed().isEmpty())
            recipients << r.trimmed();
    }
    if (recipients.isEmpty()) {
        if (error)
            *error = QStringLiteral("收件人不能为空");
        return {};
    }
    Mail fwd;
    fwd.id = newId(QStringLiteral("m"));
    fwd.threadId = fwd.id;
    fwd.fromName = QStringLiteral("我");
    fwd.fromEmail = QStringLiteral("me@dearline.app");
    fwd.to = recipients;
    fwd.subject = subjectWithPrefix(original.subject, QStringLiteral("Fwd:"));
    fwd.body = body;
    if (!fwd.body.isEmpty() && !fwd.body.endsWith(QLatin1Char('\n')))
        fwd.body += QLatin1Char('\n');
    fwd.body += QStringLiteral("\n------------------ 转发邮件 ------------------\n");
    fwd.body += QStringLiteral("发件人：%1 <%2>\n时间：%3\n主题：%4\n\n%5")
                    .arg(original.fromName, original.fromEmail, original.dateLabel(),
                         original.subject, original.body);
    fwd.date = QDateTime::currentDateTime();
    fwd.folder = QStringLiteral("sent");
    fwd.avatar = QStringLiteral("我");
    fwd.attachments = original.attachments;

    upsertInMemory(fwd);
    saveMail(fwd);
    UndoRecord rec;
    rec.label = QStringLiteral("转发邮件");
    rec.actor = actor;
    rec.action = QStringLiteral("forward");
    rec.created = {fwd.id};
    pushUndo(rec);
    rebuild();
    notifyCounts();
    recordActivity(actor, QStringLiteral("forward"),
                   QStringLiteral("已转发「%1」").arg(original.subject));
    return fwd.id;
}

QString MailStore::saveDraft(const QString &draftId, const QStringList &to, const QString &subject,
                             const QString &body, const QString &actor)
{
    return saveDraft(draftId, to, subject, body, {}, actor);
}

QString MailStore::saveDraft(const QString &draftId, const QStringList &to, const QString &subject,
                             const QString &body, const QList<Attachment> &attachments,
                             const QString &actor)
{
    Mail *existing = draftId.isEmpty() ? nullptr : findMail(draftId);
    if (existing && existing->folder == QStringLiteral("drafts")) {
        const Mail before = *existing;
        existing->to = to;
        existing->subject = subject.trimmed().isEmpty() ? QStringLiteral("(无主题)") : subject.trimmed();
        existing->body = body;
        existing->date = QDateTime::currentDateTime();
        existing->attachments = cleanAttachments(attachments);
        saveMail(*existing);
        UndoRecord rec;
        rec.label = QStringLiteral("保存草稿");
        rec.actor = actor;
        rec.action = QStringLiteral("draft");
        rec.before = {before};
        pushUndo(rec);
        emit mailUpdated(existing->id);
        rebuild();
        notifyCounts();
        recordActivity(actor, QStringLiteral("draft"), QStringLiteral("已更新草稿"));
        return existing->id;
    }

    Mail m;
    m.id = newId(QStringLiteral("m"));
    m.threadId = m.id;
    m.fromName = QStringLiteral("我");
    m.fromEmail = QStringLiteral("me@dearline.app");
    m.to = to;
    m.subject = subject.trimmed().isEmpty() ? QStringLiteral("(无主题)") : subject.trimmed();
    m.body = body;
    m.date = QDateTime::currentDateTime();
    m.folder = QStringLiteral("drafts");
    m.avatar = QStringLiteral("我");
    m.attachments = cleanAttachments(attachments);
    upsertInMemory(m);
    saveMail(m);
    UndoRecord rec;
    rec.label = QStringLiteral("保存草稿");
    rec.actor = actor;
    rec.action = QStringLiteral("draft");
    rec.created = {m.id};
    pushUndo(rec);
    rebuild();
    notifyCounts();
    recordActivity(actor, QStringLiteral("draft"), QStringLiteral("已保存草稿"));
    return m.id;
}

void MailStore::setSignature(const QString &signature)
{
    if (m_signature == signature)
        return;
    m_signature = signature;
    setMeta(QStringLiteral("signature"), signature);
    emit signatureChanged();
}

} // namespace Dearline
