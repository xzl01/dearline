#include "core/MailStore.h"
#include "core/SeedData.h"

#include <QDateTime>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <algorithm>

namespace Dearline {

namespace {

bool accepts(const Mail &m, const QString &folder, bool unreadOnly, const QString &query)
{
    const QString q = query.trimmed();
    if (!q.isEmpty()) {
        if (m.folder == QStringLiteral("trash") || m.folder == QStringLiteral("spam"))
            return false;
        const QString haystack = m.subject + QLatin1Char('\n') + m.body + QLatin1Char('\n')
            + m.fromName + QLatin1Char('\n') + m.fromEmail + QLatin1Char('\n') + m.to.join(QLatin1Char(' '));
        if (!haystack.contains(q, Qt::CaseInsensitive))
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
    return true;
}

QString quoteBody(const QString &body)
{
    QString out;
    const QStringList lines = body.split(QLatin1Char('\n'));
    for (const QString &line : lines)
        out += QStringLiteral("> ") + line + QLatin1Char('\n');
    return out.trimmed();
}

QString subjectWithPrefix(const QString &subject, const QString &prefix, const QStringList &existing)
{
    for (const QString &p : existing) {
        if (subject.startsWith(p, Qt::CaseInsensitive))
            return subject;
    }
    return prefix + QLatin1Char(' ') + subject;
}

} // namespace

MailStore::MailStore(QObject *parent)
    : QObject(parent)
{
    m_model = new MailListModel(this);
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

void MailStore::rebuild()
{
    QVector<Mail> filtered;
    filtered.reserve(m_mails.size());
    for (const Mail &m : m_mails) {
        if (accepts(m, m_folder, m_unreadOnly, m_query))
            filtered << m;
    }
    std::sort(filtered.begin(), filtered.end(), [](const Mail &a, const Mail &b) {
        if (a.date == b.date)
            return a.id > b.id;
        return a.date > b.date;
    });
    m_model->setMails(filtered);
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

QString MailStore::listTitle() const
{
    if (!m_query.trimmed().isEmpty())
        return QStringLiteral("搜索结果");
    if (m_folder.startsWith(QStringLiteral("label:")))
        return labelDisplayName(m_folder.mid(6));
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
    int spamUnread = 0;
    int projectCount = 0;
    int subscriptionCount = 0;
    for (const Mail &m : m_mails) {
        if (m.starred && m.folder != QStringLiteral("trash") && m.folder != QStringLiteral("spam"))
            ++starred;
        if (m.folder == QStringLiteral("drafts")) ++drafts;
        if (m.folder == QStringLiteral("sent")) ++sent;
        if (m.folder == QStringLiteral("archive")) ++archiveCount;
        if (m.folder == QStringLiteral("spam") && m.unread) ++spamUnread;
        if (m.labels.contains(QStringLiteral("project"))) ++projectCount;
        if (m.labels.contains(QStringLiteral("subscription"))) ++subscriptionCount;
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
    list << make(QStringLiteral("label:project"), QStringLiteral("项目"), QStringLiteral("folder"),
                 projectCount, 0, QStringLiteral("label"));
    list << make(QStringLiteral("label:subscription"), QStringLiteral("订阅"), QStringLiteral("tag"),
                 subscriptionCount, 0, QStringLiteral("label"));
    return list;
}

QVariantList MailStore::list(const QString &folder, bool unreadOnly, const QString &query,
                             int limit, int offset) const
{
    QVector<Mail> filtered;
    for (const Mail &m : m_mails) {
        if (accepts(m, folder, unreadOnly, query))
            filtered << m;
    }
    std::sort(filtered.begin(), filtered.end(), [](const Mail &a, const Mail &b) {
        if (a.date == b.date)
            return a.id > b.id;
        return a.date > b.date;
    });
    QVariantList out;
    for (int i = qMax(0, offset); i < filtered.size(); ++i) {
        if (limit > 0 && out.size() >= limit)
            break;
        QVariantMap map = filtered.at(i).toJson().toVariantMap();
        map.remove(QStringLiteral("body"));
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
    QVariantMap map = m->toJson().toVariantMap();
    map.insert(QStringLiteral("toText"), m->to.join(QStringLiteral(", ")));
    return map;
}

bool MailStore::contains(const QString &id) const
{
    return findMail(id) != nullptr;
}

QStringList MailStore::allIds() const
{
    QStringList ids;
    for (const Mail &m : m_mails)
        ids << m.id;
    return ids;
}

void MailStore::recordActivity(const QString &actor, const QString &action, const QString &summary)
{
    QVariantMap entry;
    entry.insert(QStringLiteral("id"), QStringLiteral("a-%1").arg(++m_activitySeq));
    entry.insert(QStringLiteral("at"), QDateTime::currentDateTime().toString(Qt::ISODate));
    entry.insert(QStringLiteral("time"), QTime::currentTime().toString(QStringLiteral("HH:mm")));
    entry.insert(QStringLiteral("actor"), actor);
    entry.insert(QStringLiteral("action"), action);
    entry.insert(QStringLiteral("summary"), summary);
    entry.insert(QStringLiteral("undoable"), true);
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

bool MailStore::setUnreadFromAgent(const QStringList &ids, bool read, const QString &actor)
{
    return markRead(ids, read, actor);
}

bool MailStore::setLabel(const QString &id, const QString &label, bool add, const QString &actor)
{
    Mail *m = findMail(id);
    if (!m)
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
                                               labelDisplayName(label)));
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

QString MailStore::send(const QStringList &to, const QString &subject, const QString &body,
                        const QString &actor, QString *error)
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

QString MailStore::reply(const QString &id, const QString &body, bool replyAll,
                         const QString &actor, QString *error)
{
    const Mail *original = findMail(id);
    if (!original) {
        if (error)
            *error = QStringLiteral("找不到原邮件: %1").arg(id);
        return {};
    }
    Mail replyMail;
    replyMail.id = newId(QStringLiteral("m"));
    replyMail.threadId = original->threadId.isEmpty() ? original->id : original->threadId;
    replyMail.fromName = QStringLiteral("我");
    replyMail.fromEmail = QStringLiteral("me@dearline.app");
    replyMail.to = {QStringLiteral("%1 <%2>").arg(original->fromName, original->fromEmail)};
    if (replyAll) {
        for (const QString &r : original->to) {
            if (!r.contains(QStringLiteral("me@dearline.app")) && !replyMail.to.contains(r))
                replyMail.to << r;
        }
    }
    replyMail.subject = subjectWithPrefix(original->subject, QStringLiteral("Re:"),
                                          {QStringLiteral("Re:"), QStringLiteral("RE:")});
    replyMail.body = body;
    if (!replyMail.body.endsWith(QLatin1Char('\n')))
        replyMail.body += QLatin1Char('\n');
    replyMail.body += QStringLiteral("\n------------------\n在 %1，%2 写道：\n%3")
                          .arg(original->dateLabel(), original->fromName, quoteBody(original->body));
    replyMail.date = QDateTime::currentDateTime();
    replyMail.folder = QStringLiteral("sent");
    replyMail.avatar = QStringLiteral("我");

    upsertInMemory(replyMail);
    saveMail(replyMail);
    if (original->unread) {
        Mail updated = *original;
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
    pushUndo(rec);
    rebuild();
    notifyCounts();
    recordActivity(actor, QStringLiteral("reply"),
                   QStringLiteral("已回复「%1」").arg(original->subject));
    return replyMail.id;
}

QString MailStore::forward(const QString &id, const QStringList &to, const QString &body,
                           const QString &actor, QString *error)
{
    const Mail *original = findMail(id);
    if (!original) {
        if (error)
            *error = QStringLiteral("找不到原邮件: %1").arg(id);
        return {};
    }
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
    fwd.subject = subjectWithPrefix(original->subject, QStringLiteral("Fwd:"),
                                    {QStringLiteral("Fwd:"), QStringLiteral("FW:")});
    fwd.body = body;
    if (!fwd.body.isEmpty() && !fwd.body.endsWith(QLatin1Char('\n')))
        fwd.body += QLatin1Char('\n');
    fwd.body += QStringLiteral("\n------------------ 转发邮件 ------------------\n");
    fwd.body += QStringLiteral("发件人：%1 <%2>\n时间：%3\n主题：%4\n\n%5")
                    .arg(original->fromName, original->fromEmail, original->dateLabel(),
                         original->subject, original->body);
    fwd.date = QDateTime::currentDateTime();
    fwd.folder = QStringLiteral("sent");
    fwd.avatar = QStringLiteral("我");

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
                   QStringLiteral("已转发「%1」").arg(original->subject));
    return fwd.id;
}

QString MailStore::saveDraft(const QString &draftId, const QStringList &to, const QString &subject,
                             const QString &body, const QString &actor)
{
    Mail *existing = draftId.isEmpty() ? nullptr : findMail(draftId);
    Mail m;
    if (existing && existing->folder == QStringLiteral("drafts")) {
        m = *existing;
        UndoRecord rec;
        rec.label = QStringLiteral("保存草稿");
        rec.actor = actor;
        rec.action = QStringLiteral("draft");
        rec.before = {*existing};
        m.to = to;
        m.subject = subject;
        m.body = body;
        m.date = QDateTime::currentDateTime();
        upsertInMemory(m);
        saveMail(m);
        pushUndo(rec);
        emit mailUpdated(m.id);
        rebuild();
        notifyCounts();
        recordActivity(actor, QStringLiteral("draft"), QStringLiteral("已更新草稿"));
        return m.id;
    }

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

} // namespace Dearline
