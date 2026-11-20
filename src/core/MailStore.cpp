#include "core/MailStore.h"
#include "core/MimeParser.h"
#include "core/SeedData.h"

#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QStandardPaths>
#include <QUuid>
#include <algorithm>

namespace Dearline {

QString newSmtpAttemptId();

namespace {

const QString kDefaultSignature = QStringLiteral("-- \n见信团队\nme@dearline.app");

QString emailOfAddress(const QString &address)
{
    const int lt = address.indexOf(QLatin1Char('<'));
    const int gt = address.lastIndexOf(QLatin1Char('>'));
    if (lt >= 0 && gt > lt)
        return address.mid(lt + 1, gt - lt - 1).trimmed();
    return address.trimmed();
}

QString displayAddress(const QString &name, const QString &email)
{
    if (name.trimmed().isEmpty())
        return email;
    return name.trimmed() + QStringLiteral(" <") + email + QStringLiteral(">");
}


bool accepts(const Mail &m, const QString &folder, bool unreadOnly, const SearchQuery &query,
             const QString &accountId)
{
    if (!accountId.isEmpty() && m.accountId != accountId)
        return false;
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
    m_reminderTimer.setInterval(30000);
    connect(&m_reminderTimer, &QTimer::timeout, this, [this]() { checkReminders(); });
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
    QFile::setPermissions(dataDir, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                      | QFileDevice::ExeOwner);
    QFile::setPermissions(dir.filePath(QStringLiteral("mail.db")),
                          QFileDevice::ReadOwner | QFileDevice::WriteOwner);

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
    schema.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS accounts (id TEXT PRIMARY KEY, data TEXT NOT NULL)"));
    schema.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS tasks (id TEXT PRIMARY KEY, data TEXT NOT NULL)"));
    schema.exec(QStringLiteral("CREATE TABLE IF NOT EXISTS raw_mime (mail_id TEXT PRIMARY KEY, data BLOB NOT NULL)"));

    loadLabels();
    loadAccounts();
    loadSettings();
    loadAll();
    loadSmtpAccepted();
    loadSmtpInflight();
    migrateHtmlLayouts();
    // 上次 SMTP 已接收但状态没落盘的邮件：启动时补记为 sent，避免重复投递。
    {
        QSet<QString> stillPending;
        for (const QString &id : std::as_const(m_smtpAccepted)) {
            Mail *m = findMail(id);
            if (!m)
                continue;
            if (m->smtpStatus != QStringLiteral("sent")) {
                m->smtpStatus = QStringLiteral("sent");
                m->smtpError.clear();
                if (!saveMail(*m))
                    stillPending.insert(id);
            }
        }
        m_smtpAccepted = stillPending;
        persistSmtpAccepted();
    }
    // 上次进程在等待服务器确认期间退出：结果未知，绝不自动重发。
    {
        QHash<QString, QString> stillInflight;
        for (auto it = m_smtpInflight.constBegin(); it != m_smtpInflight.constEnd(); ++it) {
            Mail *m = findMail(it.key());
            if (!m) {
                continue;
            }
            if (m->smtpStatus == QStringLiteral("sent")) {
                continue; // accepted 标记已经修复
            }
            const bool stillPending = m->smtpStatus == QStringLiteral("pending")
                && m->folder == QStringLiteral("sent");
            const bool sameAttempt = it.value().isEmpty() || m->smtpAttempt == it.value();
            if (!stillPending || !sameAttempt) {
                continue; // 陈旧标记
            }
            m->smtpStatus = QStringLiteral("failed");
            m->smtpError = QStringLiteral("上次发送结果未知（SMTP 可能已接收），请确认后再重试");
            m->smtpAttempt.clear();
            if (!saveMail(*m))
                stillInflight.insert(it.key(), it.value());
        }
        m_smtpInflight = stillInflight;
        persistSmtpInflight();
    }
    if (m_demoSeed) {
        if (m_accounts.isEmpty()) {
            Account demo;
            demo.id = QStringLiteral("team");
            demo.name = QStringLiteral("团队邮箱");
            demo.email = QStringLiteral("me@dearline.app");
            demo.color = QStringLiteral("#1552E8");
            m_accounts << demo;
            m_currentAccountId = demo.id;
            QSqlQuery insert(m_db);
            insert.prepare(QStringLiteral("INSERT OR REPLACE INTO accounts (id, data) VALUES (?, ?)"));
            insert.addBindValue(demo.id);
            insert.addBindValue(QString::fromUtf8(QJsonDocument(demo.toJson()).toJson(QJsonDocument::Compact)));
            insert.exec();
            setMeta(QStringLiteral("currentAccount"), demo.id);
        }
    }
    if (m_demoSeed && m_mails.isEmpty()) {
        m_mails = buildSeed();
        for (Mail &m : m_mails) {
            if (m.accountId.isEmpty())
                m.accountId = m_currentAccountId;
            saveMail(m);
        }
    }
    loadTasks();
    rebuild();
    m_reminderTimer.start();
    return true;
}

void MailStore::close()
{
    m_reminderTimer.stop();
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

void MailStore::loadAccounts()
{
    m_accounts.clear();
    QSqlQuery query(m_db);
    if (query.exec(QStringLiteral("SELECT data FROM accounts ORDER BY rowid"))) {
        while (query.next()) {
            const QJsonObject obj = QJsonDocument::fromJson(query.value(0).toString().toUtf8()).object();
            const Account a = Account::fromJson(obj);
            if (!a.id.isEmpty())
                m_accounts << a;
        }
    }

}

void MailStore::loadTasks()
{
    m_tasks.clear();
    QSqlQuery query(m_db);
    if (!query.exec(QStringLiteral("SELECT data FROM tasks")))
        return;
    while (query.next()) {
        const QJsonObject obj = QJsonDocument::fromJson(query.value(0).toString().toUtf8()).object();
        const Task t = Task::fromJson(obj);
        if (!t.id.isEmpty())
            m_tasks << t;
    }
}

void MailStore::loadSettings()
{
    const QString threaded = meta(QStringLiteral("threaded"));
    m_threaded = threaded == QStringLiteral("1");
    m_sortMode = meta(QStringLiteral("sort"), QStringLiteral("0")).toInt();
    m_signature = meta(QStringLiteral("signature"), kDefaultSignature);
    // 没有账户时 currentAccountId 留空，界面会引导用户先添加账户。
    if (m_accounts.isEmpty()) {
        m_currentAccountId.clear();
        return;
    }
    const QString savedAccount = meta(QStringLiteral("currentAccount"), m_accounts.first().id);
    bool found = false;
    for (const Account &a : std::as_const(m_accounts)) {
        if (a.id == savedAccount) {
            found = true;
            break;
        }
    }
    m_currentAccountId = found ? savedAccount : m_accounts.first().id;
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


void MailStore::saveAccount(const Account &account)
{
    if (!m_db.isOpen())
        return;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO accounts (id, data) VALUES (?, ?)"));
    query.addBindValue(account.id);
    query.addBindValue(QString::fromUtf8(QJsonDocument(account.toJson()).toJson(QJsonDocument::Compact)));
    query.exec();
}

QVariantMap MailStore::accountConfig(const QString &id) const
{
    for (const Account &a : m_accounts) {
        if (a.id != id)
            continue;
        QVariantMap map = a.toJson().toVariantMap();
        int mailCount = 0;
        int taskCount = 0;
        int openCount = 0;
        for (const Mail &m : m_mails) {
            if (m.accountId == a.id)
                ++mailCount;
        }
        for (const Task &t : m_tasks) {
            if (t.accountId == a.id) {
                ++taskCount;
                if (!t.completed)
                    ++openCount;
            }
        }
        map.insert(QStringLiteral("lastMailSyncLabel"),
                   a.lastMailSync.isValid() ? a.lastMailSync.toLocalTime().toString(
                                                  QStringLiteral("MM-dd HH:mm"))
                                            : QString());
        map.insert(QStringLiteral("mailCount"), mailCount);
        map.insert(QStringLiteral("taskCount"), taskCount);
        map.insert(QStringLiteral("openTaskCount"), openCount);
        map.insert(QStringLiteral("current"), a.id == m_currentAccountId);
        return map;
    }
    return {};
}

QVariantMap MailStore::accountMap(const Account &a) const
{
    QVariantMap map = accountConfig(a.id);
    map.remove(QStringLiteral("password"));
    map.remove(QStringLiteral("syncPassword"));
    int mailCount = 0;
    int taskCount = 0;
    int openCount = 0;
    for (const Mail &m : m_mails) {
        if (m.accountId == a.id)
            ++mailCount;
    }
    for (const Task &t : m_tasks) {
        if (t.accountId == a.id) {
            ++taskCount;
            if (!t.completed)
                ++openCount;
        }
    }
    map.insert(QStringLiteral("mailCount"), mailCount);
    map.insert(QStringLiteral("taskCount"), taskCount);
    map.insert(QStringLiteral("openTaskCount"), openCount);
    map.insert(QStringLiteral("current"), a.id == m_currentAccountId);
    return map;
}

QString MailStore::currentAccountName() const
{
    for (const Account &a : m_accounts) {
        if (a.id == m_currentAccountId)
            return a.name;
    }
    return QStringLiteral("账户");
}

QString MailStore::currentAccountEmail() const
{
    for (const Account &a : m_accounts) {
        if (a.id == m_currentAccountId)
            return a.email;
    }
    return {};
}

QVariantList MailStore::accountList() const
{
    QVariantList out;
    for (const Account &a : m_accounts)
        out << accountMap(a);
    return out;
}

QVariantMap MailStore::account(const QString &id) const
{
    for (const Account &a : m_accounts) {
        if (a.id == id)
            return accountMap(a);
    }
    return {};
}

QString MailStore::createAccount(const QString &name, const QString &email, const QString &color,
                                 QString *error)
{
    const QString trimmedName = name.trimmed();
    const QString trimmedEmail = email.trimmed();
    if (trimmedName.isEmpty()) {
        if (error)
            *error = QStringLiteral("账户名称不能为空");
        return {};
    }
    for (const Account &a : std::as_const(m_accounts)) {
        if (!trimmedEmail.isEmpty() && a.email.compare(trimmedEmail, Qt::CaseInsensitive) == 0) {
            if (error)
                *error = QStringLiteral("邮箱地址已存在");
            return {};
        }
    }
    Account a;
    a.id = QStringLiteral("a-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    a.name = trimmedName;
    a.email = trimmedEmail;
    a.color = color.isEmpty() ? QStringLiteral("#1552E8") : color;
    a.kind = QStringLiteral("local");
    saveAccount(a);
    m_accounts << a;
    // 第一个账户自动成为当前账户，省得界面停在“没有账户”的状态。
    if (m_currentAccountId.isEmpty()) {
        m_currentAccountId = a.id;
        setMeta(QStringLiteral("currentAccount"), a.id);
    }
    emit accountsChanged();
    return a.id;
}

bool MailStore::updateAccount(const QString &id, const QVariantMap &fields, QString *error)
{
    for (Account &a : m_accounts) {
        if (a.id != id)
            continue;
        if (fields.contains(QStringLiteral("name"))) {
            const QString name = fields.value(QStringLiteral("name")).toString().trimmed();
            if (name.isEmpty()) {
                if (error)
                    *error = QStringLiteral("账户名称不能为空");
                return false;
            }
            a.name = name;
        }
        if (fields.contains(QStringLiteral("email"))) {
            const QString email = fields.value(QStringLiteral("email")).toString().trimmed();
            for (const Account &other : std::as_const(m_accounts)) {
                if (other.id != id && !email.isEmpty()
                    && other.email.compare(email, Qt::CaseInsensitive) == 0) {
                    if (error)
                        *error = QStringLiteral("邮箱地址已存在");
                    return false;
                }
            }
            a.email = email;
        }
        if (fields.contains(QStringLiteral("color")))
            a.color = fields.value(QStringLiteral("color")).toString();
        if (fields.contains(QStringLiteral("syncUrl")))
            a.syncUrl = fields.value(QStringLiteral("syncUrl")).toString();
        if (fields.contains(QStringLiteral("syncUser")))
            a.syncUser = fields.value(QStringLiteral("syncUser")).toString();
        if (fields.contains(QStringLiteral("syncPassword")))
            a.syncPassword = fields.value(QStringLiteral("syncPassword")).toString();
        if (fields.contains(QStringLiteral("syncCalendar")))
            a.syncCalendar = fields.value(QStringLiteral("syncCalendar")).toString();
        if (fields.contains(QStringLiteral("syncEnabled")))
            a.syncEnabled = fields.value(QStringLiteral("syncEnabled")).toBool();
        if (fields.contains(QStringLiteral("imapHost")))
            a.imapHost = fields.value(QStringLiteral("imapHost")).toString();
        if (fields.contains(QStringLiteral("imapPort")))
            a.imapPort = fields.value(QStringLiteral("imapPort")).toInt();
        if (fields.contains(QStringLiteral("imapSecurity")))
            a.imapSecurity = fields.value(QStringLiteral("imapSecurity")).toString();
        if (fields.contains(QStringLiteral("imapFolder")))
            a.imapFolder = fields.value(QStringLiteral("imapFolder")).toString();
        if (fields.contains(QStringLiteral("smtpHost")))
            a.smtpHost = fields.value(QStringLiteral("smtpHost")).toString();
        if (fields.contains(QStringLiteral("smtpPort")))
            a.smtpPort = fields.value(QStringLiteral("smtpPort")).toInt();
        if (fields.contains(QStringLiteral("smtpSecurity")))
            a.smtpSecurity = fields.value(QStringLiteral("smtpSecurity")).toString();
        if (fields.contains(QStringLiteral("username")))
            a.username = fields.value(QStringLiteral("username")).toString();
        if (fields.contains(QStringLiteral("password")))
            a.password = fields.value(QStringLiteral("password")).toString();
        if (fields.contains(QStringLiteral("mailSyncEnabled")))
            a.mailSyncEnabled = fields.value(QStringLiteral("mailSyncEnabled")).toBool();
        if (a.mailSyncEnabled)
            a.kind = QStringLiteral("imap");
        if (fields.contains(QStringLiteral("lastMailSync"))) {
            const QVariant v = fields.value(QStringLiteral("lastMailSync"));
            a.lastMailSync = v.canConvert<QDateTime>() ? v.toDateTime()
                                                       : QDateTime::fromString(v.toString(), Qt::ISODate);
        }
        if (fields.contains(QStringLiteral("lastMailError")))
            a.lastMailError = fields.value(QStringLiteral("lastMailError")).toString();
        if (fields.contains(QStringLiteral("lastSync"))) {
            const QVariant v = fields.value(QStringLiteral("lastSync"));
            a.lastSync = v.canConvert<QDateTime>() ? v.toDateTime()
                                                    : QDateTime::fromString(v.toString(), Qt::ISODate);
        }
        saveAccount(a);
        emit accountsChanged();
        if (id == m_currentAccountId)
            emit currentAccountChanged();
        return true;
    }
    if (error)
        *error = QStringLiteral("找不到账户: %1").arg(id);
    return false;
}

bool MailStore::deleteAccount(const QString &id, QString *error)
{
    if (m_accounts.size() <= 1) {
        if (error)
            *error = QStringLiteral("至少保留一个账户");
        return false;
    }
    int index = -1;
    for (int i = 0; i < m_accounts.size(); ++i) {
        if (m_accounts.at(i).id == id) {
            index = i;
            break;
        }
    }
    if (index < 0) {
        if (error)
            *error = QStringLiteral("找不到账户: %1").arg(id);
        return false;
    }
    for (const Mail &m : std::as_const(m_mails)) {
        if (m.accountId == id) {
            if (error)
                *error = QStringLiteral("账户仍有邮件，暂不能删除");
            return false;
        }
    }
    for (const Task &t : std::as_const(m_tasks)) {
        if (t.accountId == id) {
            if (error)
                *error = QStringLiteral("账户仍有待办，暂不能删除");
            return false;
        }
    }
    m_accounts.removeAt(index);
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("DELETE FROM accounts WHERE id = ?"));
    query.addBindValue(id);
    query.exec();
    if (m_currentAccountId == id && !m_accounts.isEmpty()) {
        m_currentAccountId = m_accounts.first().id;
        setMeta(QStringLiteral("currentAccount"), m_currentAccountId);
        emit currentAccountChanged();
    }
    emit accountsChanged();
    return true;
}

bool MailStore::setCurrentAccount(const QString &id)
{
    bool found = false;
    for (const Account &a : std::as_const(m_accounts)) {
        if (a.id == id) {
            found = true;
            break;
        }
    }
    if (!found || id == m_currentAccountId)
        return found;
    m_currentAccountId = id;
    setMeta(QStringLiteral("currentAccount"), id);
    emit currentAccountChanged();
    emit accountsChanged();
    emit filterChanged();
    emit countsChanged();
    emit tasksChanged();
    rebuild();
    return true;
}


QVariantMap MailStore::taskMap(const Task &t) const
{
    QVariantMap map = t.toJson().toVariantMap();
    map.insert(QStringLiteral("updatedMs"), t.updated.toMSecsSinceEpoch());
    map.insert(QStringLiteral("dueLabel"), t.dueLabel());
    map.insert(QStringLiteral("priorityLabel"), t.priorityLabel());
    map.insert(QStringLiteral("overdue"), t.isOverdue());
    map.insert(QStringLiteral("accountName"), account(t.accountId).value(QStringLiteral("name")).toString());
    if (!t.mailId.isEmpty()) {
        const QVariantMap m = mail(t.mailId);
        map.insert(QStringLiteral("mailSubject"), m.value(QStringLiteral("subject")).toString());
        map.insert(QStringLiteral("mailFrom"), m.value(QStringLiteral("fromName")).toString());
    }
    return map;
}

QVariantList MailStore::taskList(const QString &accountId) const
{
    const QString targetAccount = accountId.isEmpty() ? m_currentAccountId : accountId;
    QVector<Task> filtered;
    for (const Task &t : m_tasks) {
        if (t.accountId == targetAccount && !t.deleted)
            filtered << t;
    }
    std::sort(filtered.begin(), filtered.end(), [](const Task &a, const Task &b) {
        if (a.completed != b.completed)
            return !a.completed;
        if (a.completed) {
            if (a.completedAt != b.completedAt)
                return a.completedAt > b.completedAt;
            return a.updated > b.updated;
        }
        if (a.due.isValid() != b.due.isValid())
            return a.due.isValid();
        if (a.due != b.due)
            return a.due < b.due;
        return a.updated > b.updated;
    });
    QVariantList out;
    for (const Task &t : std::as_const(filtered))
        out << taskMap(t);
    return out;
}

QVariantMap MailStore::task(const QString &id) const
{
    const Task *t = findTask(id);
    return t ? taskMap(*t) : QVariantMap();
}

int MailStore::openTaskCount(const QString &accountId) const
{
    const QString targetAccount = accountId.isEmpty() ? m_currentAccountId : accountId;
    int n = 0;
    for (const Task &t : m_tasks) {
        if (t.accountId == targetAccount && !t.completed && !t.deleted)
            ++n;
    }
    return n;
}

Task *MailStore::findTask(const QString &id)
{
    for (Task &t : m_tasks) {
        if (t.id == id)
            return &t;
    }
    return nullptr;
}

const Task *MailStore::findTask(const QString &id) const
{
    for (const Task &t : m_tasks) {
        if (t.id == id)
            return &t;
    }
    return nullptr;
}

QString MailStore::createTask(const QString &title, const QDateTime &due, const QString &notes,
                              const QString &mailId, int priority, const QString &accountId,
                              const QString &actor, QString *error)
{
    const QString trimmed = title.trimmed();
    if (trimmed.isEmpty()) {
        if (error)
            *error = QStringLiteral("待办标题不能为空");
        return {};
    }
    QString targetAccount = accountId.isEmpty() ? m_currentAccountId : accountId;
    QString threadId;
    if (!mailId.isEmpty()) {
        const Mail *m = findMail(mailId);
        if (!m) {
            if (error)
                *error = QStringLiteral("找不到邮件: %1").arg(mailId);
            return {};
        }
        threadId = m->threadId;
        if (accountId.isEmpty())
            targetAccount = m->accountId;
    }
    if (account(targetAccount).isEmpty()) {
        if (error)
            *error = QStringLiteral("找不到账户: %1").arg(targetAccount);
        return {};
    }
    Task t;
    t.id = QStringLiteral("t-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    t.uid = t.id;
    t.accountId = targetAccount;
    t.title = trimmed;
    t.notes = notes;
    t.due = due;
    t.priority = qBound(0, priority, 2);
    t.mailId = mailId;
    t.threadId = threadId;
    t.created = QDateTime::currentDateTime();
    t.updated = t.created;
    t.dirty = true;
    m_tasks << t;
    saveTask(t);

    UndoRecord rec;
    rec.label = QStringLiteral("新建待办");
    rec.actor = actor;
    rec.action = QStringLiteral("todo_create");
    rec.tasksCreated = {t.id};
    pushUndo(rec);
    emit tasksChanged();
    emit accountsChanged();
    recordActivity(actor, QStringLiteral("todo_create"),
                   QStringLiteral("新建待办「%1」").arg(t.title));
    return t.id;
}

bool MailStore::updateTask(const QString &id, const QVariantMap &fields,
                           const QString &actor, QString *error)
{
    Task *t = findTask(id);
    if (!t) {
        if (error)
            *error = QStringLiteral("找不到待办: %1").arg(id);
        return false;
    }
    const Task before = *t;
    if (fields.contains(QStringLiteral("title"))) {
        const QString title = fields.value(QStringLiteral("title")).toString().trimmed();
        if (title.isEmpty()) {
            if (error)
                *error = QStringLiteral("待办标题不能为空");
            return false;
        }
        t->title = title;
    }
    if (fields.contains(QStringLiteral("notes")))
        t->notes = fields.value(QStringLiteral("notes")).toString();
    if (fields.contains(QStringLiteral("due"))) {
        const QVariant v = fields.value(QStringLiteral("due"));
        QDateTime due;
        if (v.canConvert<QDateTime>())
            due = v.toDateTime();
        else if (v.canConvert<QDate>())
            due = QDateTime(v.toDate(), QTime(0, 0));
        else if (!v.toString().isEmpty())
            due = QDateTime::fromString(v.toString(), Qt::ISODate);
        if (due != t->due)
            t->remindedFor.clear();
        t->due = due;
    }
    if (fields.contains(QStringLiteral("priority")))
        t->priority = qBound(0, fields.value(QStringLiteral("priority")).toInt(), 2);
    if (fields.contains(QStringLiteral("accountId"))) {
        const QString accountId = fields.value(QStringLiteral("accountId")).toString();
        if (account(accountId).isEmpty()) {
            if (error)
                *error = QStringLiteral("找不到账户: %1").arg(accountId);
            return false;
        }
        t->accountId = accountId;
    }
    if (fields.contains(QStringLiteral("mailId"))) {
        const QString mailId = fields.value(QStringLiteral("mailId")).toString();
        if (!mailId.isEmpty()) {
            const Mail *m = findMail(mailId);
            if (!m) {
                if (error)
                    *error = QStringLiteral("找不到邮件: %1").arg(mailId);
                return false;
            }
            t->threadId = m->threadId;
        } else {
            t->threadId.clear();
        }
        t->mailId = mailId;
    }
    if (fields.contains(QStringLiteral("completed"))) {
        const bool completed = fields.value(QStringLiteral("completed")).toBool();
        if (completed != t->completed) {
            t->completed = completed;
            t->completedAt = completed ? QDateTime::currentDateTime() : QDateTime();
            if (!completed)
                t->remindedFor.clear();
        }
    }
    t->updated = QDateTime::currentDateTime();
    t->dirty = true;

    UndoRecord rec;
    rec.label = QStringLiteral("更新待办");
    rec.actor = actor;
    rec.action = QStringLiteral("todo_update");
    rec.tasksBefore = {before};
    pushUndo(rec);
    saveTask(*t);
    emit tasksChanged();
    emit accountsChanged();
    recordActivity(actor, QStringLiteral("todo_update"),
                   QStringLiteral("更新待办「%1」").arg(t->title));
    return true;
}

bool MailStore::completeTask(const QString &id, bool completed, const QString &actor)
{
    Task *t = findTask(id);
    if (!t || t->completed == completed)
        return false;
    const Task before = *t;
    t->completed = completed;
    t->completedAt = completed ? QDateTime::currentDateTime() : QDateTime();
    t->updated = t->completedAt.isValid() ? t->completedAt : QDateTime::currentDateTime();
    t->dirty = true;
    if (!completed)
        t->remindedFor.clear();

    UndoRecord rec;
    rec.label = completed ? QStringLiteral("完成待办") : QStringLiteral("重新打开待办");
    rec.actor = actor;
    rec.action = completed ? QStringLiteral("todo_complete") : QStringLiteral("todo_reopen");
    rec.tasksBefore = {before};
    pushUndo(rec);
    saveTask(*t);
    emit tasksChanged();
    emit accountsChanged();
    recordActivity(actor, rec.action,
                   completed ? QStringLiteral("已完成「%1」").arg(t->title)
                             : QStringLiteral("重新打开「%1」").arg(t->title));
    return true;
}

bool MailStore::deleteTask(const QString &id, const QString &actor)
{
    Task *t = findTask(id);
    if (!t)
        return false;
    const Task before = *t;
    for (int i = m_tasks.size() - 1; i >= 0; --i) {
        if (m_tasks.at(i).id == id) {
            m_tasks.removeAt(i);
            break;
        }
    }
    removeTaskRow(id);

    UndoRecord rec;
    rec.label = QStringLiteral("删除待办");
    rec.actor = actor;
    rec.action = QStringLiteral("todo_delete");
    rec.tasksBefore = {before};
    pushUndo(rec);
    emit tasksChanged();
    emit accountsChanged();
    recordActivity(actor, QStringLiteral("todo_delete"),
                   QStringLiteral("删除待办「%1」").arg(before.title));
    return true;
}



bool MailStore::accountUsesSmtp(const QString &accountId) const
{
    const QVariantMap a = account(accountId);
    return !a.value(QStringLiteral("smtpHost")).toString().trimmed().isEmpty()
        && !a.value(QStringLiteral("username")).toString().trimmed().isEmpty();
}

void MailStore::migrateHtmlLayouts()
{
    // 旧数据里的企微/QQ 签名卡片仍是多层表格，Qt 富文本会压成竖排。
    // 一次性拍平并落库；版本号避免每次启动重复扫描。
    if (meta(QStringLiteral("htmlLayoutVersion")) == QStringLiteral("6"))
        return;
    bool changed = false;
    bool saved = true;
    for (Mail &mail : m_mails) {
        QString updated = mail.bodyHtml;
        QString updatedWeb = mail.bodyHtmlWeb;
        QString updatedBody = mail.body;
        QDateTime updatedDate = mail.date;
        const QByteArray raw = rawMime(mail.id);
        if (!raw.isEmpty()) {
            // 有原始 MIME 的邮件重新解析一遍：旧版本清洗时丢掉的图片、
            // 被压扁的布局表格都能用最新规则恢复。
            QString folder = mail.remoteFolder;
            if (folder.isEmpty())
                folder = QStringLiteral("INBOX");
            QString parseError;
            const Mail parsed = MimeParser::parse(raw, mail.accountId, folder, &parseError);
            if (!parsed.bodyHtml.isEmpty()) {
                updated = parsed.bodyHtml;
                updatedBody = parsed.body;
                if (!parsed.bodyHtmlWeb.isEmpty())
                    updatedWeb = parsed.bodyHtmlWeb;
                if (parsed.date.isValid())
                    updatedDate = parsed.date;
            } else {
                updated = MimeParser::flattenPresentationTables(updated);
                updated = MimeParser::flattenSignatureCards(updated);
            }
        } else if (updatedWeb.isEmpty()) {
            updatedWeb = updated;
        }
        if (updated.contains(QStringLiteral("role=\"presentation\""),
                                    Qt::CaseInsensitive)
                   || updated.contains(QStringLiteral("role='presentation'"),
                                       Qt::CaseInsensitive)
                   || updated.contains(QStringLiteral("qqmail_sign"), Qt::CaseInsensitive)
                   || updated.contains(QStringLiteral("wecomOutCard"), Qt::CaseInsensitive)) {
            updated = MimeParser::flattenPresentationTables(updated);
            updated = MimeParser::flattenSignatureCards(updated);
        }
        if (updatedWeb.isEmpty())
            updatedWeb = updated;
        if (updated == mail.bodyHtml && updatedWeb == mail.bodyHtmlWeb
            && updatedBody == mail.body && updatedDate == mail.date) {
            continue;
        }
        mail.bodyHtml = updated;
        mail.bodyHtmlWeb = updatedWeb;
        mail.body = updatedBody;
        mail.date = updatedDate;
        changed = true;
        if (!saveMail(mail))
            saved = false;
    }
    if (!changed)
        setMeta(QStringLiteral("htmlLayoutVersion"), QStringLiteral("6"));
    else if (saved)
        setMeta(QStringLiteral("htmlLayoutVersion"), QStringLiteral("6"));
}

void MailStore::loadSmtpAccepted()
{
    m_smtpAccepted.clear();
    QFile file(m_dataDir + QStringLiteral("/smtp-accepted.log"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    while (!file.atEnd()) {
        const QString id = QString::fromUtf8(file.readLine()).trimmed();
        if (!id.isEmpty())
            m_smtpAccepted.insert(id);
    }
}

bool MailStore::persistSmtpAccepted()
{
    const QString path = m_dataDir + QStringLiteral("/smtp-accepted.log");
    if (m_smtpAccepted.isEmpty()) {
        QFile::remove(path);
        return true;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return false;
    for (const QString &id : std::as_const(m_smtpAccepted))
        file.write(id.toUtf8() + "\n");
    const bool flushed = file.flush();
    file.close();
    if (!flushed)
        return false;
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

void MailStore::rememberSmtpAccepted(const QString &mailId)
{
    if (mailId.isEmpty() || m_smtpAccepted.contains(mailId))
        return;
    m_smtpAccepted.insert(mailId);
    if (persistSmtpAccepted()) {
        qWarning().noquote() << "SMTP 已接收但状态写盘失败，已记录兜底标记:" << mailId;
    } else {
        qCritical().noquote() << "SMTP 已接收但状态写盘失败，且兜底标记无法写入（数据目录不可写）:"
                              << mailId;
    }
}

void MailStore::loadSmtpInflight()
{
    m_smtpInflight.clear();
    QFile file(m_dataDir + QStringLiteral("/smtp-inflight.log"));
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return;
    while (!file.atEnd()) {
        const QString line = QString::fromUtf8(file.readLine()).trimmed();
        const int space = line.indexOf(QLatin1Char(' '));
        if (space <= 0)
            continue;
        m_smtpInflight.insert(line.left(space), line.mid(space + 1));
    }
}

bool MailStore::persistSmtpInflight()
{
    const QString path = m_dataDir + QStringLiteral("/smtp-inflight.log");
    if (m_smtpInflight.isEmpty()) {
        QFile::remove(path);
        return true;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text))
        return false;
    for (auto it = m_smtpInflight.constBegin(); it != m_smtpInflight.constEnd(); ++it)
        file.write(it.key().toUtf8() + ' ' + it.value().toUtf8() + '\n');
    const bool flushed = file.flush();
    file.close();
    if (!flushed)
        return false;
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

bool MailStore::beginSmtpDelivery(const QString &id, const QString &attempt)
{
    Mail *m = findMail(id);
    if (!m || attempt.isEmpty() || m->smtpAttempt != attempt
        || m->smtpStatus != QStringLiteral("pending") || m->folder != QStringLiteral("sent")) {
        return false;
    }
    m_smtpInflight.insert(id, attempt);
    if (!persistSmtpInflight()) {
        m_smtpInflight.remove(id);
        return false;
    }
    return true;
}

void MailStore::clearSmtpInflight(const QString &mailId)
{
    if (m_smtpInflight.remove(mailId))
        persistSmtpInflight();
}

void MailStore::forgetSmtpAccepted(const QString &mailId)
{
    if (m_smtpAccepted.remove(mailId))
        persistSmtpAccepted();
}

QVariantList MailStore::pendingOutbox() const
{
    QVariantList out;
    for (const Mail &m : m_mails) {
        // 只发真正的“已发送”文件夹里的 pending：撤销发送后恢复的草稿即使
        // 带着旧状态也不能再投递。
        if (m.smtpStatus != QStringLiteral("pending") || m.folder != QStringLiteral("sent"))
            continue;
        if (m_smtpAccepted.contains(m.id))
            continue; // SMTP 已接收，只是本地状态没落盘
        out << mail(m.id);
    }
    return out;
}

bool MailStore::setMessageId(const QString &id, const QString &messageId)
{
    Mail *m = findMail(id);
    if (!m || messageId.isEmpty())
        return false;
    m->messageId = messageId;
    saveMail(*m);
    return true;
}

bool MailStore::setSmtpResult(const QString &id, const QString &status, const QString &error,
                              const QString &attemptId)
{
    Mail *m = findMail(id);
    if (!m)
        return false;
    // 旧投递任务（撤销后重发、或重试后换了新版本）不能回写当前邮件状态。
    if (!attemptId.isEmpty() && !m->smtpAttempt.isEmpty() && m->smtpAttempt != attemptId)
        return false;
    m->smtpStatus = status;
    m->smtpError = error;
    const bool terminal = status == QStringLiteral("sent") || status == QStringLiteral("failed");
    if (terminal)
        m->smtpAttempt.clear();
    const bool saved = saveMail(*m);
    if (status == QStringLiteral("sent")) {
        if (saved)
            forgetSmtpAccepted(id);
        else
            rememberSmtpAccepted(id); // 服务器已接收，绝不能重启后再发一次
        // 先在 accepted 标记写入成功后再清 inflight；两者都失败时保留
        // inflight，重启会按“结果未知”处理，而不是直接重发。
        if (saved || m_smtpAccepted.contains(id))
            clearSmtpInflight(id);
    } else if (status == QStringLiteral("failed")) {
        clearSmtpInflight(id);
    }
    emit mailUpdated(id);
    rebuild();
    notifyCounts();
    // pending 只是重新入队，不记活动；只有真正发送成功/失败才写日志。
    if (status == QStringLiteral("sent")) {
        recordActivity(QStringLiteral("smtp"), QStringLiteral("smtp_sent"),
                       QStringLiteral("已通过 SMTP 发送「%1」").arg(m->subject), false);
    } else if (status == QStringLiteral("failed")) {
        recordActivity(QStringLiteral("smtp"), QStringLiteral("smtp_failed"),
                       QStringLiteral("SMTP 发送失败「%1」：%2").arg(m->subject, error), false);
    }
    return saved;
}

QString MailStore::ensureSmtpAttempt(const QString &id)
{
    Mail *m = findMail(id);
    if (!m || m->smtpStatus != QStringLiteral("pending") || m->folder != QStringLiteral("sent"))
        return {};
    if (m->smtpAttempt.isEmpty()) {
        m->smtpAttempt = newSmtpAttemptId();
        saveMail(*m);
        emit mailUpdated(id);
    }
    return m->smtpAttempt;
}

QVariantList MailStore::failedOutbox() const
{
    QVariantList out;
    for (const Mail &m : m_mails) {
        if (m.smtpStatus == QStringLiteral("failed") && m.accountId == m_currentAccountId)
            out << mail(m.id);
    }
    return out;
}

int MailStore::failedOutboxCount(const QString &accountId) const
{
    const QString target = accountId.isEmpty() ? m_currentAccountId : accountId;
    int count = 0;
    for (const Mail &m : m_mails) {
        if (m.smtpStatus == QStringLiteral("failed") && m.accountId == target)
            ++count;
    }
    return count;
}

int MailStore::retryOutboxForAccount(const QString &accountId)
{
    const QString target = accountId.isEmpty() ? m_currentAccountId : accountId;
    int requeued = 0;
    for (Mail &m : m_mails) {
        if (m.accountId != target || m.smtpStatus != QStringLiteral("failed"))
            continue;
        if (m.folder != QStringLiteral("sent"))
            continue;
        m.smtpStatus = QStringLiteral("pending");
        m.smtpError.clear();
        m.smtpAttempt = newSmtpAttemptId();
        saveMail(m);
        emit mailUpdated(m.id);
        ++requeued;
    }
    if (requeued == 0)
        return 0;
    rebuild();
    notifyCounts();
    emit outboxQueued();
    return requeued;
}

int MailStore::retryOutbox(const QString &id)
{
    int requeued = 0;
    // 必须改 m_mails 里的对象本身：pendingOutbox()/failedOutboxCount() 读的是内存，
    // 只写数据库不会让发件箱看到排队状态。
    for (Mail &m : m_mails) {
        if (!id.isEmpty() && m.id != id)
            continue;
        if (m.smtpStatus != QStringLiteral("failed"))
            continue;
        if (m.folder != QStringLiteral("sent"))
            continue;
        m.smtpStatus = QStringLiteral("pending");
        m.smtpError.clear();
        m.smtpAttempt = newSmtpAttemptId();
        saveMail(m);
        emit mailUpdated(m.id);
        ++requeued;
        if (!id.isEmpty())
            break;
    }
    if (requeued == 0)
        return 0;
    rebuild();
    notifyCounts();
    emit outboxQueued(); // 让 OutboxService 立刻重发，不用等下一次触发
    return requeued;
}

QVariantList MailStore::syncTasks(const QString &accountId) const
{
    QVariantList out;
    for (const Task &t : m_tasks) {
        if (t.accountId == accountId && !t.deleted)
            out << taskMap(t);
    }
    return out;
}

bool MailStore::applyRemoteTask(const Task &remote, QString *error)
{
    if (account(remote.accountId).isEmpty()) {
        if (error)
            *error = QStringLiteral("找不到账户: %1").arg(remote.accountId);
        return false;
    }
    Task *existing = nullptr;
    if (!remote.uid.isEmpty()) {
        for (Task &t : m_tasks) {
            if (t.accountId == remote.accountId && t.uid == remote.uid) {
                existing = &t;
                break;
            }
        }
    }
    if (!existing && !remote.id.isEmpty()) {
        for (Task &t : m_tasks) {
            if (t.id == remote.id) {
                existing = &t;
                break;
            }
        }
    }
    if (existing) {
        const QString id = existing->id;
        const QString uid = existing->uid;
        const QDateTime created = existing->created;
        *existing = remote;
        existing->id = id;
        existing->uid = uid.isEmpty() ? remote.uid : uid;
        existing->created = created.isValid() ? created : remote.created;
        existing->dirty = false;
        saveTask(*existing);
    } else {
        Task t = remote;
        if (t.id.isEmpty() || findTask(t.id))
            t.id = QStringLiteral("t-") + QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
        if (t.uid.isEmpty())
            t.uid = t.id;
        if (!t.created.isValid())
            t.created = QDateTime::currentDateTime();
        if (!t.updated.isValid())
            t.updated = t.created;
        t.dirty = false;
        m_tasks << t;
        saveTask(t);
    }
    emit tasksChanged();
    emit accountsChanged();
    return true;
}

bool MailStore::markTaskSynced(const QString &id, const QString &etag, const QString &href)
{
    Task *t = findTask(id);
    if (!t)
        return false;
    t->etag = etag;
    t->href = href;
    t->dirty = false;
    if (!saveTask(*t))
        return false;
    emit tasksChanged();
    return true;
}

bool MailStore::updateTaskRemoteInfo(const QString &id, const QString &etag,
                                           const QString &href)
{
    Task *t = findTask(id);
    if (!t)
        return false;
    if (t->etag == etag && t->href == href)
        return true;
    t->etag = etag;
    t->href = href;
    if (!saveTask(*t))
        return false;
    emit tasksChanged();
    return true;
}

bool MailStore::markTaskSyncedIfVersion(const QString &id, qint64 expectedUpdatedMs,
                                        const QString &etag, const QString &href)
{
    Task *t = findTask(id);
    if (!t)
        return false;
    // 用毫秒时间戳比较：ISO 字符串只到秒，同一秒内的新编辑会漏判。
    const bool sameVersion =
        expectedUpdatedMs <= 0 || t->updated.toMSecsSinceEpoch() == expectedUpdatedMs;
    // 即使版本已变，服务器也刚创建/更新了资源：必须记录新 href/ETag，
    // 否则下一轮带 If-None-Match:* 再创建，服务器会返回 412。
    t->etag = etag;
    t->href = href;
    if (sameVersion)
        t->dirty = false;
    if (!saveTask(*t))
        return false;
    emit tasksChanged();
    return sameVersion;
}

void MailStore::checkReminders(const QDateTime &now)
{
    for (Task &t : m_tasks) {
        if (t.completed || !t.due.isValid() || t.due > now)
            continue;
        const QString dueKey = t.due.toUTC().toString(Qt::ISODate);
        if (t.remindedFor == dueKey)
            continue;
        t.remindedFor = dueKey;
        saveTask(t);
        emit taskReminder(taskMap(t));
    }
}

bool MailStore::saveMail(const Mail &mail)
{
    if (!m_db.isOpen()) {
        qWarning() << "保存邮件失败：数据库未打开" << mail.id;
        return false;
    }
    // 元数据与原始 MIME 必须原子写入：原文写失败时不能留下“UID 已登记、
    // 原文为空”的记录，否则后续增量同步会跳过它。
    const bool useSavepoint = !mail.rawMime.isEmpty();
    QSqlQuery savepoint(m_db);
    if (useSavepoint)
        savepoint.exec(QStringLiteral("SAVEPOINT dearline_save_mail"));
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO mails (id, data) VALUES (?, ?)"));
    query.addBindValue(mail.id);
    query.addBindValue(QString::fromUtf8(QJsonDocument(mail.toJson()).toJson(QJsonDocument::Compact)));
    if (!query.exec()) {
        qWarning().noquote() << "保存邮件失败:" << mail.id << query.lastError().text();
        if (useSavepoint) {
            savepoint.exec(QStringLiteral("ROLLBACK TO dearline_save_mail"));
            savepoint.exec(QStringLiteral("RELEASE dearline_save_mail"));
        }
        return false;
    }
    if (useSavepoint) {
        QSqlQuery raw(m_db);
        raw.prepare(QStringLiteral("INSERT OR REPLACE INTO raw_mime (mail_id, data) VALUES (?, ?)"));
        raw.addBindValue(mail.id);
        raw.addBindValue(mail.rawMime);
        if (!raw.exec()) {
            qWarning().noquote() << "保存原始 MIME 失败:" << mail.id << raw.lastError().text();
            savepoint.exec(QStringLiteral("ROLLBACK TO dearline_save_mail"));
            savepoint.exec(QStringLiteral("RELEASE dearline_save_mail"));
            return false;
        }
        savepoint.exec(QStringLiteral("RELEASE dearline_save_mail"));
    }
    return true;
}

bool MailStore::saveTask(const Task &task)
{
    if (!m_db.isOpen()) {
        qWarning() << "保存待办失败：数据库未打开" << task.id;
        return false;
    }
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO tasks (id, data) VALUES (?, ?)"));
    query.addBindValue(task.id);
    query.addBindValue(QString::fromUtf8(QJsonDocument(task.toJson()).toJson(QJsonDocument::Compact)));
    if (!query.exec()) {
        qWarning().noquote() << "保存待办失败:" << task.id << query.lastError().text();
        return false;
    }
    return true;
}

void MailStore::removeTaskRow(const QString &id)
{
    if (!m_db.isOpen())
        return;
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("DELETE FROM tasks WHERE id = ?"));
    query.addBindValue(id);
    query.exec();
}

void MailStore::removeMailRow(const QString &id)
{
    QSqlQuery raw(m_db);
    raw.prepare(QStringLiteral("DELETE FROM raw_mime WHERE mail_id = ?"));
    raw.addBindValue(id);
    raw.exec();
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

QString newSmtpAttemptId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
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
        if (accepts(m, m_folder, m_unreadOnly, parsed, m_currentAccountId))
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
        if (m.accountId == m_currentAccountId && m.folder == folder)
            ++n;
    }
    return n;
}

int MailStore::inboxUnread() const
{
    int n = 0;
    for (const Mail &m : m_mails) {
        if (m.accountId == m_currentAccountId && m.folder == QStringLiteral("inbox") && m.unread)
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
            if (m.accountId == m_currentAccountId && m.labels.contains(label.first))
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
    int spamCount = 0;
    for (const Mail &m : m_mails) {
        if (m.accountId != m_currentAccountId)
            continue;
        if (m.starred && m.folder != QStringLiteral("trash") && m.folder != QStringLiteral("spam"))
            ++starred;
        if (m.folder == QStringLiteral("drafts")) ++drafts;
        if (m.folder == QStringLiteral("sent")) ++sent;
        if (m.folder == QStringLiteral("archive")) ++archiveCount;
        if (m.folder == QStringLiteral("spam")) ++spamCount;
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
    list << make(QStringLiteral("trash"), QStringLiteral("回收站"), QStringLiteral("trash"),
                 folderCount(QStringLiteral("trash")), 0, QStringLiteral("folder"));
    list << make(QStringLiteral("spam"), QStringLiteral("垃圾邮件"), QStringLiteral("alert"),
                 spamCount, 0, QStringLiteral("folder"));

    for (const auto &label : m_labels) {
        int count = 0;
        for (const Mail &m : m_mails) {
            if (m.accountId == m_currentAccountId && m.labels.contains(label.first))
                ++count;
        }
        list << make(QStringLiteral("label:") + label.first, label.second,
                     QStringLiteral("folder"), count, 0, QStringLiteral("label"));
    }
    return list;
}

QVariantList MailStore::list(const QString &folder, bool unreadOnly, const QString &query,
                             int limit, int offset, const QString &accountId) const
{
    const QString targetAccount = accountId.isEmpty() ? m_currentAccountId : accountId;
    const SearchQuery parsed = normalizeQuery(SearchQuery::parse(query));
    QVector<Mail> filtered;
    for (const Mail &m : m_mails) {
        if (accepts(m, folder, unreadOnly, parsed, targetAccount))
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

QVariantList MailStore::searchMails(const QString &query, int limit, const QString &accountId) const
{
    return list(QStringLiteral("all"), false, query, limit, 0, accountId);
}

QVariantMap MailStore::mail(const QString &id) const
{
    const Mail *m = findMail(id);
    if (!m)
        return {};
    QVariantMap map = enrich(m->toJson().toVariantMap(), *m);
    map.insert(QStringLiteral("toText"), m->to.join(QStringLiteral(", ")));
    map.insert(QStringLiteral("ccText"), m->cc.join(QStringLiteral(", ")));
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
        if (otherKey == key && other.accountId == m->accountId
            && other.folder != QStringLiteral("trash") && other.folder != QStringLiteral("spam"))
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


bool MailStore::upsertRemoteMail(const Mail &mail, QString *error)
{
    return upsertRemoteMails({mail}, error) >= 0;
}

QString MailStore::dataSizeLabel() const
{
    if (m_dataDir.isEmpty())
        return QStringLiteral("—");
    qint64 bytes = 0;
    const QDir dir(m_dataDir);
    for (const QString &name : {QStringLiteral("mail.db"), QStringLiteral("mail.db-wal"),
                                QStringLiteral("mail.db-shm")}) {
        const QFileInfo info(dir.filePath(name));
        if (info.exists())
            bytes += info.size();
    }
    const double kb = double(bytes) / 1024.0;
    const double mb = kb / 1024.0;
    if (mb >= 1.0)
        return QStringLiteral("%1 MB").arg(mb, 0, 'f', mb >= 10 ? 1 : 2);
    return QStringLiteral("%1 KB").arg(kb, 0, 'f', 0);
}

QSet<QString> MailStore::knownRemoteUids(const QString &accountId, const QString &folder) const
{
    QSet<QString> uids;
    for (const Mail &m : m_mails) {
        if (m.accountId == accountId && m.remoteFolder == folder && !m.remoteUid.isEmpty())
            uids.insert(m.remoteUid);
    }
    // 已永久删除的服务器 UID 保留墓碑：服务器还在（未同步删除），
    // 不记住的话下次同步会把它当新邮件重新下载。
    for (const QString &uid : deletedRemoteUidsFor(accountId, folder))
        uids.insert(uid);
    return uids;
}

QStringList MailStore::deletedRemoteUidsFor(const QString &accountId, const QString &folder) const
{
    const QString key = QStringLiteral("deleteduids:") + accountId + QLatin1Char(':') + folder;
    const QString raw = meta(key);
    QStringList out;
    if (raw.isEmpty())
        return out;
    const QJsonArray array = QJsonDocument::fromJson(raw.toUtf8()).array();
    for (const QJsonValue &value : array)
        out << value.toString();
    return out;
}

void MailStore::addDeletedRemoteUid(const QString &accountId, const QString &folder,
                                    const QString &uid)
{
    if (uid.isEmpty())
        return;
    QStringList uids = deletedRemoteUidsFor(accountId, folder);
    if (uids.contains(uid))
        return;
    uids << uid;
    const QString key = QStringLiteral("deleteduids:") + accountId + QLatin1Char(':') + folder;
    setMeta(key, QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(uids))
                                      .toJson(QJsonDocument::Compact)));
}

void MailStore::removeDeletedRemoteUid(const QString &accountId, const QString &folder,
                                       const QString &uid)
{
    QStringList uids = deletedRemoteUidsFor(accountId, folder);
    if (!uids.removeOne(uid))
        return;
    const QString key = QStringLiteral("deleteduids:") + accountId + QLatin1Char(':') + folder;
    setMeta(key, QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(uids))
                                      .toJson(QJsonDocument::Compact)));
}

void MailStore::clearDeletedRemoteUids(const QString &accountId, const QString &folder)
{
    const QString key = QStringLiteral("deleteduids:") + accountId + QLatin1Char(':') + folder;
    setMeta(key, QString());
}

quint32 MailStore::remoteUidValidity(const QString &accountId, const QString &folder) const
{
    return meta(QStringLiteral("uidvalidity:") + accountId + QLatin1Char(':') + folder).toUInt();
}

void MailStore::setRemoteUidValidity(const QString &accountId, const QString &folder,
                                     quint32 validity)
{
    if (validity <= 0)
        return;
    setMeta(QStringLiteral("uidvalidity:") + accountId + QLatin1Char(':') + folder,
            QString::number(validity));
}

int MailStore::invalidateRemoteMappings(const QString &accountId, const QString &folder)
{
    int changed = 0;
    for (Mail &m : m_mails) {
        if (m.accountId != accountId || m.remoteFolder != folder)
            continue;
        if (m.remoteUid.isEmpty())
            continue;
        m.remoteUid.clear();
        m.remoteFolder.clear();
        saveMail(m);
        ++changed;
    }
    clearDeletedRemoteUids(accountId, folder);
    if (changed > 0) {
        rebuild();
        notifyCounts();
    }
    return changed;
}

namespace {

QString remoteKey(const Mail &mail)
{
    return mail.accountId + QChar(0x1f) + mail.remoteFolder + QChar(0x1f) + mail.remoteUid;
}

QString messageKey(const Mail &mail)
{
    return mail.accountId + QChar(0x1f) + mail.messageId;
}

// 用服务器副本更新本地邮件，但保留用户在本地做出的状态：
// 已读只能单向推进、星标只增不减、归档后的文件夹不被同步拉回收件箱。
void mergeRemote(Mail &existing, const Mail &incoming, bool *changed)
{
    const QString id = existing.id;
    const QStringList labels = existing.labels;
    const QString folder = existing.folder;
    const bool wasUnread = existing.unread;
    const bool wasStarred = existing.starred;
    const QString smtpStatus = existing.smtpStatus;
    const QString smtpError = existing.smtpError;
    const QDateTime created = existing.date;

    const bool differs = existing.subject != incoming.subject
        || existing.body != incoming.body
        || existing.fromEmail != incoming.fromEmail
        || existing.fromName != incoming.fromName
        || existing.remoteUid != incoming.remoteUid
        || existing.unread != incoming.unread
        || existing.starred != incoming.starred
        || existing.attachments.size() != incoming.attachments.size()
        || (existing.rawMime.isEmpty() && !incoming.rawMime.isEmpty())
        || !created.isValid();
    if (!differs)
        return;

    existing = incoming;
    existing.id = id;
    existing.labels = labels;
    if (!folder.isEmpty())
        existing.folder = folder;
    existing.unread = wasUnread && incoming.unread;
    existing.starred = wasStarred || incoming.starred;
    if (!smtpStatus.isEmpty()) {
        existing.smtpStatus = smtpStatus;
        existing.smtpError = smtpError;
    }
    if (existing.threadId.isEmpty())
        existing.threadId = existing.id;
    *changed = true;
}

} // namespace

int MailStore::upsertRemoteMails(const QList<Mail> &mails, QString *error)
{
    for (const Mail &mail : mails) {
        if (mail.accountId.isEmpty() || account(mail.accountId).isEmpty()) {
            if (error)
                *error = QStringLiteral("找不到账户: %1").arg(mail.accountId);
            return -1;
        }
    }
    if (mails.isEmpty())
        return 0;

    QList<int> touched;
    QList<Mail> inserted;
    QHash<int, Mail> originals; // 写入失败时回滚内存，避免界面显示未落库的邮件
    bool changed = false;

    if (mails.size() == 1) {
        // 单封插入不做索引，避免为一次 upsert 扫描整张表。
        const Mail &incoming = mails.first();
        int index = -1;
        for (int i = m_mails.size() - 1; i >= 0; --i) {
            const Mail &m = m_mails.at(i);
            if (m.accountId != incoming.accountId)
                continue;
            if (!incoming.remoteUid.isEmpty() && m.remoteUid == incoming.remoteUid
                && m.remoteFolder == incoming.remoteFolder) {
                index = i;
                break;
            }
            if (!incoming.messageId.isEmpty() && m.messageId == incoming.messageId) {
                index = i;
                break;
            }
        }
        if (index >= 0) {
            originals.insert(index, m_mails[index]);
            mergeRemote(m_mails[index], incoming, &changed);
            if (!changed) {
                originals.remove(index);
                return 0;
            }
            touched << index;
        } else {
            Mail m = incoming;
            if (m.id.isEmpty())
                m.id = newId(QStringLiteral("m"));
            if (m.threadId.isEmpty())
                m.threadId = m.id;
            m_mails << m;
            inserted << m;
            changed = true;
        }
    } else {
        // 批量插入先建索引，避免每封邮件线性扫描（同步 3000 封时是 O(n²)）。
        QHash<QString, int> byUid;
        QHash<QString, int> byMessageId;
        byUid.reserve(m_mails.size());
        byMessageId.reserve(m_mails.size());
        for (int i = 0; i < m_mails.size(); ++i) {
            const Mail &m = m_mails.at(i);
            if (!m.remoteUid.isEmpty())
                byUid.insert(remoteKey(m), i);
            if (!m.messageId.isEmpty())
                byMessageId.insert(messageKey(m), i);
        }
        for (const Mail &incoming : mails) {
            int index = -1;
            if (!incoming.remoteUid.isEmpty())
                index = byUid.value(remoteKey(incoming), -1);
            if (index < 0 && !incoming.messageId.isEmpty())
                index = byMessageId.value(messageKey(incoming), -1);
            if (index >= 0) {
                bool rowChanged = false;
                const Mail before = m_mails[index];
                mergeRemote(m_mails[index], incoming, &rowChanged);
                if (rowChanged) {
                    // 同一行在本批次里可能被合并多次：只保留第一次修改前的
                    // 快照，否则回滚会把中间版本留成“原状”。
                    if (!originals.contains(index))
                        originals.insert(index, before);
                    touched << index;
                }
            } else {
                Mail m = incoming;
                if (m.id.isEmpty())
                    m.id = newId(QStringLiteral("m"));
                if (m.threadId.isEmpty())
                    m.threadId = m.id;
                if (!m.remoteUid.isEmpty())
                    byUid.insert(remoteKey(m), int(m_mails.size()));
                if (!m.messageId.isEmpty())
                    byMessageId.insert(messageKey(m), int(m_mails.size()));
                m_mails << m;
                inserted << m;
            }
        }
        changed = !touched.isEmpty() || !inserted.isEmpty();
    }
    if (!changed)
        return 0;

    // 同一批里可能有重复 Message-ID：后一条会合并进前一条的内存记录。
    // 必须按“本地 ID 的最终状态”落库，否则用首次插入时的旧副本会覆盖新内容。
    QSet<QString> persistIds;
    for (const int index : touched)
        persistIds.insert(m_mails.at(index).id);
    for (const Mail &mail : inserted)
        persistIds.insert(mail.id);
    auto persistFinal = [this, &persistIds]() {
        bool ok = true;
        for (const QString &id : std::as_const(persistIds)) {
            const Mail *current = findMail(id);
            if (current)
                ok = saveMail(*current) && ok;
        }
        return ok;
    };
    bool saveOk = true;
    if (persistIds.size() > 1 && m_db.isOpen() && m_db.transaction()) {
        saveOk = persistFinal();
        if (saveOk)
            saveOk = m_db.commit();
        else
            m_db.rollback();
    } else {
        saveOk = persistFinal();
    }
    if (!saveOk) {
        // 恢复内存里的旧状态，并把返回错误交给调用方（MailSyncService 会显示失败）。
        for (auto it = originals.constBegin(); it != originals.constEnd(); ++it)
            m_mails[it.key()] = it.value();
        QStringList insertedIds;
        for (const Mail &mail : inserted)
            insertedIds << mail.id;
        for (int i = m_mails.size() - 1; i >= 0; --i) {
            if (insertedIds.contains(m_mails.at(i).id))
                m_mails.removeAt(i);
        }
        rebuild();
        notifyCounts();
        if (error)
            *error = QStringLiteral("邮件写入本地数据库失败");
        return -1;
    }

    for (const int index : touched)
        emit mailUpdated(m_mails.at(index).id);
    rebuild();
    notifyCounts();
    return int(inserted.size());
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
        // 撤销只恢复这次操作实际改过的字段；整封旧快照覆盖会把后台投递状态
        // （smtpStatus/Message-ID/IMAP UID 等）一起回滚，可能导致重复发送。
        Mail restored = m;
        if (const Mail *current = findMail(m.id)) {
            const QString action = record.action;
            if (action == QStringLiteral("archive") || action == QStringLiteral("trash")
                || action == QStringLiteral("move")) {
                restored = *current;
                restored.folder = m.folder;
            } else if (action == QStringLiteral("star")) {
                restored = *current;
                restored.starred = m.starred;
            } else if (action == QStringLiteral("mark_read")) {
                restored = *current;
                restored.unread = m.unread;
            } else if (action == QStringLiteral("label")) {
                restored = *current;
                restored.labels = m.labels;
            } else if (action == QStringLiteral("reply")) {
                restored = *current;
                restored.unread = m.unread;
            } else if (action == QStringLiteral("send")) {
                // 撤销 sendDraft：恢复发送前的草稿内容，但绝不能保留 pending，
                // 否则发件箱会把旧收件人/旧正文再投递一次。
                restored = m;
                restored.messageId = current->messageId;
                restored.remoteUid.clear();
                restored.remoteFolder.clear();
                restored.smtpStatus.clear();
                restored.smtpError.clear();
                restored.smtpAttempt.clear();
            } else {
                // draft 等整封编辑操作：正文恢复旧值，但投递/远端身份字段保留当前值。
                restored.smtpStatus = current->smtpStatus;
                restored.smtpError = current->smtpError;
                restored.messageId = current->messageId;
                restored.remoteUid = current->remoteUid;
                restored.remoteFolder = current->remoteFolder;
                restored.threadId = current->threadId;
            }
        }
        if (record.action == QStringLiteral("delete") && !restored.remoteUid.isEmpty()) {
            // 删除后邮箱可能被服务器重建：旧 UID 已属于另一封信，恢复时只能
            // 保留本地内容，不能继续把标志写到新 UID 上。
            QString folder = restored.remoteFolder;
            if (folder.isEmpty())
                folder = QStringLiteral("INBOX");
            const quint32 recorded = record.validityBefore.value(restored.id, 0);
            const quint32 current = remoteUidValidity(restored.accountId, folder);
            if (recorded > 0 && current > 0 && recorded != current) {
                restored.remoteUid.clear();
                restored.remoteFolder.clear();
            } else {
                removeDeletedRemoteUid(restored.accountId, restored.remoteFolder,
                                       restored.remoteUid);
            }
        }
        if (restored.folder != QStringLiteral("sent")
            && restored.smtpStatus == QStringLiteral("pending")) {
            restored.smtpStatus.clear();
            restored.smtpError.clear();
            restored.smtpAttempt.clear();
        }
        if (restored.rawMime.isEmpty() && record.rawBefore.contains(restored.id))
            restored.rawMime = record.rawBefore.value(restored.id);
        upsertInMemory(restored);
        saveMail(restored);
        emit mailUpdated(restored.id);
    }
    bool tasksTouched = false;
    for (const QString &id : record.tasksCreated) {
        for (int i = m_tasks.size() - 1; i >= 0; --i) {
            if (m_tasks.at(i).id == id) {
                m_tasks.removeAt(i);
                break;
            }
        }
        removeTaskRow(id);
        tasksTouched = true;
    }
    for (const Task &t : record.tasksBefore) {
        bool found = false;
        for (Task &existing : m_tasks) {
            if (existing.id != t.id)
                continue;
            // 撤销已同步任务的修改应当算一次新的本地编辑：保留当前服务器
            // ETag/href，恢复内容并重新标 dirty，下一次同步才会 PUT。
            const QString etag = existing.etag;
            const QString href = existing.href;
            existing.title = t.title;
            existing.notes = t.notes;
            existing.due = t.due;
            existing.priority = t.priority;
            existing.completed = t.completed;
            existing.completedAt = t.completedAt;
            existing.mailId = t.mailId;
            existing.threadId = t.threadId;
            existing.etag = etag;
            existing.href = href;
            existing.dirty = true;
            existing.updated = QDateTime::currentDateTime();
            saveTask(existing);
            found = true;
            break;
        }
        if (!found) {
            Task restored = t;
            restored.dirty = true;
            restored.updated = QDateTime::currentDateTime();
            m_tasks << restored;
            saveTask(restored);
        }
        tasksTouched = true;
    }
    rebuild();
    notifyCounts();
    if (tasksTouched) {
        emit tasksChanged();
        emit accountsChanged();
    }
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

int MailStore::emptyTrash(const QString &actor, const QString &accountId)
{
    const QString targetAccount = accountId.isEmpty() ? m_currentAccountId : accountId;
    QStringList ids;
    for (const Mail &m : std::as_const(m_mails)) {
        if (m.accountId == targetAccount && m.folder == QStringLiteral("trash"))
            ids << m.id;
    }
    if (ids.isEmpty())
        return 0;
    if (!deleteForever(ids, actor))
        return 0;
    return int(ids.size());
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
    QHash<QString, QByteArray> rawBefore;
    QHash<QString, quint32> validityBefore;
    for (const Mail &m : before) {
        const QByteArray raw = rawMime(m.id);
        if (!raw.isEmpty())
            rawBefore.insert(m.id, raw);
        if (!m.remoteUid.isEmpty()) {
            QString folder = m.remoteFolder;
            if (folder.isEmpty())
                folder = QStringLiteral("INBOX");
            const quint32 validity = remoteUidValidity(m.accountId, folder);
            if (validity > 0)
                validityBefore.insert(m.id, validity);
        }
        // 服务器副本未删除时，记住 UID，避免下一次同步又把它下载回来。
        if (!m.remoteUid.isEmpty())
            addDeletedRemoteUid(m.accountId, m.remoteFolder, m.remoteUid);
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
    rec.rawBefore = rawBefore;
    rec.validityBefore = validityBefore;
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
    if (!m)
        return {};
    // 查看原文：优先返回收取时保存的完整 MIME（保留真实邮件头），
    // 只有历史邮件没有原文时才退回本地重建。
    const QByteArray raw = rawMime(id);
    if (!raw.isEmpty())
        return QString::fromUtf8(raw);
    return buildSource(*m);
}

QList<Attachment> MailStore::materializeAttachments(const QString &mailId) const
{
    const Mail *mail = findMail(mailId);
    if (!mail)
        return {};
    QList<Attachment> out = mail->attachments;
    const QByteArray raw = rawMime(mailId);
    if (raw.isEmpty())
        return out;
    const QString baseDir = QDir(QStandardPaths::writableLocation(QStandardPaths::TempLocation))
                                .filePath(QStringLiteral("dearline-attachments/%1")
                                              .arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
    QHash<QString, int> occurrences;
    for (int index = 0; index < out.size(); ++index) {
        Attachment &attachment = out[index];
        const int occurrence = occurrences.value(attachment.name, 0);
        occurrences.insert(attachment.name, occurrence + 1);
        QByteArray data;
        if (!MimeParser::extractAttachment(raw, attachment.name, &data, nullptr, occurrence))
            continue;
        if (!QDir().mkpath(baseDir))
            continue;
        QString safeName = attachment.name;
        safeName.replace(QLatin1Char('/'), QLatin1Char('_'));
        safeName.replace(QLatin1Char('\\'), QLatin1Char('_'));
        // 同名附件必须落到不同路径，否则第二份会覆盖第一份。
        const QString target = QDir(baseDir).filePath(QStringLiteral("%1_%2")
                                                          .arg(index).arg(safeName));
        QFile file(target);
        if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            file.write(data);
            file.close();
            attachment.localPath = target;
        }
    }
    return out;
}

QByteArray MailStore::rawMime(const QString &id) const
{
    if (!m_db.isOpen())
        return {};
    QSqlQuery query(m_db);
    query.prepare(QStringLiteral("SELECT data FROM raw_mime WHERE mail_id = ?"));
    query.addBindValue(id);
    if (!query.exec() || !query.next())
        return {};
    return query.value(0).toByteArray();
}

bool MailStore::exportEml(const QString &id, const QString &path, QString *error) const
{
    const Mail *m = findMail(id);
    if (!m) {
        if (error)
            *error = QStringLiteral("找不到邮件: %1").arg(id);
        return false;
    }
    QByteArray payload = rawMime(id);
    if (payload.isEmpty()) {
        const QVariantMap sender = account(m->accountId);
        // 历史收件没有 raw_mime 时，From 必须用邮件自身保存的发件人，
        // 不能拿本地账户身份重建。
        const QString fromName = m->fromName.isEmpty()
            ? sender.value(QStringLiteral("name")).toString() : m->fromName;
        const QString fromEmail = m->fromEmail.isEmpty()
            ? sender.value(QStringLiteral("email")).toString() : m->fromEmail;
        payload = MimeParser::build(*m, fromName, fromEmail);
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("无法写入: %1").arg(path);
        return false;
    }
    file.write(payload);
    file.close();
    return true;
}

QString MailStore::send(const QStringList &to, const QString &subject, const QString &body,
                        const QString &actor, QString *error, const QString &htmlBody,
                        const QStringList &cc, const QString &inReplyTo,
                        const QStringList &references, const QString &threadId,
                        const QString &accountId)
{
    return send(to, subject, body, {}, actor, error, htmlBody, cc, inReplyTo, references, threadId,
                accountId);
}

QString MailStore::send(const QStringList &to, const QString &subject, const QString &body,
                        const QList<Attachment> &attachments, const QString &actor, QString *error,
                        const QString &htmlBody, const QStringList &cc, const QString &inReplyTo,
                        const QStringList &references, const QString &threadId,
                        const QString &accountId)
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
    const QString targetAccount =
        accountId.isEmpty() ? m_currentAccountId : accountId;
    if (targetAccount.isEmpty()) {
        if (error)
            *error = QStringLiteral("请先添加邮箱账户");
        return {};
    }
    if (account(targetAccount).isEmpty()) {
        if (error)
            *error = QStringLiteral("找不到发信账户");
        return {};
    }
    for (const Attachment &attachment : cleanAttachments(attachments)) {
        const QFileInfo info(attachment.localPath);
        if (attachment.localPath.isEmpty() || !info.exists() || !info.isFile()
            || !info.isReadable()) {
            if (error)
                *error = QStringLiteral("附件「%1」未下载或无法读取，邮件未发送")
                             .arg(attachment.name);
            return {};
        }
    }

    Mail m;
    m.id = newId(QStringLiteral("m"));
    m.accountId = targetAccount;
    m.threadId = threadId.isEmpty() ? m.id : threadId;
    m.inReplyTo = inReplyTo;
    m.references = references;
    m.fromName = QStringLiteral("我");
    const QVariantMap senderAccount = account(targetAccount);
    m.fromEmail = senderAccount.value(QStringLiteral("email")).toString();
    if (m.fromEmail.isEmpty())
        m.fromEmail = QStringLiteral("me@dearline.app");
    m.to = recipients;
    m.subject = subject.trimmed().isEmpty() ? QStringLiteral("(无主题)") : subject.trimmed();
    m.body = body;
    m.bodyHtml = htmlBody; // 选了 HTML 发送格式时同时带 HTML 正文
    m.date = QDateTime::currentDateTime();
    m.folder = QStringLiteral("sent");
    m.avatar = QStringLiteral("我");
    m.attachments = cleanAttachments(attachments);
    for (const QString &r : cc) {
        if (!r.trimmed().isEmpty() && !m.cc.contains(r.trimmed()))
            m.cc << r.trimmed();
    }
    m.smtpStatus = accountUsesSmtp(targetAccount) ? QStringLiteral("pending")
                                                    : QStringLiteral("local");
    if (m.smtpStatus == QStringLiteral("pending"))
        m.smtpAttempt = newSmtpAttemptId();

    // 先落库，失败就不要把“已发送”留在内存里误导界面。
    if (!saveMail(m)) {
        if (error)
            *error = QStringLiteral("保存邮件失败：数据库写入失败");
        return {};
    }
    upsertInMemory(m);
    if (m.smtpStatus == QStringLiteral("pending"))
        emit outboxQueued();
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
                             const QString &actor, QString *error, const QString &htmlBody,
                             const QStringList &cc, const QString &inReplyTo,
                             const QStringList &references, const QString &threadId)
{
    Mail *draft = findMail(draftId);
    if (!draft) {
        if (error)
            *error = QStringLiteral("找不到草稿: %1").arg(draftId);
        return {};
    }
    if (draft->folder != QStringLiteral("drafts")) {
        if (error)
            *error = QStringLiteral("只能发送草稿箱里的邮件");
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
    for (const Attachment &attachment : cleanAttachments(attachments)) {
        const QFileInfo info(attachment.localPath);
        if (attachment.localPath.isEmpty() || !info.exists() || !info.isFile()
            || !info.isReadable()) {
            if (error)
                *error = QStringLiteral("附件「%1」未下载或无法读取，邮件未发送")
                             .arg(attachment.name);
            return {};
        }
    }

    const Mail before = *draft;
    draft->to = recipients;
    draft->subject = subject.trimmed().isEmpty() ? QStringLiteral("(无主题)") : subject.trimmed();
    draft->body = body;
    draft->bodyHtml = htmlBody;
    draft->date = QDateTime::currentDateTime();
    if (!threadId.isEmpty())
        draft->threadId = threadId;
    if (!inReplyTo.isEmpty())
        draft->inReplyTo = inReplyTo;
    if (!references.isEmpty())
        draft->references = references;
    draft->folder = QStringLiteral("sent");
    draft->attachments = cleanAttachments(attachments);
    draft->cc.clear();
    for (const QString &r : cc) {
        if (!r.trimmed().isEmpty())
            draft->cc << r.trimmed();
    }
    draft->smtpStatus = accountUsesSmtp(draft->accountId) ? QStringLiteral("pending")
                                                          : QStringLiteral("local");
    if (draft->smtpStatus == QStringLiteral("pending"))
        draft->smtpAttempt = newSmtpAttemptId();
    if (!saveMail(*draft)) {
        *draft = before;
        if (error)
            *error = QStringLiteral("保存邮件失败：数据库写入失败");
        return {};
    }
    if (draft->smtpStatus == QStringLiteral("pending"))
        emit outboxQueued();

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
                         const QString &actor, QString *error, bool toList)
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
    replyMail.accountId = original.accountId;
    replyMail.threadId = original.threadId.isEmpty() ? original.id : original.threadId;
    replyMail.fromName = QStringLiteral("我");
    replyMail.fromEmail = account(original.accountId).value(QStringLiteral("email")).toString();
    if (replyMail.fromEmail.isEmpty())
        replyMail.fromEmail = QStringLiteral("me@dearline.app");
    const QString myEmail = replyMail.fromEmail;
    auto addUnique = [&myEmail](QStringList *list, const QString &address) {
        const QString trimmed = address.trimmed();
        if (trimmed.isEmpty())
            return;
        const QString email = emailOfAddress(trimmed);
        if (email.isEmpty() || email.compare(myEmail, Qt::CaseInsensitive) == 0)
            return;
        for (const QString &existing : *list) {
            if (emailOfAddress(existing).compare(email, Qt::CaseInsensitive) == 0)
                return;
        }
        *list << trimmed;
    };
    const QString fromAddress = displayAddress(original.fromName, original.fromEmail);
    // 列表地址：List-Post 优先，其次 Reply-To
    const QString listAddress = !original.listPost.isEmpty()
        ? original.listPost
        : (!original.replyTo.isEmpty() ? original.replyTo : QString());
    if (toList) {
        addUnique(&replyMail.to, listAddress.isEmpty() ? fromAddress : listAddress);
    } else if (replyAll) {
        addUnique(&replyMail.to, fromAddress);
        if (!listAddress.isEmpty())
            addUnique(&replyMail.to, listAddress);
        for (const QString &r : original.to)
            addUnique(&replyMail.to, r);
        for (const QString &r : original.cc)
            addUnique(&replyMail.cc, r);
    } else {
        // 普通回复：Reply-To 优先（列表邮件常把列表地址放在 Reply-To）
        addUnique(&replyMail.to,
                  original.replyTo.isEmpty() ? fromAddress : original.replyTo);
    }
    replyMail.subject = subjectWithPrefix(original.subject, QStringLiteral("Re:"));
    if (!original.messageId.isEmpty()) {
        replyMail.inReplyTo = original.messageId;
        replyMail.references = original.references;
        if (!replyMail.references.contains(original.messageId))
            replyMail.references << original.messageId;
    }
    replyMail.body = body;
    if (!replyMail.body.endsWith(QLatin1Char('\n')))
        replyMail.body += QLatin1Char('\n');
    // 邮件列表按内核惯例用 "On <date>, <author> wrote:"，普通邮件保持中文模板。
    if (!original.listId.isEmpty() || !original.listPost.isEmpty()) {
        const QString stamp = original.date.isValid()
            ? original.date.toString(QStringLiteral("ddd, MMM d, yyyy 'at' HH:mm"))
            : original.dateLabel();
        replyMail.body += QStringLiteral("\nOn %1, %2 wrote:\n%3")
                              .arg(stamp, original.fromName, quoteBody(original.body));
    } else {
        replyMail.body += QStringLiteral("\n------------------\n在 %1，%2 写道：\n%3")
                              .arg(original.dateLabel(), original.fromName, quoteBody(original.body));
    }
    replyMail.date = QDateTime::currentDateTime();
    replyMail.folder = QStringLiteral("sent");
    replyMail.avatar = QStringLiteral("我");
    replyMail.smtpStatus = accountUsesSmtp(replyMail.accountId) ? QStringLiteral("pending")
                                                                : QStringLiteral("local");

    if (replyMail.smtpStatus == QStringLiteral("pending"))
        replyMail.smtpAttempt = newSmtpAttemptId();
    if (!saveMail(replyMail)) {
        if (error)
            *error = QStringLiteral("保存回复失败：数据库写入失败");
        return {};
    }
    upsertInMemory(replyMail);
    if (replyMail.smtpStatus == QStringLiteral("pending"))
        emit outboxQueued();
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
    fwd.accountId = original.accountId;
    fwd.threadId = fwd.id;
    fwd.fromName = QStringLiteral("我");
    fwd.fromEmail = account(original.accountId).value(QStringLiteral("email")).toString();
    if (fwd.fromEmail.isEmpty())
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
    fwd.attachments = materializeAttachments(original.id);
    fwd.smtpStatus = accountUsesSmtp(fwd.accountId) ? QStringLiteral("pending") : QStringLiteral("local");

    if (fwd.smtpStatus == QStringLiteral("pending"))
        fwd.smtpAttempt = newSmtpAttemptId();
    if (!saveMail(fwd)) {
        if (error)
            *error = QStringLiteral("保存转发失败：数据库写入失败");
        return {};
    }
    upsertInMemory(fwd);
    if (fwd.smtpStatus == QStringLiteral("pending"))
        emit outboxQueued();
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
                             const QString &body, const QString &actor, const QString &htmlBody,
                             const QStringList &cc, const QString &inReplyTo,
                             const QStringList &references, const QString &threadId,
                             const QString &accountId)
{
    return saveDraft(draftId, to, subject, body, {}, actor, htmlBody, cc, inReplyTo, references,
                     threadId, accountId);
}

QString MailStore::saveDraft(const QString &draftId, const QStringList &to, const QString &subject,
                             const QString &body, const QList<Attachment> &attachments,
                             const QString &actor, const QString &htmlBody, const QStringList &cc,
                             const QString &inReplyTo, const QStringList &references,
                             const QString &threadId, const QString &accountId)
{
    Mail *existing = draftId.isEmpty() ? nullptr : findMail(draftId);
    if (existing && existing->folder == QStringLiteral("drafts")) {
        const Mail before = *existing;
        existing->to = to;
        existing->subject = subject.trimmed().isEmpty() ? QStringLiteral("(无主题)") : subject.trimmed();
        existing->body = body;
        existing->bodyHtml = htmlBody;
        existing->date = QDateTime::currentDateTime();
        if (!threadId.isEmpty())
            existing->threadId = threadId;
        if (!inReplyTo.isEmpty())
            existing->inReplyTo = inReplyTo;
        if (!references.isEmpty())
            existing->references = references;
        existing->attachments = cleanAttachments(attachments);
        existing->cc.clear();
        for (const QString &r : cc) {
            if (!r.trimmed().isEmpty())
                existing->cc << r.trimmed();
        }
        if (!saveMail(*existing)) {
            *existing = before;
            return {};
        }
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

    const QString targetAccount = accountId.isEmpty() ? m_currentAccountId : accountId;
    if (targetAccount.isEmpty() || account(targetAccount).isEmpty())
        return {};
    Mail m;
    m.id = newId(QStringLiteral("m"));
    m.accountId = targetAccount;
    m.threadId = threadId.isEmpty() ? m.id : threadId;
    m.inReplyTo = inReplyTo;
    m.references = references;
    m.fromName = QStringLiteral("我");
    m.fromEmail = account(targetAccount).value(QStringLiteral("email")).toString();
    if (m.fromEmail.isEmpty())
        m.fromEmail = QStringLiteral("me@dearline.app");
    m.to = to;
    m.subject = subject.trimmed().isEmpty() ? QStringLiteral("(无主题)") : subject.trimmed();
    m.body = body;
    m.bodyHtml = htmlBody;
    m.date = QDateTime::currentDateTime();
    m.folder = QStringLiteral("drafts");
    m.avatar = QStringLiteral("我");
    m.attachments = cleanAttachments(attachments);
    for (const QString &r : cc) {
        if (!r.trimmed().isEmpty())
            m.cc << r.trimmed();
    }
    if (!saveMail(m))
        return {};
    upsertInMemory(m);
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
