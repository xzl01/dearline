#include "core/AppLog.h"

#include <QDateTime>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <QTextStream>

#include <cstdio>

namespace Dearline {

namespace {

QMutex g_mutex;
QFile *g_file = nullptr;
QString g_path;
QtMessageHandler g_previousHandler = nullptr;

void writeRaw(const QString &line)
{
    QMutexLocker locker(&g_mutex);
    if (g_file && g_file->isOpen()) {
        QTextStream stream(g_file);
        stream << line << '\n';
        stream.flush();
    }
}

void messageHandler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    Q_UNUSED(context)
    const char *level = "info";
    switch (type) {
    case QtDebugMsg:
        level = "debug";
        break;
    case QtInfoMsg:
        level = "info";
        break;
    case QtWarningMsg:
        level = "warn";
        break;
    case QtCriticalMsg:
        level = "error";
        break;
    case QtFatalMsg:
        level = "fatal";
        break;
    }
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz"));
    const QString line = QStringLiteral("%1 [%2] %3").arg(stamp, QString::fromLatin1(level), message);
    writeRaw(line);
    std::fprintf(stderr, "%s\n", qPrintable(line));
    std::fflush(stderr);
    if (type == QtFatalMsg)
        std::abort();
}

} // namespace

void AppLog::init(const QString &path)
{
    QMutexLocker locker(&g_mutex);
    if (g_file)
        return;
    g_path = path;
    g_file = new QFile(path);
    if (!g_file->open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        delete g_file;
        g_file = nullptr;
        g_path.clear();
        return;
    }
    g_previousHandler = qInstallMessageHandler(messageHandler);
}

void AppLog::shutdown()
{
    QMutexLocker locker(&g_mutex);
    if (!g_file)
        return;
    qInstallMessageHandler(g_previousHandler);
    g_file->close();
    delete g_file;
    g_file = nullptr;
    g_path.clear();
}

bool AppLog::enabled()
{
    QMutexLocker locker(&g_mutex);
    return g_file && g_file->isOpen();
}

QString AppLog::filePath()
{
    QMutexLocker locker(&g_mutex);
    return g_path;
}

void AppLog::line(const QString &scope, const QString &message)
{
    if (!enabled())
        return;
    const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz"));
    writeRaw(QStringLiteral("%1 [%2] %3").arg(stamp, scope, maskSecrets(message)));
}

QString AppLog::maskSecrets(const QString &text)
{
    QString out = text;
    const QString login = QStringLiteral("LOGIN ");
    const int loginAt = out.indexOf(login, 0, Qt::CaseInsensitive);
    if (loginAt >= 0) {
        // 保留 LOGIN 之前的标签，凭证整体打掉
        out = out.left(loginAt + login.size()) + QStringLiteral("***");
        return out;
    }
    const QString authPlain = QStringLiteral("AUTHENTICATE PLAIN ");
    const int authAt = out.indexOf(authPlain, 0, Qt::CaseInsensitive);
    if (authAt >= 0) {
        out = out.left(authAt + authPlain.size()) + QStringLiteral("***");
        return out;
    }
    const QString auth = QStringLiteral("AUTH ");
    const int plainAuthAt = out.indexOf(auth, 0, Qt::CaseInsensitive);
    if (plainAuthAt >= 0)
        out = out.left(plainAuthAt + auth.size()) + QStringLiteral("***");
    return out;
}

} // namespace Dearline
