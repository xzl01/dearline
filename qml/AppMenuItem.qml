import QtQuick

// 菜单行：36 高，悬停浅蓝底，可显示选中勾。
Item {
    id: root

    property var theme
    property var menu: null
    property string text: ""
    property bool checkable: false
    property bool checked: false

    signal triggered()

    // 无障碍：菜单项可以被读屏读出与触发。
    Accessible.role: Accessible.MenuItem
    Accessible.name: root.text
    Accessible.checkable: root.checkable
    Accessible.checked: root.checkable && root.checked
    Accessible.onPressAction: {
        if (root.menu)
            root.menu.close()
        root.triggered()
    }

    height: 36
    width: parent ? parent.width : implicitWidth

    Rectangle {
        anchors.fill: parent
        radius: 7
        color: hover.containsMouse ? "#F1F5FD" : "transparent"
    }

    Row {
        id: row
        x: 10
        anchors.verticalCenter: parent.verticalCenter
        spacing: 8

        Icon {
            // 始终占位：不管这行能不能勾选，文字都对齐在同一列。
            anchors.verticalCenter: parent.verticalCenter
            name: "check"
            size: 14
            color: root.theme ? root.theme.brand : "#1552E8"
            strokeWidth: 2
            opacity: (root.checkable && root.checked) ? 1 : 0
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            width: root.width - 42
            elide: Text.ElideRight
            text: root.text
            color: root.theme ? root.theme.text : "#0B0F17"
            font.family: root.theme ? root.theme.fontFamily : "Noto Sans CJK SC"
            font.pixelSize: 14
        }
    }

    MouseArea {
        id: hover
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            if (root.menu)
                root.menu.close()
            root.triggered()
        }
    }
}
