import QtQuick
import QtQuick.Controls

Item {
    id: root

    property var theme
    visible: app.sourceVisible
    z: 230

    Rectangle {
        anchors.fill: parent
        color: "#0B0F1750"
        MouseArea { anchors.fill: parent }
    }

    SoftShadow {
        target: sourceCard
        radius: 16
        blur: 28
        offsetY: 10
        color: "#5A000000"
    }

    Rectangle {
        id: sourceCard
        width: 820
        height: 640
        anchors.centerIn: parent
        radius: 16
        color: "#FFFFFF"

        Text {
            x: 28
            y: 22
            text: "邮件原文"
            color: root.theme.text
            font.family: root.theme.fontFamily
            font.pixelSize: 19
            font.weight: Font.Bold
        }

        Item {
            anchors.right: parent.right
            anchors.rightMargin: 18
            y: 16
            width: 34
            height: 34

            Icon {
                anchors.centerIn: parent
                name: "x"
                Accessible.role: Accessible.Button
                Accessible.name: "关闭"
                Accessible.onPressAction: app.closeSource()
                size: 17
                color: "#6B7383"
                strokeWidth: 1.8
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: app.closeSource()
            }
        }

        Rectangle {
            anchors.top: parent.top
            anchors.topMargin: 62
            width: parent.width
            height: 1
            color: "#EFF1F5"
        }

        ScrollView {
            id: sourceScroll
            anchors.top: parent.top
            anchors.topMargin: 74
            anchors.left: parent.left
            anchors.leftMargin: 24
            anchors.right: parent.right
            anchors.rightMargin: 24
            anchors.bottom: footer.top
            anchors.bottomMargin: 14
            clip: true

            TextArea {
                id: sourceArea
                text: app.sourceText
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.Wrap
                padding: 14
                color: "#1F2633"
                selectionColor: root.theme.brand
                font.family: root.theme.monoFontFamily
                font.pixelSize: 12
                background: Rectangle {
                    radius: 10
                    color: "#F7F9FD"
                    border.width: 1
                    border.color: "#E8EDF6"
                }
            }
        }

        Item {
            id: footer
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 18
            anchors.leftMargin: 24
            anchors.rightMargin: 24
            height: 40

            Rectangle {
                width: 96
                height: 40
                radius: 9
                color: copyMouse.containsMouse ? "#F3F6FC" : "#FFFFFF"
                border.width: 1
                border.color: "#E4E8EF"

                Text {
                    anchors.centerIn: parent
                    text: "复制"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                }

                MouseArea {
                    id: copyMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        app.copyToClipboard(app.sourceText)
                        app.showToast("已复制邮件原文", false)
                    }
                }
            }

            Rectangle {
                x: parent.width - 96
                width: 96
                height: 40
                radius: 9
                color: closeMouse.containsMouse ? root.theme.brandHover : root.theme.brand

                Text {
                    anchors.centerIn: parent
                    text: "关闭"
                    Accessible.role: Accessible.Button
                    Accessible.name: "关闭"
                    Accessible.onPressAction: app.closeSource()
                    color: "white"
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: closeMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: app.closeSource()
                }
            }
        }
    }
}
