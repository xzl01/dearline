#include "core/MailListModel.h"

namespace Dearline {

MailListModel::MailListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int MailListModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())
        return 0;
    return int(m_rows.size());
}

QVariant MailListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_rows.size())
        return {};
    const Row &row = m_rows.at(index.row());
    const Mail &m = row.mail;
    switch (role) {
    case IdRole: return m.id;
    case AvatarRole: return m.avatarText();
    case SenderRole: return m.fromName;
    case EmailRole: return m.fromEmail;
    case SubjectRole: return m.subject;
    case PreviewRole: return m.preview();
    case TimeRole: return m.timeLabel();
    case DateRole: return m.dateLabel();
    case UnreadRole: return m.unread;
    case StarredRole: return m.starred;
    case AttachmentRole: return !m.attachments.isEmpty();
    case FolderRole: return m.folder;
    case LabelsRole: {
        QStringList names;
        for (const QString &l : m.labels)
            names << m_labelNames.value(l, l);
        return names;
    }
    case ThreadCountRole: return row.threadCount;
    case ThreadUnreadRole: return row.threadUnread;
    case SmtpStatusRole: return m.smtpStatus;
    default:
        return {};
    }
}

QHash<int, QByteArray> MailListModel::roleNames() const
{
    return {
        {IdRole, "mailId"},
        {AvatarRole, "avatar"},
        {SenderRole, "sender"},
        {EmailRole, "email"},
        {SubjectRole, "subject"},
        {PreviewRole, "preview"},
        {TimeRole, "time"},
        {DateRole, "dateLabel"},
        {UnreadRole, "unread"},
        {StarredRole, "starred"},
        {AttachmentRole, "hasAttachment"},
        {FolderRole, "folder"},
        {LabelsRole, "labels"},
        {ThreadCountRole, "threadCount"},
        {ThreadUnreadRole, "threadUnread"},
        {SmtpStatusRole, "smtpStatus"},
    };
}

void MailListModel::setRows(const QVector<Row> &rows, const QHash<QString, QString> &labelNames)
{
    beginResetModel();
    m_rows = rows;
    m_labelNames = labelNames;
    endResetModel();
    emit countChanged();
}

QVariantMap MailListModel::at(int row) const
{
    if (row < 0 || row >= m_rows.size())
        return {};
    const Row &rowData = m_rows.at(row);
    QVariantMap map = rowData.mail.toJson().toVariantMap();
    QVariantList labelNames;
    for (const QString &l : rowData.mail.labels)
        labelNames << m_labelNames.value(l, l);
    map.insert(QStringLiteral("labelNames"), labelNames);
    map.insert(QStringLiteral("threadCount"), rowData.threadCount);
    map.insert(QStringLiteral("threadUnread"), rowData.threadUnread);
    return map;
}

QString MailListModel::idAt(int row) const
{
    if (row < 0 || row >= m_rows.size())
        return {};
    return m_rows.at(row).mail.id;
}

int MailListModel::indexOf(const QString &id) const
{
    for (int i = 0; i < m_rows.size(); ++i) {
        if (m_rows.at(i).mail.id == id || m_rows.at(i).threadIds.contains(id))
            return i;
    }
    return -1;
}

} // namespace Dearline
