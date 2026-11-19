#include "core/AppController.h"

#include <QDateTime>
#include <QGuiApplication>
#include <QClipboard>
#include <QRegularExpression>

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
        if (!m_selectedId.isEmpty() && !m_store->contains(m_selectedId))
            clearSelection();
        emit filterStateChanged();
    });
    connect(m_store, &MailStore::filterChanged, this, &AppController::filterStateChanged);
    connect(m_store, &MailStore::activity, this, &AppController::handleActivity);
}

void AppController::handleActivity(const QVariantMap &entry)
{
    emit activitiesChanged();
    const QString actor = entry.value(QStringLiteral("actor")).toString();
    const QString action = entry.value(QStringLiteral("action")).toString();
    if (actor == QStringLiteral("agent")) {
        showToast(entry.value(QStringLiteral("summary")).toString(), true);
    } else if (action != QStringLiteral("mark_read") && action != QStringLiteral("label")
               && action != QStringLiteral("draft")) {
        showToast(entry.value(QStringLiteral("summary")).toString(), true);
    }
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
    emit selectedChanged();
    return true;
}

void AppController::refreshSelected()
{
    if (m_selectedId.isEmpty())
        return;
    m_selected = m_store->mail(m_selectedId);
    emit selectedChanged();
}

void AppController::clearSelection()
{
    if (m_selectedId.isEmpty() && m_selected.isEmpty())
        return;
    m_selectedId.clear();
    m_selected.clear();
    emit selectedChanged();
}

void AppController::selectRelative(int delta)
{
    const int row = m_store->model()->indexOf(m_selectedId);
    int next = row < 0 ? 0 : row + delta;
    next = qBound(0, next, m_store->model()->count() - 1);
    if (next >= 0)
        selectMail(m_store->model()->idAt(next));
}

void AppController::setFolder(const QString &folder)
{
    m_store->setFolder(folder);
    if (m_store->folder() != QStringLiteral("search"))
        m_store->setQuery(QString());
}

void AppController::setUnreadOnly(bool unreadOnly)
{
    m_store->setUnreadOnly(unreadOnly);
}

void AppController::setQuery(const QString &query)
{
    m_store->setQuery(query);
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

void AppController::copyToClipboard(const QString &text)
{
    QGuiApplication::clipboard()->setText(text);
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
        }
    }

    m_composeData = data;
    m_composeVisible = true;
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
    m_composeData = data;
    m_composeVisible = true;
    emit composeChanged();
}

void AppController::closeCompose()
{
    m_composeVisible = false;
    m_composeData.clear();
    emit composeChanged();
}

bool AppController::sendCompose(const QString &to, const QString &subject, const QString &body)
{
    QString error;
    const QString id = m_store->send(splitRecipients(to), subject, body, QStringLiteral("ui"), &error);
    if (id.isEmpty()) {
        if (!error.isEmpty())
            showToast(error, false);
        return false;
    }
    closeCompose();
    showToast(QStringLiteral("邮件已发送"), true);
    return true;
}

bool AppController::sendOpenCompose(const QString &actor)
{
    if (!m_composeVisible)
        return false;
    QString error;
    const QString id = m_store->send(splitRecipients(m_composeData.value(QStringLiteral("to")).toString()),
                                     m_composeData.value(QStringLiteral("subject")).toString(),
                                     m_composeData.value(QStringLiteral("body")).toString(),
                                     actor, &error);
    if (id.isEmpty()) {
        if (!error.isEmpty())
            showToast(error, false);
        return false;
    }
    closeCompose();
    showToast(QStringLiteral("邮件已发送"), true);
    return true;
}

QString AppController::saveDraftCompose(const QString &to, const QString &subject, const QString &body)
{
    const QString draftId = m_composeData.value(QStringLiteral("draftId")).toString();
    const QString id = m_store->saveDraft(draftId, splitRecipients(to), subject, body);
    m_composeData.insert(QStringLiteral("draftId"), id);
    closeCompose();
    showToast(QStringLiteral("草稿已保存"), true);
    return id;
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

void AppController::dismissOverlays()
{
    if (m_composeVisible)
        closeCompose();
    setSettingsVisible(false);
    setAgentPanelVisible(false);
}

void AppController::openSettings()
{
    setSettingsVisible(true);
}

void AppController::setSettingsVisible(bool visible)
{
    if (m_settingsVisible == visible)
        return;
    m_settingsVisible = visible;
    emit settingsVisibleChanged();
}

void AppController::setAgentPanelVisible(bool visible)
{
    if (m_agentPanelVisible == visible)
        return;
    m_agentPanelVisible = visible;
    emit agentPanelVisibleChanged();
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
