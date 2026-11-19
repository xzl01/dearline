#include "core/ImapClient.h"

#include "core/MimeParser.h"

#include <QLocale>
#include <QNetworkProxy>
#include <QRegularExpression>
#include <QStringList>

namespace Dearline {

namespace {

QByteArray quote(const QString &value)
{
    QByteArray out = "\"";
    for (const QChar &c : value) {
        if (c == QLatin1Char('\\') || c == QLatin1Char('"'))
            out += '\\';
        out += QString(c).toUtf8();
    }
    out += '"';
    return out;
}

} // namespace

ImapClient::ImapClient()
{
    m_socket.setProxy(QNetworkProxy::NoProxy);
}

bool ImapClient::connectToServer(const Account &account, QString *error)
{
    if (account.imapHost.trimmed().isEmpty()) {
        if (error)
            *error = QStringLiteral("IMAP 服务器为空");
        return false;
    }
    const QString security = account.imapSecurity.toLower();
    const bool implicitTls = security == QStringLiteral("ssl") || security == QStringLiteral("tls");
    if (implicitTls) {
        m_socket.connectToHostEncrypted(account.imapHost, quint16(account.imapPort));
        if (!m_socket.waitForEncrypted(20000)) {
            if (error)
                *error = QStringLiteral("IMAP TLS 连接失败：%1").arg(m_socket.errorString());
            return false;
        }
    } else {
        m_socket.connectToHost(account.imapHost, quint16(account.imapPort));
        if (!m_socket.waitForConnected(15000)) {
            if (error)
                *error = QStringLiteral("IMAP 连接失败：%1").arg(m_socket.errorString());
            return false;
        }
    }

    QByteArray greeting;
    if (!readLine(&greeting, error))
        return false;
    if (!greeting.startsWith("* OK") && !greeting.startsWith("* PREAUTH")) {
        if (error)
            *error = QStringLiteral("IMAP 服务器未就绪：%1").arg(QString::fromUtf8(greeting).trimmed());
        return false;
    }

    if (security == QStringLiteral("starttls")) {
        const QByteArray tag = "A" + QByteArray::number(++m_tag);
        QByteArray response;
        if (!command(tag, "STARTTLS", &response, error))
            return false;
        m_socket.startClientEncryption();
        if (!m_socket.waitForEncrypted(20000)) {
            if (error)
                *error = QStringLiteral("IMAP STARTTLS 失败：%1").arg(m_socket.errorString());
            return false;
        }
    }
    return true;
}

bool ImapClient::readLine(QByteArray *line, QString *error)
{
    while (!m_socket.canReadLine()) {
        if (!m_socket.waitForReadyRead(15000)) {
            if (error)
                *error = QStringLiteral("IMAP 读取超时：%1").arg(m_socket.errorString());
            return false;
        }
    }
    *line = m_socket.readLine();
    return true;
}

bool ImapClient::command(const QByteArray &tag, const QByteArray &text, QByteArray *response,
                         QString *error)
{
    if (response)
        response->clear();
    const QByteArray payload = tag + ' ' + text + "\r\n";
    if (m_socket.write(payload) != payload.size() || !m_socket.waitForBytesWritten(10000)) {
        if (error)
            *error = QStringLiteral("IMAP 写入失败");
        return false;
    }
    while (true) {
        QByteArray line;
        if (!readLine(&line, error))
            return false;
        if (response)
            *response += line;
        if (line.startsWith(tag + ' ')) {
            if (line.contains(" OK") || line.contains(" OK\r"))
                return true;
            if (error)
                *error = QString::fromUtf8(line).trimmed();
            return false;
        }
    }
}

bool ImapClient::login(const Account &account, QString *error)
{
    const QByteArray tag = "A" + QByteArray::number(++m_tag);
    QByteArray response;
    return command(tag, "LOGIN " + quote(account.username) + ' ' + quote(account.password),
                   &response, error);
}

bool ImapClient::selectFolder(const QString &folder, QString *error)
{
    const QByteArray tag = "A" + QByteArray::number(++m_tag);
    QByteArray response;
    return command(tag, "SELECT " + quote(folder), &response, error);
}

bool ImapClient::searchAll(QList<int> *uids, QString *error)
{
    const QByteArray tag = "A" + QByteArray::number(++m_tag);
    QByteArray response;
    if (!command(tag, "UID SEARCH ALL", &response, error))
        return false;
    for (const QByteArray &line : response.split('\n')) {
        if (!line.trimmed().startsWith("* SEARCH"))
            continue;
        const QList<QByteArray> parts = line.trimmed().split(' ');
        for (int i = 2; i < parts.size(); ++i) {
            bool ok = false;
            const int uid = parts.at(i).toInt(&ok);
            if (ok)
                uids->append(uid);
        }
    }
    return true;
}

bool ImapClient::fetchUid(int uid, const Account &account, Mail *mail, QString *error)
{
    const QByteArray tag = "A" + QByteArray::number(++m_tag);
    const QByteArray commandText = "UID FETCH " + QByteArray::number(uid)
        + " (UID FLAGS INTERNALDATE BODY.PEEK[])";
    if (m_socket.write(tag + ' ' + commandText + "\r\n") < 0
        || !m_socket.waitForBytesWritten(10000)) {
        if (error)
            *error = QStringLiteral("IMAP FETCH 写入失败");
        return false;
    }

    QByteArray metadata;
    QByteArray raw;
    while (true) {
        QByteArray line;
        if (!readLine(&line, error))
            return false;
        if (line.startsWith(tag + ' ')) {
            if (!line.contains(" OK")) {
                if (error)
                    *error = QString::fromUtf8(line).trimmed();
                return false;
            }
            break;
        }
        if (!line.contains("FETCH"))
            continue;
        metadata = line;
        static const QRegularExpression literal(QStringLiteral("\\{(\\d+)\\}[\\r\\n]*$"));
        const auto match = literal.match(QString::fromLatin1(line));
        if (!match.hasMatch())
            continue;
        const int size = match.captured(1).toInt();
        raw.reserve(size);
        while (raw.size() < size) {
            const QByteArray chunk = m_socket.read(size - raw.size());
            if (!chunk.isEmpty()) {
                raw += chunk;
                continue;
            }
            if (!m_socket.waitForReadyRead(15000)) {
                if (error)
                    *error = QStringLiteral("IMAP 邮件正文读取超时");
                return false;
            }
        }
    }
    if (raw.isEmpty()) {
        if (error)
            *error = QStringLiteral("IMAP FETCH 返回空邮件");
        return false;
    }

    Mail parsed = MimeParser::parse(raw, account.id, QStringLiteral("inbox"), error);
    parsed.remoteUid = QString::number(uid);
    parsed.remoteFolder = account.imapFolder;
    static const QRegularExpression flagsRe(QStringLiteral("FLAGS \\(([^)]*)\\)"));
    const auto flagsMatch = flagsRe.match(QString::fromLatin1(metadata));
    if (flagsMatch.hasMatch()) {
        const QString flags = flagsMatch.captured(1).toLower();
        parsed.unread = !flags.contains(QStringLiteral("\\seen"));
        parsed.starred = flags.contains(QStringLiteral("\\flagged"));
    }
    static const QRegularExpression dateRe(
        QStringLiteral("INTERNALDATE \"([^\"]+)\""));
    const auto dateMatch = dateRe.match(QString::fromLatin1(metadata));
    if (dateMatch.hasMatch()) {
        QDateTime date = QLocale::c().toDateTime(dateMatch.captured(1),
                                                 QStringLiteral("dd-MMM-yyyy HH:mm:ss Z"));
        if (date.isValid())
            parsed.date = date.toLocalTime();
    }
    *mail = parsed;
    return true;
}

void ImapClient::logout()
{
    if (m_socket.state() != QAbstractSocket::ConnectedState)
        return;
    const QByteArray tag = "A" + QByteArray::number(++m_tag);
    m_socket.write(tag + " LOGOUT\r\n");
    m_socket.flush();
    m_socket.waitForDisconnected(3000);
    m_socket.close();
}

bool ImapClient::fetchInbox(const Account &account, QList<Mail> *mails, QString *error,
                            int maxMessages)
{
    if (!connectToServer(account, error))
        return false;
    if (!login(account, error)) {
        m_socket.close();
        return false;
    }
    if (!selectFolder(account.imapFolder.isEmpty() ? QStringLiteral("INBOX") : account.imapFolder,
                      error)) {
        logout();
        return false;
    }
    QList<int> uids;
    if (!searchAll(&uids, error)) {
        logout();
        return false;
    }
    const int start = qMax(0, uids.size() - maxMessages);
    for (int i = start; i < uids.size(); ++i) {
        Mail mail;
        if (fetchUid(uids.at(i), account, &mail, error)) {
            mails->append(mail);
        } else {
            logout();
            return false;
        }
    }
    logout();
    return true;
}

bool ImapClient::testConnection(const Account &account, QString *error)
{
    if (!connectToServer(account, error))
        return false;
    if (!login(account, error)) {
        m_socket.close();
        return false;
    }
    logout();
    return true;
}

} // namespace Dearline
