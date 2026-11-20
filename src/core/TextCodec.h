#pragma once

#include <QByteArray>
#include <QString>

namespace Dearline {

// 把指定字符集编码的字节解码成 QString。
// 顺序：UTF-8/ASCII/Latin1 快速路径 -> Qt 自带（含 ICU 的构建）-> iconv 兜底。
// Qt 在没有 ICU 的平台上只支持 Unicode 与 Latin1，中文邮件常见的 GBK/GB18030
// 必须靠 iconv（macOS 的 libiconv、Linux 的 glibc）才能正确解码。
QString decodeText(const QByteArray &data, const QString &charset);

} // namespace Dearline
