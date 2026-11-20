#include "core/ImapClient.h"

#include "core/AppLog.h"
#include "core/MimeParser.h"

#include <QLocale>
#include <QNetworkProxy>
#include <QRegularExpression>
#include <QStringList>

namespace Dearline {

namespace {

// IMAP quoted-string：反斜杠与引号要转义，控制字符直接丢弃，
// 否则密码里的换行会把一条命令拆成两条。
QByteArray quote(const QString &value)
{
    QByteArray out = "\"";
    for (const QChar &c : value) {
        if (c == QLatin1Char('\\') || c == QLatin1Char('"'))
            out += '\\';
        if (c.unicode() < 0x20 || c.unicode() == 0x7f)
            continue;
        out += QString(c).toUtf8();
    }
    out += '"';
    return out;
}

// RFC 3501 modified UTF-7：非 ASCII 文件夹名必须先编码才能 SELECT。
QString encodeMailbox(const QString &name)
{
    QString out;
    QString pending;
    auto flush = [&out, &pending]() {
        if (pending.isEmpty())
            return;
        QByteArray utf16;
        for (const QChar &c : pending) {
            const ushort code = c.unicode();
            utf16.append(char((code >> 8) & 0xff));
            utf16.append(char(code & 0xff));
        }
        QString encoded = QString::fromLatin1(utf16.toBase64());
        encoded.replace(QLatin1Char('/'), QLatin1Char(','));
        out += QLatin1Char('&') + encoded + QLatin1Char('-');
        pending.clear();
    };
    for (const QChar &c : name) {
        if (c.unicode() >= 0x20 && c.unicode() < 0x7f) {
            flush();
            if (c == QLatin1Char('&'))
                out += QStringLiteral("&-");
            else
                out += c;
        } else {
            pending += c;
        }
    }
    flush();
    return out;
}

// 解析 tagged response 的状态词：A1 OK / A1 NO / A1 BAD。
QString taggedStatus(const QByteArray &line, const QByteArray &tag)
{
    if (!line.startsWith(tag + ' '))
        return {};
    const QByteArray rest = line.mid(tag.size() + 1).trimmed();
    const int space = rest.indexOf(' ');
    const QByteArray word = (space < 0 ? rest : rest.left(space)).toUpper();
    return QString::fromLatin1(word);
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
    // 服务器如果直接给 * PREAUTH，说明连接已经是认证状态，不能再发 LOGIN。
    m_preauthenticated = greeting.startsWith("* PREAUTH");
    if (!greeting.startsWith("* OK") && !m_preauthenticated) {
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
        if (m_socket.state() != QAbstractSocket::ConnectedState) {
            if (error)
                *error = QStringLiteral("IMAP 连接已断开");
            return false;
        }
        if (!m_socket.waitForReadyRead(15000)) {
            if (error)
                *error = QStringLiteral("IMAP 读取超时：%1").arg(m_socket.errorString());
            return false;
        }
    }
    *line = m_socket.readLine();
    return true;
}

bool ImapClient::readLiteral(int size, QByteArray *data, QString *error)
{
    // 防止异常/恶意服务器用一个超大 literal 把内存吃满（常见邮件远小于 50 MB）。
    constexpr int kMaxLiteralBytes = 50 * 1024 * 1024;
    if (size > kMaxLiteralBytes) {
        if (error)
            *error = QStringLiteral("邮件过大（%1 MB），已跳过").arg(size / 1024 / 1024);
        return false;
    }
    data->clear();
    data->reserve(size);
    while (data->size() < size) {
        const QByteArray chunk = m_socket.read(size - data->size());
        if (!chunk.isEmpty()) {
            *data += chunk;
            continue;
        }
        if (m_socket.state() != QAbstractSocket::ConnectedState) {
            if (error)
                *error = QStringLiteral("IMAP 连接在读取正文时断开");
            return false;
        }
        if (!m_socket.waitForReadyRead(20000)) {
            if (error)
                *error = QStringLiteral("IMAP 邮件正文读取超时");
            return false;
        }
    }
    return true;
}

bool ImapClient::command(const QByteArray &tag, const QByteArray &text, QByteArray *response,
                         QString *error, bool *retryable)
{
    if (response)
        response->clear();
    if (retryable)
        *retryable = false;
    AppLog::line(QStringLiteral("imap"),
                 QStringLiteral("C: %1 %2").arg(QString::fromUtf8(tag), QString::fromUtf8(text)));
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
        if (!line.contains("FETCH"))
            AppLog::line(QStringLiteral("imap"),
                         QStringLiteral("S: %1").arg(QString::fromUtf8(line).trimmed()));
        const QString status = taggedStatus(line, tag);
        if (status.isEmpty())
            continue;
        if (status == QStringLiteral("OK"))
            return true;
        if (error)
            *error = QString::fromUtf8(line).trimmed();
        if (retryable)
            *retryable = status == QStringLiteral("NO");
        return false;
    }
}

bool ImapClient::login(const Account &account, QString *error)
{
    if (m_preauthenticated)
        return true;
    const QByteArray tag = "A" + QByteArray::number(++m_tag);
    QByteArray response;
    bool retryable = false;
    if (command(tag, "LOGIN " + quote(account.username) + ' ' + quote(account.password),
                &response, error, &retryable)) {
        return true;
    }
    if (!retryable)
        return false;
    // 一些服务商（Gmail 等）关闭了 LOGIN，需要走 AUTHENTICATE PLAIN。
    QString authError;
    if (authenticatePlain(account, &authError))
        return true;
    if (error)
        *error = QStringLiteral("认证失败：请检查用户名与密码。Gmail / Outlook / QQ 等"
                                "需要在服务商后台生成「应用专用密码」，不能直接用登录密码（服务器返回：%1）")
                     .arg(*error);
    return false;
}

bool ImapClient::authenticatePlain(const Account &account, QString *error)
{
    const QByteArray payload = '\0' + account.username.toUtf8() + '\0' + account.password.toUtf8();
    const QByteArray tag = "A" + QByteArray::number(++m_tag);
    QByteArray response;
    return command(tag, "AUTHENTICATE PLAIN " + payload.toBase64(), &response, error);
}

bool ImapClient::selectFolder(const QString &folder, QString *error)
{
    const QByteArray tag = "A" + QByteArray::number(++m_tag);
    QByteArray response;
    m_uidValidity = 0;
    if (!command(tag, "SELECT " + quote(encodeMailbox(folder)), &response, error))
        return false;
    // RFC 9051 §2.3.1.1：UID 只在同一 UIDVALIDITY 的邮箱实例内有效。
    const int at = response.indexOf("UIDVALIDITY");
    if (at >= 0) {
        QByteArray tail = response.mid(at + int(qstrlen("UIDVALIDITY")));
        int end = 0;
        while (end < tail.size() && (tail.at(end) == ' '
                                     || (tail.at(end) >= '0' && tail.at(end) <= '9'))) {
            ++end;
        }
        bool ok = false;
        const quint32 value = tail.left(end).trimmed().toUInt(&ok);
        if (ok)
            m_uidValidity = value;
    }
    return true;
}

bool ImapClient::searchAll(QList<quint32> *uids, QString *error)
{
    const QByteArray tag = "A" + QByteArray::number(++m_tag);
    QByteArray response;
    if (!command(tag, "UID SEARCH ALL", &response, error))
        return false;
    for (const QByteArray &line : response.split('\n')) {
        const QByteArray trimmed = line.trimmed();
        if (!trimmed.startsWith("* SEARCH"))
            continue;
        const QList<QByteArray> parts = trimmed.mid(8).trimmed().split(' ');
        for (const QByteArray &part : parts) {
            bool ok = false;
            const quint32 uid = part.toUInt(&ok);
            if (ok)
                uids->append(uid);
        }
    }
    return true;
}

bool ImapClient::fetchRaw(quint32 uid, const Account &account, QByteArray *raw, QByteArray *metadata,
                        QString *error)
{
    Q_UNUSED(account)
    const QByteArray tag = "A" + QByteArray::number(++m_tag);
    const QByteArray commandText = "UID FETCH " + QByteArray::number(qulonglong(uid))
        + " (UID FLAGS INTERNALDATE BODY.PEEK[])";
    if (m_socket.write(tag + ' ' + commandText + "\r\n") < 0
        || !m_socket.waitForBytesWritten(10000)) {
        if (error)
            *error = QStringLiteral("IMAP FETCH 写入失败");
        return false;
    }

    raw->clear();
    if (metadata)
        metadata->clear();
    while (true) {
        QByteArray line;
        if (!readLine(&line, error))
            return false;
        const QString status = taggedStatus(line, tag);
        if (!status.isEmpty()) {
            if (status != QStringLiteral("OK")) {
                if (error)
                    *error = QString::fromUtf8(line).trimmed();
                return false;
            }
            break;
        }
        if (!line.contains("FETCH"))
            continue;
        if (metadata)
            *metadata = line;
        static const QRegularExpression literal(QStringLiteral("\\{(\\d+)\\}[\\r\\n]*$"));
        const auto match = literal.match(QString::fromLatin1(line));
        if (!match.hasMatch())
            continue;
        const int size = match.captured(1).toInt();
        if (size > 0 && !readLiteral(size, raw, error))
            return false;
    }
    if (raw->isEmpty()) {
        if (error)
            *error = QStringLiteral("IMAP FETCH 返回空邮件");
        return false;
    }
    return true;
}

bool ImapClient::fetchUid(quint32 uid, const Account &account, Mail *mail, QString *error)
{
    QByteArray metadata;
    QByteArray raw;
    if (!fetchRaw(uid, account, &raw, &metadata, error))
        return false;

    Mail parsed = MimeParser::parse(raw, account.id, QStringLiteral("inbox"), error);
    parsed.rawMime = raw;
    parsed.remoteUid = QString::number(uid);
    parsed.remoteFolder = account.imapFolder.isEmpty() ? QStringLiteral("INBOX")
                                                       : account.imapFolder;
    static const QRegularExpression flagsRe(QStringLiteral("FLAGS \\(([^)]*)\\)"));
    const auto flagsMatch = flagsRe.match(QString::fromLatin1(metadata));
    if (flagsMatch.hasMatch()) {
        const QString flags = flagsMatch.captured(1).toLower();
        parsed.unread = !flags.contains(QStringLiteral("\\seen"));
        parsed.starred = flags.contains(QStringLiteral("\\flagged"));
    }
    static const QRegularExpression dateRe(QStringLiteral("INTERNALDATE \"([^\"]+)\""));
    const auto dateMatch = dateRe.match(QString::fromLatin1(metadata));
    if (dateMatch.hasMatch()) {
        const QDateTime date = QLocale::c().toDateTime(dateMatch.captured(1),
                                                       QStringLiteral("dd-MMM-yyyy HH:mm:ss Z"));
        if (date.isValid())
            parsed.date = date.toLocalTime();
    }
    *mail = parsed;
    return true;
}

bool ImapClient::fetchAttachment(const Account &account, quint32 uid, const QString &name,
                                 QByteArray *data, QString *error, quint32 expectedUidValidity,
                                 int occurrence, const QString &folder)
{
    if (!data)
        return false;
    if (!connectToServer(account, error))
        return false;
    if (!login(account, error)) {
        m_socket.close();
        return false;
    }
    const QString targetFolder = folder.isEmpty()
        ? (account.imapFolder.isEmpty() ? QStringLiteral("INBOX") : account.imapFolder)
        : folder;
    if (!selectFolder(targetFolder, error)) {
        logout();
        return false;
    }
    if (expectedUidValidity > 0 && m_uidValidity > 0
        && expectedUidValidity != m_uidValidity) {
        if (error)
            *error = QStringLiteral("邮箱 UIDVALIDITY 已变化（%1 → %2），附件读取取消，请重新收信")
                         .arg(expectedUidValidity).arg(m_uidValidity);
        logout();
        return false;
    }
    QByteArray raw;
    const bool fetched = fetchRaw(uid, account, &raw, nullptr, error);
    logout();
    if (!fetched)
        return false;
    if (!MimeParser::extractAttachment(raw, name, data, nullptr, occurrence)) {
        if (error)
            *error = QStringLiteral("邮件里找不到附件：%1").arg(name);
        return false;
    }
    return true;
}

bool ImapClient::fetchMany(const QList<quint32> &uids, const Account &account, QList<Mail> *mails,
                           QString *error)
{
    if (uids.isEmpty())
        return true;
    // 一条命令取多封：整次同步的往返次数从 N 次降到 1 次。
    QStringList tokens;
    tokens.reserve(uids.size());
    for (const quint32 uid : uids)
        tokens << QString::number(uid);
    const QByteArray tag = "A" + QByteArray::number(++m_tag);
    const QByteArray commandText = "UID FETCH " + tokens.join(QLatin1Char(',')).toUtf8()
        + " (UID FLAGS INTERNALDATE BODY.PEEK[])";
    if (m_socket.write(tag + ' ' + commandText + "\r\n") < 0
        || !m_socket.waitForBytesWritten(20000)) {
        if (error)
            *error = QStringLiteral("IMAP FETCH 写入失败");
        return false;
    }

    static const QRegularExpression literalRe(QStringLiteral("\\{(\\d+)\\}[\\r\\n]*$"));
    static const QRegularExpression uidRe(QStringLiteral("UID (\\d+)"));
    QByteArray metadata;
    int fetched = 0;
    while (true) {
        QByteArray line;
        if (!readLine(&line, error))
            return false;
        const QString status = taggedStatus(line, tag);
        if (!status.isEmpty()) {
            if (status != QStringLiteral("OK")) {
                if (error)
                    *error = QString::fromUtf8(line).trimmed();
                return fetched > 0;
            }
            break;
        }
        if (!line.contains("FETCH")) {
            continue;
        }
        metadata = line;
        const auto literal = literalRe.match(QString::fromLatin1(line));
        if (!literal.hasMatch())
            continue;
        QByteArray raw;
        const int size = literal.captured(1).toInt();
        if (size > 0 && !readLiteral(size, &raw, error))
            return false;
        if (raw.isEmpty())
            continue;
        const auto uidMatch = uidRe.match(QString::fromLatin1(metadata));
        if (!uidMatch.hasMatch())
            continue;
        const QString remoteUid = uidMatch.captured(1);
        Mail parsed = MimeParser::parse(raw, account.id, QStringLiteral("inbox"), nullptr);
        parsed.rawMime = raw;
        parsed.remoteUid = remoteUid;
        parsed.remoteFolder = account.imapFolder.isEmpty() ? QStringLiteral("INBOX")
                                                           : account.imapFolder;
        static const QRegularExpression flagsRe(QStringLiteral("FLAGS \\(([^)]*)\\)"));
        const auto flagsMatch = flagsRe.match(QString::fromLatin1(metadata));
        if (flagsMatch.hasMatch()) {
            const QString flags = flagsMatch.captured(1).toLower();
            parsed.unread = !flags.contains(QStringLiteral("\\seen"));
            parsed.starred = flags.contains(QStringLiteral("\\flagged"));
        }
        static const QRegularExpression dateRe(QStringLiteral("INTERNALDATE \"([^\"]+)\""));
        const auto dateMatch = dateRe.match(QString::fromLatin1(metadata));
        if (dateMatch.hasMatch()) {
            const QDateTime date = QLocale::c().toDateTime(dateMatch.captured(1),
                                                           QStringLiteral("dd-MMM-yyyy HH:mm:ss Z"));
            if (date.isValid())
                parsed.date = date.toLocalTime();
        }
        mails->append(parsed);
        ++fetched;
    }
    return true;
}

bool ImapClient::markSeen(const Account &account, quint32 uid, bool seen, QString *error,
                           quint32 expectedUidValidity, const QString &folder)
{
    return setFlag(account, uid, QStringLiteral("\\Seen"), seen, error, expectedUidValidity,
                   folder);
}

bool ImapClient::appendToSent(const Account &account, const QByteArray &raw, QString *error)
{
    if (raw.isEmpty())
        return true;
    if (raw.size() > 25 * 1024 * 1024) {
        if (error)
            *error = QStringLiteral("邮件过大，跳过 Sent 目录追加");
        return false;
    }
    if (!connectToServer(account, error))
        return false;
    if (!login(account, error)) {
        m_socket.close();
        return false;
    }

    // 优先找特殊用途 \Sent 目录（flags 里含 "Sent"），其次常见名字；都找不到就试 "Sent"。
    QString folder;
    const QByteArray listTag = "A" + QByteArray::number(++m_tag);
    QByteArray listResponse;
    if (command(listTag, "LIST \"\" \"*\"", &listResponse, nullptr)) {
        for (const QByteArray &line : listResponse.split('\n')) {
            const QString text = QString::fromUtf8(line).trimmed();
            if (!text.startsWith(QStringLiteral("* LIST")))
                continue;
            const int open = text.indexOf(QLatin1Char('('));
            const int close = text.indexOf(QLatin1Char(')'), open);
            if (open < 0 || close < 0)
                continue;
            const QString flags = text.mid(open + 1, close - open - 1);
            const int firstQuote = text.indexOf(QLatin1Char('"'), close);
            const int secondQuote = firstQuote >= 0
                ? text.indexOf(QLatin1Char('"'), firstQuote + 1) : -1;
            QString name = secondQuote >= 0 ? text.mid(secondQuote + 1).trimmed()
                                            : text.mid(close + 1).trimmed();
            if (name.startsWith(QLatin1Char('"')) && name.endsWith(QLatin1Char('"')))
                name = name.mid(1, name.size() - 2);
            if (name.isEmpty())
                continue;
            if (flags.contains(QStringLiteral("Sent"), Qt::CaseInsensitive)) {
                folder = name;
                break;
            }
            if (folder.isEmpty()
                && (name.compare(QStringLiteral("Sent"), Qt::CaseInsensitive) == 0
                    || name.compare(QStringLiteral("Sent Items"), Qt::CaseInsensitive) == 0
                    || name.compare(QStringLiteral("Sent Messages"), Qt::CaseInsensitive) == 0
                    || name == QStringLiteral("已发送"))) {
                folder = name;
            }
        }
    }
    if (folder.isEmpty())
        folder = QStringLiteral("Sent");

    const QByteArray tag = "A" + QByteArray::number(++m_tag);
    // RFC 9051 §4.3：花括号里的大数字是同步 literal，必须等服务器回 "+" 后再发正文；
    // 一次写出完整命令会让服务器把正文当成新命令解析。
    const QByteArray header = tag + " APPEND " + quote(encodeMailbox(folder)) + " {"
        + QByteArray::number(raw.size()) + "}\r\n";
    if (m_socket.write(header) != header.size() || !m_socket.waitForBytesWritten(20000)) {
        if (error)
            *error = QStringLiteral("IMAP APPEND 写入失败");
        m_socket.close();
        return false;
    }
    bool continuation = false;
    while (!continuation) {
        QByteArray line;
        if (!readLine(&line, error)) {
            m_socket.close();
            return false;
        }
        const QString status = taggedStatus(line, tag);
        if (!status.isEmpty()) {
            // 服务器在 continuation 之前就拒绝了 APPEND。
            if (error)
                *error = QString::fromUtf8(line).trimmed();
            logout();
            return false;
        }
        if (line.startsWith('+'))
            continuation = true;
    }
    const QByteArray body = raw + "\r\n";
    if (m_socket.write(body) != body.size() || !m_socket.waitForBytesWritten(20000)) {
        if (error)
            *error = QStringLiteral("IMAP APPEND 正文写入失败");
        m_socket.close();
        return false;
    }
    while (true) {
        QByteArray line;
        if (!readLine(&line, error)) {
            m_socket.close();
            return false;
        }
        const QString status = taggedStatus(line, tag);
        if (status.isEmpty())
            continue;
        if (status == QStringLiteral("OK")) {
            logout();
            return true;
        }
        if (error)
            *error = QString::fromUtf8(line).trimmed();
        logout();
        return false;
    }
}

bool ImapClient::setFlag(const Account &account, quint32 uid, const QString &flag, bool on,
                         QString *error, quint32 expectedUidValidity, const QString &folder)
{
    if (!connectToServer(account, error))
        return false;
    if (!login(account, error)) {
        m_socket.close();
        return false;
    }
    const QString targetFolder = folder.isEmpty()
        ? (account.imapFolder.isEmpty() ? QStringLiteral("INBOX") : account.imapFolder)
        : folder;
    if (!selectFolder(targetFolder, error)) {
        logout();
        return false;
    }
    // UID 只在同一 UIDVALIDITY 下有效；邮箱重建后按旧 UID 写标志会作用到
    // 服务器上另一封信。变化时拒绝回写，由界面触发重新同步。
    if (expectedUidValidity > 0 && m_uidValidity > 0
        && expectedUidValidity != m_uidValidity) {
        if (error)
            *error = QStringLiteral("邮箱 UIDVALIDITY 已变化（%1 → %2），状态回写取消，请重新收信")
                         .arg(expectedUidValidity).arg(m_uidValidity);
        logout();
        return false;
    }
    const QByteArray tag = "A" + QByteArray::number(++m_tag);
    QByteArray response;
    const QByteArray store = "UID STORE " + QByteArray::number(qulonglong(uid))
        + (on ? " +FLAGS (" : " -FLAGS (")
        + flag.toUtf8() + ')';
    const bool ok = command(tag, store, &response, error);
    logout();
    return ok;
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
                            int maxMessages, const QSet<QString> &skipUids,
                            quint32 expectedUidValidity, quint32 *serverUidValidity,
                            bool *uidValidityChanged)
{
    if (!connectToServer(account, error))
        return false;
    if (!login(account, error)) {
        m_socket.close();
        return false;
    }
    const QString folder = account.imapFolder.isEmpty() ? QStringLiteral("INBOX") : account.imapFolder;
    if (!selectFolder(folder, error)) {
        logout();
        return false;
    }
    const quint32 validity = m_uidValidity;
    if (serverUidValidity)
        *serverUidValidity = validity;
    // UIDVALIDITY 变化后旧 UID 全部作废：必须忽略 skipUids 重新下载整批，
    // 否则新邮件会被当成“已下载”而漏收。
    const bool validityChanged =
        expectedUidValidity > 0 && validity > 0 && expectedUidValidity != validity;
    if (uidValidityChanged)
        *uidValidityChanged = validityChanged;
    const QSet<QString> effectiveSkip = validityChanged ? QSet<QString>() : skipUids;
    QList<quint32> uids;
    if (!searchAll(&uids, error)) {
        logout();
        return false;
    }
    if (maxMessages > 0 && uids.size() > maxMessages)
        uids = uids.mid(uids.size() - maxMessages);

    QList<quint32> pending;
    for (const quint32 uid : uids) {
        if (!effectiveSkip.contains(QString::number(uid)))
            pending << uid;
    }
    if (pending.isEmpty()) {
        logout();
        return true;
    }

    QStringList errors;
    // 先批量取：正常情况下一次往返就能拿完新邮件。
    const int batchSize = 50;
    QList<quint32> remaining;
    for (int i = 0; i < pending.size(); i += batchSize) {
        const QList<quint32> chunk = pending.mid(i, batchSize);
        const int before = int(mails->size());
        QString batchError;
        if (!fetchMany(chunk, account, mails, &batchError) && !batchError.isEmpty())
            errors << batchError;
        // 不论批量是否完整，都把这一批里没拿到的 UID 逐封补一遍：
        // 单封损坏或服务器少给内容都不会拖垮整次同步，也不会重复入库。
        if (mails->size() - before < chunk.size()) {
            QSet<QString> got;
            got.reserve(mails->size());
            for (const Mail &m : *mails)
                got.insert(m.remoteUid);
            for (const quint32 uid : chunk) {
                if (!got.contains(QString::number(uid)))
                    remaining << uid;
            }
        }
    }

    int failures = 0;
    for (const quint32 uid : remaining) {
        Mail mail;
        QString fetchError;
        if (fetchUid(uid, account, &mail, &fetchError)) {
            mails->append(mail);
        } else {
            ++failures;
            if (!fetchError.isEmpty())
                errors << fetchError;
        }
    }
    logout();

    if (failures > 0 && mails->isEmpty()) {
        if (error)
            *error = errors.isEmpty() ? QStringLiteral("IMAP 收信失败") : errors.first();
        return false;
    }
    if (!errors.isEmpty() && error)
        *error = QStringLiteral("%1 封邮件读取失败：%2").arg(failures).arg(errors.first());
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
