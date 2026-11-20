import QtQuick

// 破坏性操作确认框：清空回收站、永久删除。
Item {
    id: root

    property var theme

    visible: app.confirmVisible
    z: 260

    Rectangle {
        anchors.fill: parent
        color: "#0B0F1750"

        MouseArea {
            anchors.fill: parent
            onClicked: app.cancelConfirm()
        }
    }

    SoftShadow {
        target: card
        radius: 16
        blur: 24
        offsetY: 8
        color: "#5A000000"
    }

    Rectangle {
        id: card
        width: 440
        height: body.height + 46 + 58
        anchors.centerIn: parent
        radius: 16
        color: "white"

        MouseArea { anchors.fill: parent }

        Column {
            id: body
            x: 28
            y: 26
            width: parent.width - 56
            spacing: 10

            Text {
                width: parent.width
                text: app.confirmTitle
                color: root.theme.text
                font.family: root.theme.fontFamily
                font.pixelSize: 19
                font.weight: Font.DemiBold
            }

            Text {
                width: parent.width
                text: app.confirmMessage
                color: root.theme.textSecondary
                font.family: root.theme.fontFamily
                font.pixelSize: 13
                lineHeight: 1.4
                wrapMode: Text.WordWrap
            }
        }

        Row {
            anchors.right: parent.right
            anchors.rightMargin: 24
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 20
            spacing: 10

            Rectangle {
                width: 88
                height: 38
                radius: 9
                color: cancelMouse.containsMouse ? "#F6F8FC" : "#FFFFFF"
                border.width: 1
                border.color: "#E4E8EF"

                Accessible.role: Accessible.Button
                Accessible.name: "取消"
                Accessible.onPressAction: app.cancelConfirm()

                Text {
                    anchors.centerIn: parent
                    text: "取消"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                }

                MouseArea {
                    id: cancelMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: app.cancelConfirm()
                }
            }

            Rectangle {
                width: Math.max(96, actionLabel.implicitWidth + 32)
                height: 38
                radius: 9
                color: actionMouse.containsMouse ? "#B42318" : "#D92D20"

                Accessible.role: Accessible.Button
                Accessible.name: app.confirmAction
                Accessible.onPressAction: app.acceptConfirm()

                Text {
                    id: actionLabel
                    anchors.centerIn: parent
                    text: app.confirmAction
                    color: "white"
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: actionMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: app.acceptConfirm()
                }
            }
        }
    }

    Shortcut {
        sequence: "Escape"
        enabled: root.visible
        onActivated: app.cancelConfirm()
    }
}
