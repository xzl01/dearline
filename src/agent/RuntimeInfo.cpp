#include "agent/RuntimeInfo.h"

#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QStandardPaths>

namespace Dearline {

QString runtimeDir()
{
    QString base = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (base.isEmpty())
        base = QDir::tempPath();
    const QString dir = base + QStringLiteral("/dearline");
    QDir().mkpath(dir);
    QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    return dir;
}

QString defaultSocketPath()
{
    return runtimeDir() + QStringLiteral("/agent.sock");
}

QString runtimeInfoPath()
{
    return runtimeDir() + QStringLiteral("/agent.json");
}

bool writeRuntimeInfo(const QJsonObject &info)
{
    QFile file(runtimeInfoPath());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    file.write(QJsonDocument(info).toJson(QJsonDocument::Compact));
    file.close();
    QFile::setPermissions(file.fileName(), QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

QJsonObject readRuntimeInfo()
{
    QFile file(runtimeInfoPath());
    if (!file.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(file.readAll()).object();
}

void clearRuntimeInfo()
{
    QFile::remove(runtimeInfoPath());
}

} // namespace Dearline
