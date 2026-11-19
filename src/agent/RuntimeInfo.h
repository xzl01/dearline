#pragma once

#include <QJsonObject>
#include <QString>

namespace Dearline {

QString runtimeDir();
QString defaultSocketPath();
QString runtimeInfoPath();
bool writeRuntimeInfo(const QJsonObject &info);
QJsonObject readRuntimeInfo();
void clearRuntimeInfo();

} // namespace Dearline
