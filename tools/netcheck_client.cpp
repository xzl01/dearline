// 真实服务器联调：用应用自己的 ImapClient / SmtpClient 跑一遍登录（凭据只在本机使用）。
// 用法: ./dearline-netcheck client imap imap.example.com 993 ssl user pass
//       ./dearline-netcheck client smtp smtp.example.com 465 ssl user pass
#include "core/Account.h"
#include "core/ImapClient.h"
#include "core/SmtpClient.h"

#include <QCoreApplication>
#include <cstdio>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc < 8 || QString::fromLatin1(argv[1]) != QLatin1String("client")) {
        std::fprintf(stderr,
                     "用法: %s client <imap|smtp> <host> <port> <ssl|starttls|none> <user> <pass>\n",
                     argv[0]);
        return 2;
    }
    const QString kind = QString::fromLatin1(argv[2]).toLower();
    const QString host = QString::fromLatin1(argv[3]);
    const int port = QString::fromLatin1(argv[4]).toInt();
    const QString security = QString::fromLatin1(argv[5]).toLower();
    const QString user = QString::fromLatin1(argv[6]);
    const QString pass = QString::fromLatin1(argv[7]);

    Dearline::Account account;
    account.id = QStringLiteral("probe");
    account.name = QStringLiteral("probe");
    account.email = user;
    account.username = user;
    account.password = pass;
    if (kind == QStringLiteral("imap")) {
        account.imapHost = host;
        account.imapPort = port;
        account.imapSecurity = security;
    } else {
        account.smtpHost = host;
        account.smtpPort = port;
        account.smtpSecurity = security;
    }

    QString error;
    bool ok = false;
    if (kind == QStringLiteral("imap")) {
        Dearline::ImapClient client;
        ok = client.testConnection(account, &error);
    } else {
        Dearline::SmtpClient client;
        ok = client.testConnection(account, &error);
    }
    std::printf("%s %s:%d (%s) → %s\n", qPrintable(kind), qPrintable(host), port,
                qPrintable(security), ok ? "认证成功" : "失败");
    if (!ok)
        std::printf("错误：%s\n", qPrintable(error));
    return ok ? 0 : 1;
}
