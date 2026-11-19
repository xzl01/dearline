// 真实服务器连通性自检：只做 TLS 握手 + 服务器问候 + 能力协商，不做认证。
// 用法: ./dearline-netcheck imap imap.example.com 993 ssl
//       ./dearline-netcheck smtp smtp.example.com 587 starttls
#include <QCoreApplication>
#include <QNetworkProxy>
#include <QSslCipher>
#include <QSslSocket>
#include <cstdio>

namespace {

bool readLine(QSslSocket &socket, QByteArray *line)
{
    while (!socket.canReadLine()) {
        if (!socket.waitForReadyRead(15000))
            return false;
    }
    *line = socket.readLine();
    return true;
}

bool command(QSslSocket &socket, const QByteArray &line, int *code, QByteArray *text)
{
    socket.write(line + "\r\n");
    if (!socket.waitForBytesWritten(10000))
        return false;
    while (true) {
        QByteArray response;
        if (!readLine(socket, &response))
            return false;
        if (response.size() < 3)
            continue;
        bool ok = false;
        const int value = response.left(3).toInt(&ok);
        if (ok) {
            *code = value;
            *text += response.mid(4).trimmed();
            if (response.size() > 3 && response.at(3) == '-')
                continue;
        }
        return true;
    }
}

} // namespace

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    if (argc < 5) {
        std::fprintf(stderr, "用法: %s <imap|smtp> <host> <port> <ssl|starttls|none>\n", argv[0]);
        return 2;
    }
    const QString mode = QString::fromLatin1(argv[1]).toLower();
    const QString host = QString::fromLatin1(argv[2]);
    const quint16 port = quint16(QString::fromLatin1(argv[3]).toInt());
    const QString security = QString::fromLatin1(argv[4]).toLower();

    QSslSocket socket;
    socket.setProxy(QNetworkProxy::NoProxy);
    if (security == QStringLiteral("ssl")) {
        socket.connectToHostEncrypted(host, port);
        if (!socket.waitForEncrypted(20000)) {
            std::fprintf(stderr, "TLS 握手失败: %s\n", qPrintable(socket.errorString()));
            return 1;
        }
    } else {
        socket.connectToHost(host, port);
        if (!socket.waitForConnected(15000)) {
            std::fprintf(stderr, "连接失败: %s\n", qPrintable(socket.errorString()));
            return 1;
        }
    }
    std::printf("连接 %s:%d (%s) 协议=%d 加密=%s\n", qPrintable(host), port,
                qPrintable(security), int(socket.sessionProtocol()),
                qPrintable(socket.sessionCipher().name()));

    QByteArray greeting;
    if (!readLine(socket, &greeting)) {
        std::fprintf(stderr, "读取问候失败: %s\n", qPrintable(socket.errorString()));
        return 1;
    }
    std::printf("问候: %s", greeting.constData());

    int code = 0;
    QByteArray text;
    if (security == QStringLiteral("starttls") && mode == QStringLiteral("smtp")) {
        if (!command(socket, "EHLO dearline", &code, &text) || code != 250) {
            std::fprintf(stderr, "EHLO 失败: %d %s\n", code, text.constData());
            return 1;
        }
        if (!command(socket, "STARTTLS", &code, &text) || code != 220) {
            std::fprintf(stderr, "STARTTLS 失败: %d %s\n", code, text.constData());
            return 1;
        }
        socket.startClientEncryption();
        if (!socket.waitForEncrypted(20000)) {
            std::fprintf(stderr, "STARTTLS 握手失败: %s\n", qPrintable(socket.errorString()));
            return 1;
        }
        std::printf("STARTTLS 已加密，协议=%d\n", int(socket.sessionProtocol()));
    }

    if (mode == QStringLiteral("smtp")) {
        text.clear();
        if (!command(socket, "EHLO dearline", &code, &text) || code != 250) {
            std::fprintf(stderr, "EHLO 失败: %d %s\n", code, text.constData());
            return 1;
        }
        std::printf("EHLO 能力: %s\n", text.constData());
        command(socket, "QUIT", &code, &text);
    } else {
        // IMAP 命令带标签，响应以标签 + OK/NO/BAD 结束。
        socket.write("A1 CAPABILITY\r\n");
        socket.waitForBytesWritten(10000);
        QByteArray capability;
        while (true) {
            QByteArray line;
            if (!readLine(socket, &line))
                break;
            if (line.startsWith("* "))
                capability += line;
            if (line.startsWith("A1 "))
                break;
        }
        std::printf("CAPABILITY: %s\n", capability.left(400).constData());
        socket.write("A2 LOGOUT\r\n");
        socket.waitForBytesWritten(10000);
    }
    socket.close();
    std::printf("OK\n");
    return 0;
}
