import QtQuick

// 圆角矩形。Qt Rectangle 自带抗锯齿圆角，比这里以前的 Canvas 绘制快得多，
// 而且不会在尺寸变化时阻塞渲染线程。
Rectangle {
    property color borderColor: "transparent"
    property real borderWidth: 0

    color: "#FFFFFF"
    radius: 12
    border.color: borderColor
    border.width: borderWidth
    antialiasing: true
}
