import QtQuick

Rectangle {
    id: root

    property var theme
    property string text: ""
    property int diameter: 44
    property color background: theme ? theme.avatarBg : "#E2E9F6"
    property color foreground: theme ? theme.avatarText : "#4C5566"

    width: diameter
    height: diameter
    radius: diameter / 2
    color: background

    Text {
        anchors.centerIn: parent
        // 头像里只放 1–2 个缩写字符；限宽 + 裁剪兜底，防止异常数据显示溢出圆圈。
        width: root.diameter - 6
        text: root.text
        color: root.foreground
        font.family: root.theme ? root.theme.fontFamily : "Noto Sans CJK SC"
        font.pixelSize: Math.round(root.diameter * 0.34)
        font.weight: Font.Medium
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        maximumLineCount: 1
        clip: true
        renderType: Text.NativeRendering
    }
}
