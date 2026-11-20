import QtQuick

Item {
    id: root
    objectName: "sidebarRow"

    property var theme
    property string icon: "inbox"
    property string label: ""
    property int badge: 0
    property bool selected: false
    // 悬停由 Sidebar 统一管理，避免 MouseArea 的 enter/exit 丢掉时两行同时保留高亮。
    property bool hovered: false
    property bool hasChevron: false
    property bool trailingChevron: false
    // 有异常需要提醒时（比如已发送里有发送失败的邮件）在右侧显示一个红点。
    property bool alert: false
    signal clicked()
    signal hoverEntered()
    signal hoverExited()

    // 无障碍：侧栏行读作按钮，带上名称与未读数。
    Accessible.role: Accessible.Button
    Accessible.name: root.badge > 0 ? (root.label + "，" + root.badge + " 条未读") : root.label
    Accessible.onPressAction: root.clicked()

    height: 53

    Rectangle {
        anchors.fill: parent
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        radius: 10
        color: root.selected ? root.theme.sidebarSelected : "transparent"
        Behavior on color { ColorAnimation { duration: 110 } }
    }

    Rectangle {
        anchors.fill: parent
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        radius: 10
        color: "#E3ECFB"
        visible: root.hovered && !root.selected
    }

    Icon {
        id: iconItem
        x: 38
        anchors.verticalCenter: parent.verticalCenter
        name: root.icon
        size: 20
        color: root.selected ? root.theme.brand : root.theme.textSecondary
        strokeWidth: 1.7
    }

    Text {
        x: 68
        anchors.verticalCenter: parent.verticalCenter
        text: root.label
        font.family: root.theme.fontFamily
        font.pixelSize: 17
        font.weight: root.selected ? Font.DemiBold : Font.Medium
        color: root.selected ? root.theme.brand : root.theme.text
    }

    Text {
        visible: root.badge > 0
        anchors.right: parent.right
        anchors.rightMargin: 38
        anchors.verticalCenter: parent.verticalCenter
        text: root.badge
        font.family: root.theme.fontFamily
        font.pixelSize: 16
        font.weight: Font.DemiBold
        color: root.theme.brand
    }

    Icon {
        visible: root.trailingChevron
        anchors.right: parent.right
        anchors.rightMargin: 30
        anchors.verticalCenter: parent.verticalCenter
        name: "chevron-right"
        size: 16
        color: root.theme.textMuted
        strokeWidth: 1.8
    }

    Rectangle {
        visible: root.alert
        width: 8
        height: 8
        radius: 4
        color: "#D92D20"
        anchors.right: parent.right
        anchors.rightMargin: 40
        anchors.verticalCenter: parent.verticalCenter
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
        onEntered: root.hoverEntered()
        onExited: root.hoverExited()
    }
}
