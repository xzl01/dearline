#include "core/AppController.h"

#include <QClipboard>
#include <QDateTime>
#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMimeDatabase>
#include <QRegularExpression>
#include <QUrl>

namespace Dearline {

AppController::AppController(MailStore *store, QObject *parent)
    : QObject(parent)
    , m_store(store)
{
    m_toastTimer.setSingleShot(true);
    m_toastTimer.setInterval(3600);
    connect(&m_toastTimer, &QTimer::timeout, this, &AppController::hideToast);

    connect(m_store, &MailStore::mailUpdated, this, [this](const QString &id) {
        if (id == m_selectedId)
            refreshSelected();
    });
    connect(m_store, &MailStore::changed, this, [this]() {
        if (!m_selectedId.isEmpty() && !m_store->contains(m_selectedId)) {
            clearSelection();
        } else if (!m_selectedId.isEmpty()) {
            refreshSelected();
        }
        emit filterStateChanged();
        emit viewStateChanged();
    });
    connect(m_store, &MailStore::filterChanged, this, &AppController::filterStateChanged);
    connect(m_store, &MailStore::viewChanged, this, &AppController::viewStateChanged);
    connect(m_store, &MailStore::signatureChanged, this, &AppController::signatureChanged);
    connect(m_store, &MailStore::activity, this, &AppController::handleActivity);
}

void AppController::handleActivity(const QVariantMap &entry)
{
    emit activitiesChanged();
    const QString actor = entry.value(QStringLiteral("actor")).toString();
    const QString action = entry.value(QStringLiteral("action")).toString();
    const bool undoable = entry.value(QStringLiteral("undoable")).toBool();
    if (actor == QStringLiteral("agent")) {
        showToast(entry.value(QStringLiteral("summary")).toString(), undoable);
        return;
    }
    static const QStringList silent = {QStringLiteral("mark_read"), QStringLiteral("draft"),
                                       QStringLiteral("undo")};
    if (!silent.contains(action))
        showToast(entry.value(QStringLiteral("summary")).toString(), undoable);
}

void AppController::selectMail(const QString &id)
{
    if (id.isEmpty() || !m_store->contains(id)) {
        clearSelection();
        return;
    }
    m_selectedId = id;
    m_selected = m_store->mail(id);
    if (m_selected.value(QStringLiteral("unread")).toBool())
        m_store->markRead({id}, true);
    refreshSelected();
    emit selectedChanged();
}

bool AppController::selectMailByAgent(const QString &id)
{
    if (!m_store->contains(id))
        return false;
    m_selectedId = id;
    m_selected = m_store->mail(id);
    m_threadMails = m_store->threadMails(id);
    emit selectedChanged();
    emit threadChanged();
    return true;
}

void AppController::refreshSelected()
{
    if (m_selectedId.isEmpty())
        return;
    m_selected = m_store->mail(m_selectedId);
    m_threadMails = m_store->threadMails(m_selectedId);
    emit threadChanged();
    emit selectedChanged();
}

void AppController::clearSelection()
{
    if (m_selectedId.isEmpty() && m_selected.isEmpty() && m_threadMails.isEmpty())
        return;
    m_selectedId.clear();
    m_selected.clear();
    m_threadMails.clear();
    emit selectedChanged();
    emit threadChanged();
}

void AppController::selectRelative(int delta)
{
    const int row = m_store->model()->indexOf(m_selectedId);
    int next = row < 0 ? 0 : row + delta;
    next = qBound(0, next, m_store->model()->count() - 1);
    if (next >= 0)
        selectMail(m_store->model()->idAt(next));
}

void AppController::selectNearest(int row)
{
    const int count = m_store->model()->count();
    if (count <= 0) {
        clearSelection();
        return;
    }
    selectMail(m_store->model()->idAt(qBound(0, row, count - 1)));
}

void AppController::setFolder(const QString &folder)
{
    m_store->setFilter(folder, m_store->unreadOnly(), QString());
}

void AppController::setUnreadOnly(bool unreadOnly)
{
    m_store->setUnreadOnly(unreadOnly);
}

void AppController::setQuery(const QString &query)
{
    m_store->setQuery(query);
}

void AppController::setThreaded(bool threaded)
{
    m_store->setThreaded(threaded);
}

void AppController::setSortMode(int mode)
{
    m_store->setSortMode(mode);
}

void AppController::archiveSelected()
{
    if (m_selectedId.isEmpty())
        return;
    const int row = m_store->model()->indexOf(m_selectedId);
    if (m_store->archive({m_selectedId}))
        selectNearest(row);
}

void AppController::trashSelected()
{
    if (m_selectedId.isEmpty())
        return;
    const int row = m_store->model()->indexOf(m_selectedId);
    if (m_store->trash({m_selectedId}))
        selectNearest(row);
}

void AppController::toggleStarSelected()
{
    if (m_selectedId.isEmpty())
        return;
    const bool starred = m_selected.value(QStringLiteral("starred")).toBool();
    m_store->star({m_selectedId}, !starred);
    refreshSelected();
}

void AppController::markUnreadSelected()
{
    if (m_selectedId.isEmpty())
        return;
    m_store->markRead({m_selectedId}, false);
    refreshSelected();
}

void AppController::moveSelected(const QString &folder)
{
    if (m_selectedId.isEmpty())
        return;
    const int row = m_store->model()->indexOf(m_selectedId);
    if (m_store->move({m_selectedId}, folder) && folder != QStringLiteral("inbox"))
        selectNearest(row);
}

void AppController::replySelected()
{
    openCompose(QStringLiteral("reply"), m_selectedId);
}

void AppController::replyAllSelected()
{
    openCompose(QStringLiteral("replyAll"), m_selectedId);
}

void AppController::forwardSelected()
{
    openCompose(QStringLiteral("forward"), m_selectedId);
}

QStringList AppController::splitRecipients(const QString &text) const
{
    QString normalized = text;
    normalized.replace(QLatin1Char(';'), QLatin1Char(','));
    normalized.replace(QStringLiteral("，"), QStringLiteral(","));
    QStringList out;
    for (const QString &part : normalized.split(QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString t = part.trimmed();
        if (!t.isEmpty())
            out << t;
    }
    return out;
}

void AppController::openCompose(const QString &mode, const QString &id)
{
    QVariantMap data;
    data.insert(QStringLiteral("mode"), mode);
    data.insert(QStringLiteral("mailId"), id);
    data.insert(QStringLiteral("to"), QString());
    data.insert(QStringLiteral("subject"), QString());
    data.insert(QStringLiteral("body"), QString());
    data.insert(QStringLiteral("attachments"), QVariantList());
    data.insert(QStringLiteral("draftId"), QString());

    const QString signature = m_store->signature();
    if (!signature.trimmed().isEmpty())
        data.insert(QStringLiteral("body"), QStringLiteral("\n\n") + signature);

    if (!id.isEmpty() && m_store->contains(id)) {
        const QVariantMap original = m_store->mail(id);
        if (mode == QStringLiteral("reply") || mode == QStringLiteral("replyAll")) {
            QString to = original.value(QStringLiteral("fromEmail")).toString();
            if (mode == QStringLiteral("replyAll")) {
                const QVariantList list = original.value(QStringLiteral("to")).toList();
                QStringList all{to};
                for (const QVariant &v : list) {
                    const QString r = v.toString();
                    if (!r.contains(QStringLiteral("me@dearline.app")) && !all.contains(r))
                        all << r;
                }
                to = all.join(QStringLiteral(", "));
            }
            data.insert(QStringLiteral("to"), to);
            QString subject = original.value(QStringLiteral("subject")).toString();
            if (!subject.startsWith(QStringLiteral("Re:"), Qt::CaseInsensitive))
                subject = QStringLiteral("Re: ") + subject;
            data.insert(QStringLiteral("subject"), subject);
            QString quoted;
            const QStringList lines = original.value(QStringLiteral("body")).toString().split(QLatin1Char('\n'));
            for (const QString &line : lines)
                quoted += QStringLiteral("> ") + line + QLatin1Char('\n');
            data.insert(QStringLiteral("quote"),
                        QStringLiteral("\n------------------\n在 %1，%2 写道：\n%3")
                            .arg(original.value(QStringLiteral("dateLabel")).toString(),
                                 original.value(QStringLiteral("fromName")).toString(),
                                 quoted.trimmed()));
        } else if (mode == QStringLiteral("forward")) {
            QString subject = original.value(QStringLiteral("subject")).toString();
            if (!subject.startsWith(QStringLiteral("Fwd:"), Qt::CaseInsensitive))
                subject = QStringLiteral("Fwd: ") + subject;
            data.insert(QStringLiteral("subject"), subject);
            data.insert(QStringLiteral("forwarded"), original);
            data.insert(QStringLiteral("attachments"), original.value(QStringLiteral("attachments")).toList());
        }
    }

    m_composeData = data;
    m_composeVisible = true;
    ++m_composeRevision;
    emit composeChanged();
}

void AppController::openDraft(const QString &id)
{
    if (!m_store->contains(id))
        return;
    const QVariantMap draft = m_store->mail(id);
    QVariantMap data;
    data.insert(QStringLiteral("mode"), QStringLiteral("draft"));
    data.insert(QStringLiteral("mailId"), id);
    data.insert(QStringLiteral("draftId"), id);
    data.insert(QStringLiteral("to"), draft.value(QStringLiteral("toText")).toString());
    data.insert(QStringLiteral("subject"), draft.value(QStringLiteral("subject")).toString());
    data.insert(QStringLiteral("body"), draft.value(QStringLiteral("body")).toString());
    data.insert(QStringLiteral("attachments"), draft.value(QStringLiteral("attachments")).toList());
    m_composeData = data;
    m_composeVisible = true;
    ++m_composeRevision;
    emit composeChanged();
}

void AppController::openComposeWith(const QString &to, const QString &subject, const QString &body)
{
    QVariantMap data;
    data.insert(QStringLiteral("mode"), QStringLiteral("new"));
    data.insert(QStringLiteral("mailId"), QString());
    data.insert(QStringLiteral("to"), to);
    data.insert(QStringLiteral("subject"), subject);
    data.insert(QStringLiteral("body"), body);
    data.insert(QStringLiteral("attachments"), QVariantList());
    data.insert(QStringLiteral("draftId"), QString());
    m_composeData = data;
    m_composeVisible = true;
    ++m_composeRevision;
    emit composeChanged();
}

void AppController::closeCompose()
{
    m_composeVisible = false;
    m_composeData.clear();
    emit composeChanged();
}

QList<Attachment> AppController::composeAttachments() const
{
    QList<Attachment> out;
    for (const QVariant &v : m_composeData.value(QStringLiteral("attachments")).toList()) {
        const QVariantMap map = v.toMap();
        Attachment a;
        a.name = map.value(QStringLiteral("name")).toString();
        a.mime = map.value(QStringLiteral("mime")).toString();
        a.size = map.value(QStringLiteral("size")).toLongLong();
        a.localPath = map.value(QStringLiteral("path")).toString();
        if (!a.name.isEmpty())
            out << a;
    }
    return out;
}

bool AppController::sendCompose(const QString &to, const QString &subject, const QString &body)
{
    const QString draftId = m_composeData.value(QStringLiteral("draftId")).toString();
    QString error;
    const QString id = draftId.isEmpty()
        ? m_store->send(splitRecipients(to), subject, body, composeAttachments(),
                        QStringLiteral("ui"), &error)
        : m_store->sendDraft(draftId, splitRecipients(to), subject, body, composeAttachments(),
                             QStringLiteral("ui"), &error);
    if (id.isEmpty()) {
        if (!error.isEmpty())
            showToast(error, false);
        return false;
    }
    closeCompose();
    if (!draftId.isEmpty())
        clearSelection();
    showToast(QStringLiteral("邮件已发送"), true);
    return true;
}

bool AppController::sendOpenCompose(const QString &actor)
{
    if (!m_composeVisible)
        return false;
    const QString draftId = m_composeData.value(QStringLiteral("draftId")).toString();
    QString error;
    const QString id = draftId.isEmpty()
        ? m_store->send(splitRecipients(m_composeData.value(QStringLiteral("to")).toString()),
                        m_composeData.value(QStringLiteral("subject")).toString(),
                        m_composeData.value(QStringLiteral("body")).toString(),
                        composeAttachments(), actor, &error)
        : m_store->sendDraft(draftId,
                             splitRecipients(m_composeData.value(QStringLiteral("to")).toString()),
                             m_composeData.value(QStringLiteral("subject")).toString(),
                             m_composeData.value(QStringLiteral("body")).toString(),
                             composeAttachments(), actor, &error);
    if (id.isEmpty()) {
        if (!error.isEmpty())
            showToast(error, false);
        return false;
    }
    closeCompose();
    if (!draftId.isEmpty())
        clearSelection();
    showToast(QStringLiteral("邮件已发送"), true);
    return true;
}

QString AppController::saveDraftCompose(const QString &to, const QString &subject, const QString &body)
{
    const QString draftId = m_composeData.value(QStringLiteral("draftId")).toString();
    const QString id = m_store->saveDraft(draftId, splitRecipients(to), subject, body,
                                          composeAttachments(), QStringLiteral("ui"));
    closeCompose();
    showToast(QStringLiteral("草稿已保存"), true);
    return id;
}

void AppController::addComposeAttachment(const QString &path)
{
    QString localPath = path;
    const QUrl url(path);
    if (url.isLocalFile())
        localPath = url.toLocalFile();
    const QFileInfo info(localPath);
    if (!info.exists() || !info.isFile()) {
        showToast(QStringLiteral("无法添加附件：文件不存在"), false);
        return;
    }
    const QMimeDatabase mimeDb;
    Attachment a;
    a.name = info.fileName();
    a.mime = mimeDb.mimeTypeForFile(info).name();
    a.size = info.size();
    a.localPath = info.absoluteFilePath();

    QVariantList list = m_composeData.value(QStringLiteral("attachments")).toList();
    list << a.toJson().toVariantMap();
    m_composeData.insert(QStringLiteral("attachments"), list);
    emit composeChanged();
}

void AppController::removeComposeAttachment(int index)
{
    QVariantList list = m_composeData.value(QStringLiteral("attachments")).toList();
    if (index < 0 || index >= list.size())
        return;
    list.removeAt(index);
    m_composeData.insert(QStringLiteral("attachments"), list);
    emit composeChanged();
}

void AppController::openAttachment(const QString &mailId, int index)
{
    const QVariantMap mail = m_store->mail(mailId);
    const QVariantList attachments = mail.value(QStringLiteral("attachments")).toList();
    if (index < 0 || index >= attachments.size())
        return;
    const QString path = attachments.at(index).toMap().value(QStringLiteral("path")).toString();
    if (!path.isEmpty() && QFileInfo::exists(path)) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
        return;
    }
    showToast(QStringLiteral("演示附件不包含文件内容"), false);
}

void AppController::undo()
{
    m_store->undoLast();
    hideToast();
}

void AppController::showToast(const QString &text, bool undoable)
{
    m_toastText = text;
    m_toastUndoable = undoable && m_store->canUndo();
    m_toastVisible = true;
    m_toastTimer.start();
    emit toastChanged();
}

void AppController::hideToast()
{
    if (!m_toastVisible)
        return;
    m_toastVisible = false;
    m_toastTimer.stop();
    emit toastChanged();
}

void AppController::toggleAgentPanel()
{
    setAgentPanelVisible(!m_agentPanelVisible);
}

void AppController::setAgentPanelVisible(bool visible)
{
    if (m_agentPanelVisible == visible)
        return;
    m_agentPanelVisible = visible;
    emit agentPanelVisibleChanged();
}

void AppController::openSettings()
{
    setSettingsVisible(true);
}

void AppController::dismissOverlays()
{
    if (m_composeVisible)
        closeCompose();
    setSettingsVisible(false);
    setAgentPanelVisible(false);
    closeLabels();
    closeSource();
}

void AppController::setSettingsVisible(bool visible)
{
    if (m_settingsVisible == visible)
        return;
    m_settingsVisible = visible;
    emit settingsVisibleChanged();
}

void AppController::setSignature(const QString &signature)
{
    m_store->setSignature(signature);
}

void AppController::toggleLabel(const QString &labelId)
{
    if (m_selectedId.isEmpty())
        return;
    const QVariantList labels = m_store->mail(m_selectedId).value(QStringLiteral("labels")).toList();
    bool has = false;
    for (const QVariant &v : labels) {
        if (v.toString() == labelId) {
            has = true;
            break;
        }
    }
    m_store->setLabel(m_selectedId, labelId, !has);
    refreshSelected();
}

QString AppController::createLabel(const QString &name)
{
    const QString id = m_store->createLabel(name);
    if (id.isEmpty())
        showToast(QStringLiteral("标签名称为空或已存在"), false);
    else
        showToast(QStringLiteral("已新建标签「%1」").arg(name.trimmed()), false);
    return id;
}

bool AppController::deleteLabel(const QString &id)
{
    const bool ok = m_store->deleteLabel(id);
    if (!ok)
        showToast(QStringLiteral("无法删除该标签"), false);
    else
        refreshSelected();
    return ok;
}

void AppController::openSource()
{
    if (m_selectedId.isEmpty())
        return;
    m_sourceText = m_store->source(m_selectedId);
    m_sourceVisible = true;
    emit sourceChanged();
}

void AppController::closeSource()
{
    m_sourceVisible = false;
    emit sourceChanged();
}

void AppController::openLabels()
{
    if (m_selectedId.isEmpty())
        return;
    m_labelsVisible = true;
    emit labelsVisibleChanged();
}

void AppController::closeLabels()
{
    if (!m_labelsVisible)
        return;
    m_labelsVisible = false;
    emit labelsVisibleChanged();
}

void AppController::exportSource(const QString &path)
{
    if (m_selectedId.isEmpty())
        return;
    QString localPath = path;
    const QUrl url(path);
    if (url.isLocalFile())
        localPath = url.toLocalFile();
    QString error;
    if (m_store->exportEml(m_selectedId, localPath, &error))
        showToast(QStringLiteral("已导出到 %1").arg(localPath), false);
    else
        showToast(error, false);
}

void AppController::copyToClipboard(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
}

void AppController::setAgentClients(int count)
{
    if (m_agentClients == count)
        return;
    m_agentClients = count;
    emit agentClientsChanged();
}

void AppController::notifyAgentCall(const QString &method, bool ok)
{
    Q_UNUSED(method)
    Q_UNUSED(ok)
    emit activitiesChanged();
}

} // namespace Dearline
