#include "core/SmtpClient.h"

#include "core/AppLog.h"

#include <QNetworkProxy>

namespace Dearline {

namespace {

QByteArray base64Line(const QString &value)
{
    return value.toUtf8().toBase64() + "\r\n";
}

} // namespace

SmtpClient::SmtpClient()
{
    m_socket.setProxy(QNetworkProxy::NoProxy);
}

bool SmtpClient::waitFor(int timeout, QString *error)
{
    if (m_socket.state() != QAbstractSocket::ConnectedState) {
        if (error)
            *error = QStringLiteral("SMTP 连接已断开");
        return false;
    }
    if (m_socket.waitForReadyRead(timeout))
        return true;
    if (error)
        *error = QStringLiteral("SMTP 读取超时：%1").arg(m_socket.errorString());
    return false;
}

bool SmtpClient::readResponse(int *code, QString *text, QString *error)
{
    *code = 0;
    text->clear();
    while (true) {
        if (!m_socket.canReadLine() && !waitFor(15000, error))
            return false;
        const QByteArray line = m_socket.readLine();
        if (line.size() < 3) {
            if (error)
                *error = QStringLiteral("SMTP 响应格式错误");
            return false;
        }
        bool ok = false;
        const int value = line.left(3).toInt(&ok);
        if (!ok) {
            if (error)
                *error = QStringLiteral("SMTP 响应格式错误：%1").arg(QString::fromUtf8(line).trimmed());
            return false;
        }
        *code = value;
        *text += QString::fromUtf8(line.mid(4)).trimmed();
        if (line.size() > 3 && line.at(3) == '-')
            continue;
        break;
    }
    return true;
}

bool SmtpClient::command(const QByteArray &line, int expected, QString *error)
{
    return commandAny(line, {expected}, error);
}

bool SmtpClient::commandAny(const QByteArray &line, const QList<int> &expected, QString *error,
                            QString *responseText, bool sensitive)
{
    // AUTH LOGIN 的用户名/密码是两条独立的 base64 命令，通用脱敏器认不出来，
    // 因此认证帧必须在写入日志前整体打码。
    AppLog::line(QStringLiteral("smtp"),
                 sensitive ? QStringLiteral("C: <认证凭据已隐藏>")
                           : QStringLiteral("C: %1").arg(QString::fromUtf8(line)));
    const QByteArray payload = line + "\r\n";
    if (m_socket.write(payload) != payload.size() || !m_socket.waitForBytesWritten(10000)) {
        if (error)
            *error = QStringLiteral("SMTP 写入失败");
        return false;
    }
    int code = 0;
    QString text;
    if (!readResponse(&code, &text, error))
        return false;
    if (responseText)
        *responseText = text;
    if (!expected.contains(code)) {
        if (error)
            *error = QStringLiteral("SMTP %1：%2").arg(code).arg(text);
        return false;
    }
    return true;
}

bool SmtpClient::connectToServer(const Account &account, QString *error)
{
    if (account.smtpHost.trimmed().isEmpty()) {
        if (error)
            *error = QStringLiteral("SMTP 服务器为空");
        return false;
    }
    const QString security = account.smtpSecurity.toLower();
    const bool implicitTls = security == QStringLiteral("ssl") || security == QStringLiteral("tls");
    if (implicitTls) {
        m_socket.connectToHostEncrypted(account.smtpHost, quint16(account.smtpPort));
        if (!m_socket.waitForEncrypted(20000)) {
            if (error)
                *error = QStringLiteral("SMTP TLS 连接失败：%1").arg(m_socket.errorString());
            return false;
        }
    } else {
        m_socket.connectToHost(account.smtpHost, quint16(account.smtpPort));
        if (!m_socket.waitForConnected(15000)) {
            if (error)
                *error = QStringLiteral("SMTP 连接失败：%1").arg(m_socket.errorString());
            return false;
        }
    }
    int code = 0;
    QString text;
    if (!readResponse(&code, &text, error))
        return false;
    if (code != 220) {
        if (error)
            *error = QStringLiteral("SMTP 未就绪：%1 %2").arg(code).arg(text);
        return false;
    }
    if (!greet(error))
        return false;
    if (security == QStringLiteral("starttls")) {
        if (!command("STARTTLS", 220, error))
            return false;
        m_socket.startClientEncryption();
        if (!m_socket.waitForEncrypted(20000)) {
            if (error)
                *error = QStringLiteral("SMTP STARTTLS 失败：%1").arg(m_socket.errorString());
            return false;
        }
        // 加密后需要重新 EHLO 才能拿到新的能力列表。
        if (!greet(error))
            return false;
    }
    return true;
}

bool SmtpClient::greet(QString *error)
{
    m_capabilities.clear();
    if (commandAny("EHLO dearline", {250}, error, &m_capabilities))
        return true;
    // 老服务器可能只支持 HELO。
    return commandAny("HELO dearline", {250}, error);
}

bool SmtpClient::login(const Account &account, QString *error)
{
    if (account.username.isEmpty())
        return true;
    QString stepError;
    auto authFailed = [&stepError, error]() {
        // 535/534/538 基本都是凭据问题，翻译成可操作的提示。
        const bool credential = stepError.contains(QStringLiteral("SMTP 535"))
            || stepError.contains(QStringLiteral("SMTP 534"))
            || stepError.contains(QStringLiteral("SMTP 538"))
            || stepError.contains(QStringLiteral("AUTH"));
        if (error) {
            *error = credential
                ? QStringLiteral("认证失败：请检查用户名与密码。Gmail / Outlook / QQ 等需要在服务商后台"
                                 "生成「应用专用密码」（服务器返回：%1）")
                      .arg(stepError)
                : stepError;
        }
        return false;
    };

    const bool plainSupported = m_capabilities.contains(QStringLiteral("PLAIN"), Qt::CaseInsensitive);
    const bool loginSupported = m_capabilities.contains(QStringLiteral("LOGIN"), Qt::CaseInsensitive);
    auto tryPlain = [&]() {
        const QByteArray payload = '\0' + account.username.toUtf8() + '\0' + account.password.toUtf8();
        return commandAny("AUTH PLAIN " + payload.toBase64(), {235}, &stepError, nullptr, true);
    };

    // 服务器只提供 PLAIN 时直接用 AUTH PLAIN，不要去试 LOGIN。
    if (plainSupported && !loginSupported) {
        if (tryPlain())
            return true;
        return authFailed();
    }
    if (!command("AUTH LOGIN", 334, &stepError)) {
        if (plainSupported && tryPlain())
            return true;
        return authFailed();
    }
    if (!commandAny(base64Line(account.username).trimmed(), {334}, &stepError, nullptr, true))
        return authFailed();
    if (!commandAny(base64Line(account.password).trimmed(), {235}, &stepError, nullptr, true))
        return authFailed();
    return true;
}

bool SmtpClient::testConnection(const Account &account, QString *error)
{
    if (!connectToServer(account, error))
        return false;
    if (!login(account, error)) {
        m_socket.close();
        return false;
    }
    command("QUIT", 221, nullptr);
    m_socket.close();
    return true;
}

bool SmtpClient::send(const Account &account, const Mail &mail, const QByteArray &mime,
                      QString *error)
{
    if (!connectToServer(account, error))
        return false;
    if (!login(account, error)) {
        m_socket.close();
        return false;
    }
    if (!command("MAIL FROM:<" + account.email.toUtf8() + ">", 250, error)) {
        m_socket.close();
        return false;
    }
    QStringList envelopeRecipients = mail.to;
    for (const QString &cc : mail.cc) {
        if (!cc.trimmed().isEmpty())
            envelopeRecipients << cc;
    }
    for (const QString &recipient : envelopeRecipients) {
        QString name;
        QString email = recipient;
        const int lt = recipient.indexOf(QLatin1Char('<'));
        const int gt = recipient.lastIndexOf(QLatin1Char('>'));
        if (lt >= 0 && gt > lt)
            email = recipient.mid(lt + 1, gt - lt - 1).trimmed();
        if (email.isEmpty())
            continue;
        if (!commandAny("RCPT TO:<" + email.toUtf8() + ">", {250, 251}, error)) {
            m_socket.close();
            return false;
        }
    }
    if (!command("DATA", 354, error)) {
        m_socket.close();
        return false;
    }
    QByteArray body;
    for (const QByteArray &line : mime.split('\n')) {
        QByteArray clean = line;
        if (clean.endsWith('\r'))
            clean.chop(1);
        if (clean.startsWith('.'))
            clean.prepend('.');
        body += clean + "\r\n";
    }
    body += ".\r\n";
    if (m_socket.write(body) != body.size() || !m_socket.waitForBytesWritten(30000)) {
        if (error)
            *error = QStringLiteral("SMTP 正文写入失败");
        m_socket.close();
        return false;
    }
    int code = 0;
    QString text;
    if (!readResponse(&code, &text, error) || code != 250) {
        if (error && code != 250)
            *error = QStringLiteral("SMTP 发信失败：%1 %2").arg(code).arg(text);
        m_socket.close();
        return false;
    }
    // DATA 的 250 已经代表服务器接收；QUIT 只是收尾，不能等 221 才返回，
    // 否则进程在等待期间退出会让本地状态仍是 pending，重启后重复投递。
    m_socket.write("QUIT\r\n");
    m_socket.flush();
    m_socket.disconnectFromHost();
    m_socket.close();
    return true;
}

} // namespace Dearline
