#pragma once

#include <QString>

namespace Dearline {

// 轻量运行日志：--log <文件> 时把关键步骤写文件（同时复制到 stderr）。
// 密码类内容在写盘前统一脱敏，日志可以直接发给别人排查。
class AppLog
{
public:
    static void init(const QString &path);
    static void shutdown();
    static bool enabled();
    static QString filePath();

    static void line(const QString &scope, const QString &message);

    // 把 LOGIN / AUTHENTICATE 里的凭据替换成 ***。
    static QString maskSecrets(const QString &text);
};

} // namespace Dearline
