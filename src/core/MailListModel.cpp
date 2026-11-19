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
    return int(m_mails.size());
}

QVariant MailListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_mails.size())
        return {};
    const Mail &m = m_mails.at(index.row());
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
            names << labelDisplayName(l);
        return names;
    }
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
    };
}

void MailListModel::setMails(const QVector<Mail> &mails)
{
    beginResetModel();
    m_mails = mails;
    endResetModel();
    emit countChanged();
}

QVariantMap MailListModel::at(int row) const
{
    if (row < 0 || row >= m_mails.size())
        return {};
    return m_mails.at(row).toJson().toVariantMap();
}

QString MailListModel::idAt(int row) const
{
    if (row < 0 || row >= m_mails.size())
        return {};
    return m_mails.at(row).id;
}

int MailListModel::indexOf(const QString &id) const
{
    for (int i = 0; i < m_mails.size(); ++i) {
        if (m_mails.at(i).id == id)
            return i;
    }
    return -1;
}

} // namespace Dearline
