#include "macos/windowstyle.h"

#include <QColor>
#include <QGuiApplication>
#include <QWindow>

#import <AppKit/AppKit.h>

#include <cstdio>
#include <cstdlib>

void dearline_apply_macos_window_style(QWindow *window, const QColor &titleBarColor)
{
    if (!window)
        return;
    // 只有 cocoa 平台的 winId 才是 NSView；offscreen/minimal 下强转会崩。
    if (QGuiApplication::platformName() != QLatin1String("cocoa"))
        return;
    NSView *view = reinterpret_cast<NSView *>(window->winId());
    if (!view)
        return;
    NSWindow *nsWindow = [view window];
    if (!nsWindow)
        return;

    // 透明标题栏 + 隐藏标题文字：标题栏区域直接显示窗口背景色，
    // 和下面的 QML 顶栏连成一片；红绿灯按钮仍然保留。
    [nsWindow setTitlebarAppearsTransparent:YES];
    [nsWindow setTitleVisibility:NSWindowTitleHidden];
    [nsWindow setBackgroundColor:[NSColor colorWithSRGBRed:titleBarColor.redF()
                                                    green:titleBarColor.greenF()
                                                     blue:titleBarColor.blueF()
                                                    alpha:1.0]];

    if (std::getenv("DEARLINE_TRACE")) {
        std::fprintf(stderr,
                     "[trace] macOS 标题栏: transparent=%d titleHidden=%d bg=#%02X%02X%02X\n",
                     int([nsWindow titlebarAppearsTransparent]),
                     int([nsWindow titleVisibility] == NSWindowTitleHidden),
                     titleBarColor.red(), titleBarColor.green(), titleBarColor.blue());
        std::fflush(stderr);
    }
}
