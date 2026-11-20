#pragma once

#include "core/Account.h"
#include "core/MailTypes.h"

#include <QByteArray>
#include <QList>
#include <QSet>
#include <QSslSocket>
#include <QString>

namespace Dearline {

// 最小 IMAP 客户端：只做收件需要的 LOGIN/SELECT/SEARCH/FETCH。
// 支持隐式 TLS、STARTTLS 与明文连接，认证失败时会回退到 AUTHENTICATE PLAIN。
class ImapClient
{
public:
    ImapClient();

    bool fetchInbox(const Account &account, QList<Mail> *mails, QString *error = nullptr,
                    int maxMessages = 30, const QSet<QString> &skipUids = {},
                    quint32 expectedUidValidity = 0, quint32 *serverUidValidity = nullptr,
                    bool *uidValidityChanged = nullptr);
    // SELECT 响应里的 UIDVALIDITY；服务器未提供时为 0（完整无符号 32 位）。
    quint32 uidValidity() const { return m_uidValidity; }
    bool testConnection(const Account &account, QString *error = nullptr);
    // 按需下载单个附件：重新取整封邮件再按文件名抽取（实现简单、兼容性好）。
    bool fetchAttachment(const Account &account, quint32 uid, const QString &name,
                         QByteArray *data, QString *error = nullptr,
                         quint32 expectedUidValidity = 0, int occurrence = 0,
                         const QString &folder = {});
    // 把已读状态推回服务器（UID STORE \Seen），失败不影响本地。
    bool markSeen(const Account &account, quint32 uid, bool seen, QString *error = nullptr,
                  quint32 expectedUidValidity = 0, const QString &folder = {});
    // 把已发送邮件追加到服务器 Sent 目录（优先 \Sent 特殊用途，其次常见名字）。
    // 失败只返回错误，不抛出，调用方可以记录日志后继续。
    bool appendToSent(const Account &account, const QByteArray &raw, QString *error = nullptr);

    // 修改单个 UID 的某个标志位（\Seen / \Flagged 等），用于把本地状态回写服务器。
    bool setFlag(const Account &account, quint32 uid, const QString &flag, bool on,
                 QString *error = nullptr, quint32 expectedUidValidity = 0,
                 const QString &folder = {});

private:
    bool connectToServer(const Account &account, QString *error);
    bool readLine(QByteArray *line, QString *error);
    bool readLiteral(int size, QByteArray *data, QString *error);
    bool command(const QByteArray &tag, const QByteArray &text, QByteArray *response,
                 QString *error, bool *retryable = nullptr);
    bool login(const Account &account, QString *error);
    bool authenticatePlain(const Account &account, QString *error);
    bool selectFolder(const QString &folder, QString *error);
    bool searchAll(QList<quint32> *uids, QString *error);
    bool fetchRaw(quint32 uid, const Account &account, QByteArray *raw, QByteArray *metadata,
                  QString *error);
    bool fetchUid(quint32 uid, const Account &account, Mail *mail, QString *error);
    bool fetchMany(const QList<quint32> &uids, const Account &account, QList<Mail> *mails,
                   QString *error);
    void logout();

    QSslSocket m_socket;
    int m_tag = 0;
    bool m_preauthenticated = false; // 服务器 greeting 是 * PREAUTH 时跳过 LOGIN
    quint32 m_uidValidity = 0;       // 当前已 SELECT 邮箱的 UIDVALIDITY
};

} // namespace Dearline
