#pragma once

#include "core/MailStore.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

class QNetworkAccessManager;

namespace Dearline {

class TaskSync;
class MailSyncService;
class OutboxService;
class AssistantService;

class AppController : public QObject
{
    Q_OBJECT

public:
    // 需要用户二次确认的破坏性操作。
    enum class ConfirmKind { None, EmptyTrash, DeleteForever };
    Q_PROPERTY(Dearline::MailStore *store READ store CONSTANT)
    Q_PROPERTY(QVariantMap selectedMail READ selectedMail NOTIFY selectedChanged)
    // 阅读器实际显示的 HTML：远程图片下载完成后替换为 data URI。
    Q_PROPERTY(QString readerHtml READ readerHtml NOTIFY readerHtmlChanged)
    // WebEngine 用的 HTML：保留原始布局/签名，不做拍平。
    Q_PROPERTY(QString webHtml READ webHtml NOTIFY selectedChanged)
    // 大 HTML（内嵌截图超过 WebEngine loadHtml 的 2MB 限制）落盘后给 file URL。
    Q_PROPERTY(QString webHtmlUrl READ webHtmlUrl NOTIFY selectedChanged)
    Q_PROPERTY(QString webBaseCss READ webBaseCss CONSTANT)
    // 编译时是否带 Qt WebEngine；没有时 QML 走 TextEdit 富文本。
    Q_PROPERTY(bool webEngineAvailable READ webEngineAvailable CONSTANT)
    Q_PROPERTY(QString selectedId READ selectedId NOTIFY selectedChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectedChanged)
    Q_PROPERTY(QVariantList threadMails READ threadMails NOTIFY threadChanged)
    Q_PROPERTY(QString toastText READ toastText NOTIFY toastChanged)
    Q_PROPERTY(bool toastVisible READ toastVisible NOTIFY toastChanged)
    Q_PROPERTY(bool toastUndoable READ toastUndoable NOTIFY toastChanged)
    Q_PROPERTY(QVariantList activities READ activities NOTIFY activitiesChanged)
    Q_PROPERTY(int agentClients READ agentClients NOTIFY agentClientsChanged)
    Q_PROPERTY(bool agentPanelVisible READ agentPanelVisible NOTIFY agentPanelVisibleChanged)
    Q_PROPERTY(bool composeVisible READ composeVisible NOTIFY composeChanged)
    Q_PROPERTY(bool settingsVisible READ settingsVisible NOTIFY settingsVisibleChanged)
    Q_PROPERTY(QVariantMap composeData READ composeData NOTIFY composeChanged)
    Q_PROPERTY(int composeRevision READ composeRevision NOTIFY composeChanged)
    Q_PROPERTY(QString composeFormat READ composeFormat NOTIFY composeChanged)
    Q_PROPERTY(bool mailMonospace READ mailMonospace NOTIFY mailMonospaceChanged)
    Q_PROPERTY(bool mailNoWrap READ mailNoWrap NOTIFY mailNoWrapChanged)
    Q_PROPERTY(int syncLimit READ syncLimit NOTIFY syncLimitChanged)
    Q_PROPERTY(QString folder READ folder NOTIFY filterStateChanged)
    Q_PROPERTY(bool unreadOnly READ unreadOnly NOTIFY filterStateChanged)
    Q_PROPERTY(QString query READ query NOTIFY filterStateChanged)
    Q_PROPERTY(QString listTitle READ listTitle NOTIFY filterStateChanged)
    Q_PROPERTY(bool threaded READ threaded NOTIFY viewStateChanged)
    Q_PROPERTY(int sortMode READ sortMode NOTIFY viewStateChanged)
    Q_PROPERTY(QString signature READ signature NOTIFY signatureChanged)
    Q_PROPERTY(bool sourceVisible READ sourceVisible NOTIFY sourceChanged)
    Q_PROPERTY(bool labelsVisible READ labelsVisible NOTIFY labelsVisibleChanged)
    Q_PROPERTY(QString sourceText READ sourceText NOTIFY sourceChanged)
    Q_PROPERTY(QVariantList tasks READ tasks NOTIFY tasksChanged)
    Q_PROPERTY(QVariantList accounts READ accounts NOTIFY accountsChanged)
    Q_PROPERTY(QString currentAccountId READ currentAccountId NOTIFY currentAccountChanged)
    Q_PROPERTY(bool todoVisible READ todoVisible NOTIFY todoVisibleChanged)
    Q_PROPERTY(int openTaskCount READ openTaskCount NOTIFY tasksChanged)
    Q_PROPERTY(bool syncing READ syncing NOTIFY syncChanged)
    Q_PROPERTY(bool mailSyncing READ mailSyncing NOTIFY mailSyncChanged)
    Q_PROPERTY(QString mailSyncError READ mailSyncError NOTIFY mailSyncChanged)
    Q_PROPERTY(bool smtpSending READ smtpSending NOTIFY smtpChanged)
    Q_PROPERTY(int failedSends READ failedSends NOTIFY smtpChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY viewStateChanged)
    Q_PROPERTY(bool mailAutoSync READ mailAutoSync NOTIFY mailAutoSyncChanged)
    Q_PROPERTY(bool mailRichText READ mailRichText NOTIFY mailRichTextChanged)
    Q_PROPERTY(bool confirmVisible READ confirmVisible NOTIFY confirmChanged)
    Q_PROPERTY(QString confirmTitle READ confirmTitle NOTIFY confirmChanged)
    Q_PROPERTY(QString confirmMessage READ confirmMessage NOTIFY confirmChanged)
    Q_PROPERTY(QString confirmAction READ confirmAction NOTIFY confirmChanged)
    // AI 助手：外部 pi/hermes/claude 等 Agent 的起草回信/翻译结果。
    Q_PROPERTY(bool aiVisible READ aiVisible NOTIFY aiChanged)
    Q_PROPERTY(bool aiBusy READ aiBusy NOTIFY aiChanged)
    Q_PROPERTY(QString aiTitle READ aiTitle NOTIFY aiChanged)
    Q_PROPERTY(QString aiStatus READ aiStatus NOTIFY aiChanged)
    Q_PROPERTY(QString aiResult READ aiResult NOTIFY aiChanged)
    Q_PROPERTY(QString aiAction READ aiAction NOTIFY aiChanged)
    Q_PROPERTY(QString aiCommand READ aiCommand NOTIFY aiChanged)
    Q_PROPERTY(QString assistantCommand READ assistantCommand NOTIFY aiChanged)
    Q_PROPERTY(QString aiBaseUrl READ aiBaseUrl NOTIFY aiChanged)
    Q_PROPERTY(QString aiModel READ aiModel NOTIFY aiChanged)
    Q_PROPERTY(bool aiApiKeyConfigured READ aiApiKeyConfigured NOTIFY aiChanged)

public:
    explicit AppController(MailStore *store, QObject *parent = nullptr);

    MailStore *store() const { return m_store; }
    QVariantMap selectedMail() const { return m_selected; }
    QString readerHtml() const;
    QString webHtml() const;
    QString webHtmlUrl() const;
    QString webBaseCss() const;
    bool webEngineAvailable() const;
    QString selectedId() const { return m_selectedId; }
    bool hasSelection() const { return !m_selectedId.isEmpty(); }
    QVariantList threadMails() const { return m_threadMails; }
    QString toastText() const { return m_toastText; }
    bool toastVisible() const { return m_toastVisible; }
    bool toastUndoable() const { return m_toastUndoable; }
    QVariantList activities() const { return m_store->activities(); }
    int agentClients() const { return m_agentClients; }
    bool agentPanelVisible() const { return m_agentPanelVisible; }
    bool composeVisible() const { return m_composeVisible; }
    bool settingsVisible() const { return m_settingsVisible; }
    QVariantMap composeData() const { return m_composeData; }
    int composeRevision() const { return m_composeRevision; }
    QString folder() const { return m_store->folder(); }
    bool unreadOnly() const { return m_store->unreadOnly(); }
    QString query() const { return m_store->query(); }
    QString listTitle() const { return m_store->listTitle(); }
    bool threaded() const { return m_store->threaded(); }
    int sortMode() const { return m_store->sortMode(); }
    QString signature() const { return m_store->signature(); }
    bool sourceVisible() const { return m_sourceVisible; }
    bool labelsVisible() const { return m_labelsVisible; }
    QString sourceText() const { return m_sourceText; }
    QVariantList tasks() const { return m_store->taskList(); }
    QVariantList accounts() const { return m_store->accountList(); }
    QString currentAccountId() const { return m_store->currentAccountId(); }
    bool todoVisible() const { return m_todoVisible; }
    int openTaskCount() const { return m_store->openTaskCount(); }
    bool syncing() const;
    bool mailSyncing() const;
    QString mailSyncError() const;
    bool smtpSending() const;
    int failedSends() const;
    Q_INVOKABLE void retryFailedSends();
    Q_INVOKABLE void syncAllMailAccounts(); // 手动把全部启用 IMAP 的账户按顺序收一遍
    Q_INVOKABLE bool retrySend(const QString &id);

    bool canUndo() const { return m_store->canUndo(); }
    bool mailAutoSync() const;
    Q_INVOKABLE void setMailAutoSync(bool enabled);
    bool mailRichText() const;
    Q_INVOKABLE void setMailRichText(bool enabled);
    Q_INVOKABLE void toggleMailRichText();
    Q_INVOKABLE void openLink(const QString &url);
    bool confirmVisible() const { return m_confirm != ConfirmKind::None; }
    QString confirmTitle() const;
    QString confirmMessage() const;
    QString confirmAction() const;
    bool aiVisible() const { return m_aiVisible; }
    bool aiBusy() const { return m_aiBusy; }
    QString aiTitle() const { return m_aiTitle; }
    QString aiStatus() const { return m_aiStatus; }
    QString aiResult() const { return m_aiResult; }
    QString aiAction() const { return m_aiAction; }
    QString aiCommand() const;
    QString assistantCommand() const;
    QString aiBaseUrl() const;
    QString aiModel() const;
    bool aiApiKeyConfigured() const;
    Q_INVOKABLE void setAssistantCommand(const QString &command);
    Q_INVOKABLE void setAiProvider(const QString &apiKey, const QString &baseUrl,
                                   const QString &model);

    void setAgentClients(int count);
    Q_INVOKABLE void setAgentPanelVisible(bool visible);

public slots:
    void selectMail(const QString &id);
    void clearSelection();
    void selectRelative(int delta);
    void setFolder(const QString &folder);
    void setUnreadOnly(bool unreadOnly);
    void setQuery(const QString &query);
    void setThreaded(bool threaded);
    void setSortMode(int mode);
    void archiveSelected();
    void trashSelected();
    void toggleStarSelected();
    void markUnreadSelected();
    void markReadSelected();
    void moveSelected(const QString &folder);
    void replySelected();
    void replyAllSelected();
    void replyListSelected();
    void forwardSelected();
    void openCompose(const QString &mode = QStringLiteral("new"), const QString &id = QString());
    void openComposeWith(const QString &to, const QString &subject, const QString &body);
    void openDraft(const QString &id);
    QString composeFormat() const;
    void setComposeFormat(const QString &format);
    // 编辑器内容实时回写 composeData：Agent 发送/保存草稿、关闭自动存草稿
    // 都必须看到用户此刻输入的内容，而不是打开窗口时的快照。
    void updateComposeField(const QString &field, const QString &value);
    bool mailMonospace() const;
    void setMailMonospace(bool enabled);
    void toggleMailMonospace();
    bool mailNoWrap() const;
    void setMailNoWrap(bool enabled);
    void toggleMailNoWrap();
    int syncLimit() const;
    void setSyncLimit(int limit);
    void loadMoreMails();
    void closeCompose();
    void closeComposeInternal(bool keepDraft);
    bool sendCompose(const QString &to, const QString &cc, const QString &subject, const QString &body);
    bool sendOpenCompose(const QString &actor = QStringLiteral("ui"));
    QString saveDraftCompose(const QString &to, const QString &cc, const QString &subject,
                             const QString &body);
    void addComposeAttachment(const QString &path);
    void removeComposeAttachment(int index);
    void openAttachment(const QString &mailId, int index);
    void undo();
    void showToast(const QString &text, bool undoable = false);
    void hideToast();
    void toggleAgentPanel();
    void openSettings();
    void setSettingsVisible(bool visible);
    void dismissOverlays();
    void copyToClipboard(const QString &text);
    void setSignature(const QString &signature);
    void toggleLabel(const QString &labelId);
    QString createLabel(const QString &name);
    bool deleteLabel(const QString &id);
    void openSource();
    void closeSource();
    void openLabels();
    void closeLabels();
    void exportSource(const QString &path);
    void openTodo();
    void closeTodo();
    QString createTask(const QString &title, const QDateTime &due, const QString &notes = QString(),
                       const QString &mailId = QString(), int priority = 1,
                       const QString &accountId = QString());
    bool updateTask(const QString &id, const QVariantMap &fields);
    bool completeTask(const QString &id, bool completed);
    bool deleteTask(const QString &id);
    QString convertSelectedToTask();
    bool setCurrentAccount(const QString &id);
    QString createAccount(const QString &name, const QString &email, const QString &color);
    bool updateAccount(const QString &id, const QVariantMap &fields);
    bool deleteAccount(const QString &id);
    void syncAccount(const QString &id);
    void syncMailAccount(const QString &id);
    Q_INVOKABLE void testMailSettings(const QVariantMap &fields);
    Q_INVOKABLE void requestAddAccount();
    Q_INVOKABLE void requestMailSettings();
    Q_INVOKABLE void requestEmptyTrash();
    Q_INVOKABLE void restoreSelected();
    Q_INVOKABLE void acceptConfirm();
    Q_INVOKABLE void cancelConfirm();
    Q_INVOKABLE void startAiDraftReply();
    Q_INVOKABLE void startAiTranslation();
    Q_INVOKABLE void applyAiResult();
    Q_INVOKABLE void copyAiResult();
    Q_INVOKABLE void closeAiResult();

    // Helpers used by the agent bridge
    bool selectMailByAgent(const QString &id);
    void dropHiddenSelection();
    bool blockedInTrash();
    void autoSyncAccounts();
    void startNextSyncInQueue();
    void pushReadState(const QString &mailId);
    void pushStarState(const QString &mailId);
    void resyncAfterUidValidity(const QString &accountId, const QString &folder);
    QString composeHtmlBody() const;
    void pushReadStates(const QStringList &mailIds);

signals:
    void selectedChanged();
    void readerHtmlChanged();
    void threadChanged();
    void toastChanged();
    void activitiesChanged();
    void agentClientsChanged();
    void agentPanelVisibleChanged();
    void composeChanged();
    void settingsVisibleChanged();
    void filterStateChanged();
    void viewStateChanged();
    void signatureChanged();
    void sourceChanged();
    void labelsVisibleChanged();
    void tasksChanged();
    void accountsChanged();
    void currentAccountChanged();
    void todoVisibleChanged();
    void syncChanged();
    void mailSyncChanged();
    void mailTestFinished(bool ok, const QString &message);
    void addAccountRequested();
    void mailSettingsRequested(const QVariantMap &account);
    void mailAutoSyncChanged();
    void mailRichTextChanged();
    void mailMonospaceChanged();
    void mailNoWrapChanged();
    void syncLimitChanged();
    void smtpChanged();
    void confirmChanged();
    void aiChanged();

private:
    void setConfirm(ConfirmKind kind, const QString &title, const QString &message,
                    const QString &action);

    void refreshSelected();
    void selectNearest(int row);
    void handleActivity(const QVariantMap &entry);
    QStringList splitRecipients(const QString &text) const;
    QList<Attachment> composeAttachments() const;
    void composeThreadingContext(QString *threadId, QString *inReplyTo,
                                 QStringList *references) const;
    QString composeAccountId() const;
    void applyComposeAccount(QVariantMap *data, const QString &accountId) const;
    void prepareReaderHtml();
    void requestReaderImages(const QString &html);
    void startAiRequest(const QString &action);
    QString buildAiPrompt(const QString &action) const;

    MailStore *m_store = nullptr;
    QVariantMap m_selected;
    QString m_selectedId;
    QVariantList m_threadMails;
    QString m_toastText;
    bool m_toastVisible = false;
    bool m_toastUndoable = false;
    QTimer m_toastTimer;
    QTimer m_autoSyncTimer;
    int m_agentClients = 0;
    bool m_agentPanelVisible = false;
    bool m_composeVisible = false;
    bool m_settingsVisible = false;
    QVariantMap m_composeData;
    int m_composeRevision = 0;
    bool m_sourceVisible = false;
    bool m_labelsVisible = false;
    bool m_todoVisible = false;
    TaskSync *m_sync = nullptr;
    MailSyncService *m_mailSync = nullptr;
    // 收信队列：一次只开一条 IMAP 连接，但一轮里可以把多个账户按顺序收完。
    enum class SyncQueueMode { None, Auto, ManualAll };
    SyncQueueMode m_syncQueueMode = SyncQueueMode::None;
    bool m_syncInQueue = false;       // 当前这次收信是不是队列里的一项
    QStringList m_syncQueue;          // 本轮还没轮到的账户
    int m_manualSyncedAccounts = 0;   // 手动「全部收信」本轮的统计
    int m_manualNewMails = 0;
    QStringList m_manualSyncFailures;
    QString m_lastAutoSyncError;      // 上次自动收信失败的原因，用于去重提示
    OutboxService *m_outbox = nullptr;
    bool m_testingMail = false;
    ConfirmKind m_confirm = ConfirmKind::None;
    QString m_confirmMailId;      // 永久删除确认绑定的邮件（弹窗期间切换选择不影响它）
    QString m_confirmAccountId;   // 清空回收站绑定打开弹窗时的账户
    QString m_confirmTitle;
    QString m_confirmMessage;
    QString m_confirmAction;
    QString m_sourceText;
    QNetworkAccessManager *m_imageNam = nullptr;
    QHash<QString, QByteArray> m_imageData;
    QHash<QString, QString> m_imageMime;
    QSet<QString> m_imagePending;
    QSet<QString> m_imageFailed;
    mutable QHash<QString, QString> m_webHtmlCache;
    mutable QString m_webHtmlFileId;
    mutable QString m_webHtmlFileUrl;
    AssistantService *m_assistant = nullptr;
    bool m_aiVisible = false;
    bool m_aiBusy = false;
    QString m_aiTitle;
    QString m_aiStatus;
    QString m_aiResult;
    QString m_aiAction;
    QString m_aiMailId;
};

} // namespace Dearline
