#pragma once

#include "core/MailTypes.h"

#include <QAbstractListModel>
#include <QHash>
#include <QVector>

namespace Dearline {

class MailListModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)
public:
    enum Role {
        IdRole = Qt::UserRole + 1,
        AvatarRole,
        SenderRole,
        EmailRole,
        SubjectRole,
        PreviewRole,
        TimeRole,
        DateRole,
        UnreadRole,
        StarredRole,
        AttachmentRole,
        FolderRole,
        LabelsRole,
        ThreadCountRole,
        ThreadUnreadRole,
        SmtpStatusRole
    };
    Q_ENUM(Role)

    struct Row {
        Mail mail;
        int threadCount = 1;
        int threadUnread = 0;
        QStringList threadIds;
    };

    explicit MailListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    int count() const { return int(m_rows.size()); }
    void setRows(const QVector<Row> &rows, const QHash<QString, QString> &labelNames);
    Q_INVOKABLE QVariantMap at(int row) const;
    Q_INVOKABLE QString idAt(int row) const;
    Q_INVOKABLE int indexOf(const QString &id) const;

signals:
    void countChanged();

private:
    QVector<Row> m_rows;
    QHash<QString, QString> m_labelNames;
};

} // namespace Dearline
