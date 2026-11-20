#pragma once

#include "core/Account.h"
#include "core/MailListModel.h"
#include "core/MailTypes.h"
#include "core/SearchQuery.h"
#include "core/Task.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QSqlDatabase>
#include <QTimer>
#include <QVariantList>
#include <QVector>

namespace Dearline {

class MailStore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(Dearline::MailListModel *model READ model CONSTANT)
    Q_PROPERTY(QString folder READ folder NOTIFY filterChanged)
    Q_PROPERTY(bool unreadOnly READ unreadOnly NOTIFY filterChanged)
    Q_PROPERTY(QString query READ query NOTIFY filterChanged)
    Q_PROPERTY(QString listTitle READ listTitle NOTIFY filterChanged)
    Q_PROPERTY(int inboxUnread READ inboxUnread NOTIFY countsChanged)
    Q_PROPERTY(QVariantList folders READ folderList NOTIFY countsChanged)
    Q_PROPERTY(QVariantList labels READ labels NOTIFY countsChanged)
    Q_PROPERTY(QVariantList taskList READ taskList NOTIFY tasksChanged)
    Q_PROPERTY(QVariantList accountList READ accountList NOTIFY accountsChanged)
    Q_PROPERTY(QString currentAccountId READ currentAccountId NOTIFY currentAccountChanged)
    Q_PROPERTY(QString currentAccountName READ currentAccountName NOTIFY currentAccountChanged)
    Q_PROPERTY(QString currentAccountEmail READ currentAccountEmail NOTIFY currentAccountChanged)
    Q_PROPERTY(bool threaded READ threaded NOTIFY viewChanged)
    Q_PROPERTY(int sortMode READ sortMode NOTIFY viewChanged)
    Q_PROPERTY(QString signature READ signature NOTIFY signatureChanged)

public:
    explicit MailStore(QObject *parent = nullptr);
    ~MailStore() override;

    // 默认不写入演示邮件；需要演示数据时在 open() 之前打开。
    void setDemoSeed(bool enabled) { m_demoSeed = enabled; }
    bool open(const QString &dataDir, QString *error = nullptr);
    void close();
    QString dataDir() const { return m_dataDir; }

    MailListModel *model() const { return m_model; }

    QString folder() const { return m_folder; }
    bool unreadOnly() const { return m_unreadOnly; }
    QString query() const { return m_query; }
    QString listTitle() const;
    int inboxUnread() const;
    QVariantList folderList() const;
    QVariantList labels() const;
    QString labelName(const QString &id) const;

    QVariantList taskList(const QString &accountId = QString()) const;
    QVariantMap task(const QString &id) const;
    int openTaskCount(const QString &accountId = QString()) const;

    QVariantList accountList() const;
    QVariantMap account(const QString &id) const;
    QVariantMap accountConfig(const QString &id) const;
    QString currentAccountId() const { return m_currentAccountId; }
    QString currentAccountName() const;
    QString currentAccountEmail() const;
    QString createAccount(const QString &name, const QString &email, const QString &color,
                          QString *error = nullptr);
    bool updateAccount(const QString &id, const QVariantMap &fields, QString *error = nullptr);
    bool deleteAccount(const QString &id, QString *error = nullptr);
    bool setCurrentAccount(const QString &id);

    bool threaded() const { return m_threaded; }
    int sortMode() const { return m_sortMode; }
    void setThreaded(bool threaded);
    void setSortMode(int mode);
    void setView(bool threaded, int sortMode);

    QString signature() const { return m_signature; }
    void setSignature(const QString &signature);

    void setFolder(const QString &folder);
    void setUnreadOnly(bool unreadOnly);
    void setQuery(const QString &query);
    void setFilter(const QString &folder, bool unreadOnly, const QString &query);

    QVariantList list(const QString &folder, bool unreadOnly, const QString &query,
                      int limit, int offset, const QString &accountId = QString()) const;
    QVariantList searchMails(const QString &query, int limit, const QString &accountId = QString()) const;
    QVariantMap mail(const QString &id) const;
    QVariantList threadMails(const QString &id) const;
    bool contains(const QString &id) const;
    // 数据目录里 SQLite 文件的实际占用，用于设置页展示。
    Q_INVOKABLE QString dataSizeLabel() const;

    bool upsertRemoteMail(const Mail &mail, QString *error = nullptr);
    int upsertRemoteMails(const QList<Mail> &mails, QString *error = nullptr);
    QSet<QString> knownRemoteUids(const QString &accountId, const QString &folder) const;
    // 邮箱 UIDVALIDITY：变化时旧 UID 映射全部作废，并清掉该文件夹的删除墓碑。
    quint32 remoteUidValidity(const QString &accountId, const QString &folder) const;
    void setRemoteUidValidity(const QString &accountId, const QString &folder, quint32 validity);
    int invalidateRemoteMappings(const QString &accountId, const QString &folder);
    QVariantList activities() const { return m_activities; }

    bool archive(const QStringList &ids, const QString &actor = QStringLiteral("ui"));
    bool trash(const QStringList &ids, const QString &actor = QStringLiteral("ui"));
    bool move(const QStringList &ids, const QString &folder, const QString &actor = QStringLiteral("ui"));
    bool star(const QStringList &ids, bool starred, const QString &actor = QStringLiteral("ui"));
    bool markRead(const QStringList &ids, bool read, const QString &actor = QStringLiteral("ui"));
    bool hasLabel(const QString &id) const;
    bool setLabel(const QString &id, const QString &label, bool add, const QString &actor = QStringLiteral("ui"));
    bool deleteForever(const QStringList &ids, const QString &actor = QStringLiteral("ui"));
    int emptyTrash(const QString &actor = QStringLiteral("ui"),
                   const QString &accountId = QString());

    QString createLabel(const QString &name, const QString &actor = QStringLiteral("ui"));
    bool deleteLabel(const QString &id, const QString &actor = QStringLiteral("ui"));

    QString createTask(const QString &title, const QDateTime &due, const QString &notes = QString(),
                       const QString &mailId = QString(), int priority = 1,
                       const QString &accountId = QString(), const QString &actor = QStringLiteral("ui"),
                       QString *error = nullptr);
    bool updateTask(const QString &id, const QVariantMap &fields,
                    const QString &actor = QStringLiteral("ui"), QString *error = nullptr);
    bool completeTask(const QString &id, bool completed,
                      const QString &actor = QStringLiteral("ui"));
    bool deleteTask(const QString &id, const QString &actor = QStringLiteral("ui"));
    void checkReminders(const QDateTime &now = QDateTime::currentDateTime());

    bool accountUsesSmtp(const QString &accountId) const;
    QVariantList pendingOutbox() const;
    QVariantList failedOutbox() const;
    int failedOutboxCount(const QString &accountId = QString()) const;
    // 把发送失败的邮件重新排进发件箱（id 为空表示全部），返回重新排队的数量。
    int retryOutbox(const QString &id = QString());
    // 只重试指定账户的失败邮件（列表里的失败数量就是按当前账户统计的）。
    int retryOutboxForAccount(const QString &accountId);
    bool setSmtpResult(const QString &id, const QString &status, const QString &error = QString(),
                       const QString &attemptId = QString());
    // 发送前确保这封 pending 邮件有唯一投递版本（旧版本/重启场景也能补齐）。
    QString ensureSmtpAttempt(const QString &id);
    // 真正连 SMTP 前先持久化“投递中”；写失败时调用方不应发送。
    bool beginSmtpDelivery(const QString &id, const QString &attempt);
    bool setMessageId(const QString &id, const QString &messageId);

    QVariantList syncTasks(const QString &accountId) const;
    bool applyRemoteTask(const Task &task, QString *error = nullptr);
    bool markTaskSynced(const QString &id, const QString &etag, const QString &href);
    // 等值上传：只有任务仍停留在上传时的 updated 版本才清 dirty，
    // 避免 PUT 期间的新编辑被旧响应标成已同步。
    bool markTaskSyncedIfVersion(const QString &id, qint64 expectedUpdatedMs,
                                 const QString &etag, const QString &href);
    // 只更新已确认的远端版本信息，保留本地内容和 dirty（冲突等待上传）。
    bool updateTaskRemoteInfo(const QString &id, const QString &etag, const QString &href);

    QString source(const QString &id) const;
    // 收到的原始 MIME（用于导出 EML、转发带附件时取原始内容）。
    QByteArray rawMime(const QString &id) const;
    // 转发时把原始 MIME 里的附件内容写入临时文件，返回带 localPath 的附件列表。
    // 原始 MIME 缺失或抽取失败时保留元数据（localPath 为空，发送前会报错）。
    QList<Attachment> materializeAttachments(const QString &mailId) const;
    bool exportEml(const QString &id, const QString &path, QString *error = nullptr) const;

    QString send(const QStringList &to, const QString &subject, const QString &body,
                 const QString &actor = QStringLiteral("ui"), QString *error = nullptr,
                 const QString &htmlBody = QString(), const QStringList &cc = {},
                 const QString &inReplyTo = {}, const QStringList &references = {},
                 const QString &threadId = {}, const QString &accountId = {});
    QString send(const QStringList &to, const QString &subject, const QString &body,
                 const QList<Attachment> &attachments, const QString &actor = QStringLiteral("ui"),
                 QString *error = nullptr, const QString &htmlBody = QString(),
                 const QStringList &cc = {}, const QString &inReplyTo = {},
                 const QStringList &references = {}, const QString &threadId = {},
                 const QString &accountId = {});
    QString sendDraft(const QString &draftId, const QStringList &to, const QString &subject,
                      const QString &body, const QList<Attachment> &attachments,
                      const QString &actor = QStringLiteral("ui"), QString *error = nullptr,
                      const QString &htmlBody = QString(), const QStringList &cc = {},
                      const QString &inReplyTo = {}, const QStringList &references = {},
                      const QString &threadId = {});
    QString reply(const QString &id, const QString &body, bool replyAll,
                  const QString &actor = QStringLiteral("ui"), QString *error = nullptr,
                  bool toList = false);
    QString forward(const QString &id, const QStringList &to, const QString &body,
                    const QString &actor = QStringLiteral("ui"), QString *error = nullptr);
    QString saveDraft(const QString &draftId, const QStringList &to, const QString &subject,
                      const QString &body, const QString &actor = QStringLiteral("ui"),
                      const QString &htmlBody = QString(), const QStringList &cc = {},
                      const QString &inReplyTo = {}, const QStringList &references = {},
                      const QString &threadId = {}, const QString &accountId = {});
    QString saveDraft(const QString &draftId, const QStringList &to, const QString &subject,
                      const QString &body, const QList<Attachment> &attachments,
                      const QString &actor = QStringLiteral("ui"),
                      const QString &htmlBody = QString(), const QStringList &cc = {},
                      const QString &inReplyTo = {}, const QStringList &references = {},
                      const QString &threadId = {}, const QString &accountId = {});

    bool canUndo() const { return !m_undo.isEmpty(); }
    QString undoLabel() const;
    bool undoLast(const QString &actor = QStringLiteral("ui"), QString *summary = nullptr);

    QString meta(const QString &key, const QString &defaultValue = QString()) const;
    void setMeta(const QString &key, const QString &value);

signals:
    void changed();
    void countsChanged();
    void filterChanged();
    void viewChanged();
    void signatureChanged();
    void mailUpdated(const QString &id);
    void activity(const QVariantMap &entry);
    void tasksChanged();
    void accountsChanged();
    void outboxQueued();
    void currentAccountChanged();
    void taskReminder(const QVariantMap &task);

private:
    struct UndoRecord {
        QString label;
        QString actor;
        QString action;
        QVector<Mail> before;
        QHash<QString, QByteArray> rawBefore; // 撤销永久删除时恢复原始 MIME
        QHash<QString, quint32> validityBefore; // 删除时该文件夹的 UIDVALIDITY
        QStringList created;
        QVector<Task> tasksBefore;
        QStringList tasksCreated;
    };

    void rebuild();
    void loadAll();
    void loadLabels();
    void loadSettings();
    void loadAccounts();
    void loadTasks();
    bool saveMail(const Mail &mail);
    QStringList deletedRemoteUidsFor(const QString &accountId, const QString &folder) const;
    void addDeletedRemoteUid(const QString &accountId, const QString &folder, const QString &uid);
    void removeDeletedRemoteUid(const QString &accountId, const QString &folder, const QString &uid);
    void clearDeletedRemoteUids(const QString &accountId, const QString &folder);
    void saveAccount(const Account &account);
    bool saveTask(const Task &task);
    void removeTaskRow(const QString &id);
    void removeMailRow(const QString &id);
    bool upsertInMemory(const Mail &mail);
    Mail *findMail(const QString &id);
    const Mail *findMail(const QString &id) const;
    Task *findTask(const QString &id);
    const Task *findTask(const QString &id) const;
    QVariantMap taskMap(const Task &task) const;
    QVariantMap accountMap(const Account &account) const;
    QString newId(const QString &prefix) const;
    void recordActivity(const QString &actor, const QString &action, const QString &summary,
                        bool undoable = true);
    void pushUndo(UndoRecord record);
    int folderCount(const QString &folder) const;
    QHash<QString, QString> labelNames() const;
    SearchQuery normalizeQuery(SearchQuery query) const;
    QVariantMap enrich(QVariantMap map, const Mail &mail) const;
    QString buildSource(const Mail &mail) const;
    void notifyCounts();
    // SMTP 已经被服务器接收、但本地状态写盘失败时的兜底记录：
    // 防止重启后仍把 pending 邮件再投递一次。
    void loadSmtpAccepted();
    void loadSmtpInflight();
    void migrateHtmlLayouts();
    bool persistSmtpAccepted();
    bool persistSmtpInflight();
    void rememberSmtpAccepted(const QString &mailId);
    void forgetSmtpAccepted(const QString &mailId);
    void clearSmtpInflight(const QString &mailId);

    MailListModel *m_model = nullptr;
    QVector<Mail> m_mails;
    QVector<Task> m_tasks;
    QVector<Account> m_accounts;
    QString m_currentAccountId = QStringLiteral("team");
    QVariantList m_activities;
    QVector<UndoRecord> m_undo;
    QSqlDatabase m_db;
    QString m_connectionName;
    QString m_dataDir;
    QString m_folder = QStringLiteral("inbox");
    bool m_unreadOnly = false;
    QString m_query;
    bool m_threaded = false;
    int m_sortMode = 0;
    QString m_signature;
    QVector<QPair<QString, QString>> m_labels; // id, name
    QTimer m_reminderTimer;
    bool m_demoSeed = false;
    QSet<QString> m_smtpAccepted;
    QHash<QString, QString> m_smtpInflight; // mailId -> attempt（等待服务器结果）
    int m_activitySeq = 0;
};

} // namespace Dearline
