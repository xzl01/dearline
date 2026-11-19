#pragma once

class QColor;
class QWindow;

// macOS：把原生标题栏做成透明并用窗口背景色填充，避免标题栏（系统灰白）
// 与 QML 顶栏（#F0F4FE）之间出现一条明显的色差。
void dearline_apply_macos_window_style(QWindow *window, const QColor &titleBarColor);
