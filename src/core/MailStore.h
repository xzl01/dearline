#pragma once

#include "core/MailListModel.h"
#include "core/MailTypes.h"
#include "core/SearchQuery.h"

#include <QJsonObject>
#include <QObject>
#include <QSqlDatabase>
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
    Q_PROPERTY(bool threaded READ threaded NOTIFY viewChanged)
    Q_PROPERTY(int sortMode READ sortMode NOTIFY viewChanged)
    Q_PROPERTY(QString signature READ signature NOTIFY signatureChanged)

public:
    explicit MailStore(QObject *parent = nullptr);
    ~MailStore() override;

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
                      int limit, int offset) const;
    QVariantList searchMails(const QString &query, int limit) const;
    QVariantMap mail(const QString &id) const;
    QVariantList threadMails(const QString &id) const;
    bool contains(const QString &id) const;
    QStringList allIds() const;
    QVariantList activities() const { return m_activities; }

    bool archive(const QStringList &ids, const QString &actor = QStringLiteral("ui"));
    bool trash(const QStringList &ids, const QString &actor = QStringLiteral("ui"));
    bool move(const QStringList &ids, const QString &folder, const QString &actor = QStringLiteral("ui"));
    bool star(const QStringList &ids, bool starred, const QString &actor = QStringLiteral("ui"));
    bool markRead(const QStringList &ids, bool read, const QString &actor = QStringLiteral("ui"));
    bool setLabel(const QString &id, const QString &label, bool add, const QString &actor = QStringLiteral("ui"));
    bool deleteForever(const QStringList &ids, const QString &actor = QStringLiteral("ui"));
    bool setUnreadFromAgent(const QStringList &ids, bool read, const QString &actor);

    QString createLabel(const QString &name, const QString &actor = QStringLiteral("ui"));
    bool deleteLabel(const QString &id, const QString &actor = QStringLiteral("ui"));

    QString source(const QString &id) const;
    bool exportEml(const QString &id, const QString &path, QString *error = nullptr) const;

    QString send(const QStringList &to, const QString &subject, const QString &body,
                 const QString &actor = QStringLiteral("ui"), QString *error = nullptr);
    QString send(const QStringList &to, const QString &subject, const QString &body,
                 const QList<Attachment> &attachments, const QString &actor = QStringLiteral("ui"),
                 QString *error = nullptr);
    QString sendDraft(const QString &draftId, const QStringList &to, const QString &subject,
                      const QString &body, const QList<Attachment> &attachments,
                      const QString &actor = QStringLiteral("ui"), QString *error = nullptr);
    QString reply(const QString &id, const QString &body, bool replyAll,
                  const QString &actor = QStringLiteral("ui"), QString *error = nullptr);
    QString forward(const QString &id, const QStringList &to, const QString &body,
                    const QString &actor = QStringLiteral("ui"), QString *error = nullptr);
    QString saveDraft(const QString &draftId, const QStringList &to, const QString &subject,
                      const QString &body, const QString &actor = QStringLiteral("ui"));
    QString saveDraft(const QString &draftId, const QStringList &to, const QString &subject,
                      const QString &body, const QList<Attachment> &attachments,
                      const QString &actor = QStringLiteral("ui"));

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

private:
    struct UndoRecord {
        QString label;
        QString actor;
        QString action;
        QVector<Mail> before;
        QStringList created;
    };

    void rebuild();
    void loadAll();
    void loadLabels();
    void loadSettings();
    void saveMail(const Mail &mail);
    void removeMailRow(const QString &id);
    bool upsertInMemory(const Mail &mail);
    Mail *findMail(const QString &id);
    const Mail *findMail(const QString &id) const;
    QString newId(const QString &prefix) const;
    void recordActivity(const QString &actor, const QString &action, const QString &summary,
                        bool undoable = true);
    void pushUndo(UndoRecord record);
    bool matchesFilter(const Mail &mail) const;
    int folderCount(const QString &folder) const;
    QHash<QString, QString> labelNames() const;
    SearchQuery normalizeQuery(SearchQuery query) const;
    QVariantMap enrich(QVariantMap map, const Mail &mail) const;
    QString buildSource(const Mail &mail) const;
    void notifyCounts();

    MailListModel *m_model = nullptr;
    QVector<Mail> m_mails;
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
    int m_activitySeq = 0;
};

} // namespace Dearline
