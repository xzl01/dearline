import QtQuick

Rectangle {
    id: root
    property var theme
    property string text: ""

    implicitWidth: label.implicitWidth + 40
    implicitHeight: 26
    radius: 8
    color: theme ? theme.brandSoft : "#E4EDFF"

    Text {
        id: label
        anchors.centerIn: parent
        text: root.text
        color: root.theme ? root.theme.brandText : "#2D6BFF"
        font.family: root.theme ? root.theme.fontFamily : "Noto Sans CJK SC"
        font.pixelSize: 15
        font.weight: Font.Medium
        renderType: Text.QtRendering
    }
}
