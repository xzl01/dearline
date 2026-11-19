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
        text: root.text
        color: root.foreground
        font.family: root.theme ? root.theme.fontFamily : "Noto Sans CJK SC"
        font.pixelSize: Math.round(root.diameter * 0.34)
        font.weight: Font.Medium
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        renderType: Text.NativeRendering
    }
}
