import QtQuick

Item {
    id: root
    objectName: "actionButton"

    property var theme
    property string icon: "archive"
    property string text: ""
    property string trailingIcon: ""
    // 窄窗口下只显示图标，避免工具栏挤出阅读区。
    property bool compact: false
    // 不重复声明 enabled：沿用 Item.enabled，禁用时子项也不再接收鼠标事件。
    signal clicked()

    // 无障碍：让 VoiceOver / AX 能读出一个按钮并激活它。
    Accessible.role: Accessible.Button
    Accessible.name: root.text.length > 0 ? root.text : root.icon
    Accessible.onPressAction: if (root.enabled) root.clicked()

    implicitWidth: content.implicitWidth + 18
    implicitHeight: 40

    Rectangle {
        anchors.fill: parent
        radius: 9
        color: mouse.containsMouse && root.enabled ? (root.theme ? "#E9EFFA" : "#E9EFFA") : "transparent"
    }

    Row {
        id: content
        anchors.centerIn: parent
        spacing: 8

        Icon {
            id: iconItem
            name: root.icon
            size: 20
            color: root.enabled ? (root.theme ? root.theme.textSecondary : "#5A6270") : "#C3C9D4"
            anchors.verticalCenter: parent.verticalCenter
            strokeWidth: 1.7
        }
        Text {
            visible: !root.compact
            text: root.text
            font.family: root.theme ? root.theme.fontFamily : "Noto Sans CJK SC"
            font.pixelSize: 16
            font.weight: Font.Medium
            color: root.enabled ? (root.theme ? root.theme.text : "#0B0F17") : "#C3C9D4"
            anchors.verticalCenter: parent.verticalCenter
        }
        Icon {
            visible: root.trailingIcon !== ""
            name: root.trailingIcon
            size: 14
            color: root.theme ? root.theme.textMuted : "#8A93A2"
            anchors.verticalCenter: parent.verticalCenter
            strokeWidth: 1.8
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: if (root.enabled) root.clicked()
    }
}
