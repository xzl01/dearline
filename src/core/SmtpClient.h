#pragma once

#include "core/Account.h"
#include "core/MailTypes.h"

#include <QByteArray>
#include <QList>
#include <QSslSocket>
#include <QString>

namespace Dearline {

class SmtpClient
{
public:
    SmtpClient();

    bool send(const Account &account, const Mail &mail, const QByteArray &mime,
              QString *error = nullptr);
    bool testConnection(const Account &account, QString *error = nullptr);

private:
    bool connectToServer(const Account &account, QString *error);
    bool command(const QByteArray &line, int expected, QString *error);
    bool commandAny(const QByteArray &line, const QList<int> &expected, QString *error);
    bool readResponse(int *code, QString *text, QString *error);
    bool greet(QString *error);
    bool login(const Account &account, QString *error);
    bool waitFor(int timeout, QString *error);

    QSslSocket m_socket;
};

} // namespace Dearline
