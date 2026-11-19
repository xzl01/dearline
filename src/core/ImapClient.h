#pragma once

#include "core/Account.h"
#include "core/MailTypes.h"

#include <QByteArray>
#include <QList>
#include <QSslSocket>
#include <QString>

namespace Dearline {

class ImapClient
{
public:
    ImapClient();

    bool fetchInbox(const Account &account, QList<Mail> *mails, QString *error = nullptr,
                    int maxMessages = 30);
    bool testConnection(const Account &account, QString *error = nullptr);

private:
    bool connectToServer(const Account &account, QString *error);
    bool readLine(QByteArray *line, QString *error);
    bool command(const QByteArray &tag, const QByteArray &text, QByteArray *response,
                 QString *error);
    bool login(const Account &account, QString *error);
    bool selectFolder(const QString &folder, QString *error);
    bool searchAll(QList<int> *uids, QString *error);
    bool fetchUid(int uid, const Account &account, Mail *mail, QString *error);
    void logout();

    QSslSocket m_socket;
    int m_tag = 0;
};

} // namespace Dearline
