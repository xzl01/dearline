import QtQuick
import QtQuick.Controls

Item {
    id: root

    property var theme
    visible: app.aiVisible
    z: 240

    Rectangle {
        anchors.fill: parent
        color: "#0B0F1750"
        MouseArea { anchors.fill: parent }
    }

    SoftShadow {
        target: card
        radius: 16
        blur: 28
        offsetY: 10
        color: "#5A000000"
    }

    Rectangle {
        id: card
        objectName: "assistantDialog"
        width: Math.min(760, parent.width - 80)
        height: Math.min(620, parent.height - 80)
        anchors.centerIn: parent
        radius: 16
        color: "#FFFFFF"

        Text {
            x: 28
            y: 22
            text: app.aiTitle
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
                size: 17
                color: "#6B7383"
                strokeWidth: 1.8
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: app.closeAiResult()
            }
        }

        Text {
            x: 28
            y: 54
            width: parent.width - 56
            text: app.aiBusy
                  ? "正在调用 Agent…"
                  : (app.aiStatus.length > 0
                     ? app.aiStatus
                     : "结果由本机 Agent 生成，请检查后使用。")
            color: app.aiStatus.length > 0 && !app.aiBusy ? "#B42318" : root.theme.textMuted
            font.family: root.theme.fontFamily
            font.pixelSize: 12
            elide: Text.ElideRight
        }

        Rectangle {
            anchors.top: parent.top
            anchors.topMargin: 78
            width: parent.width
            height: 1
            color: "#EFF1F5"
        }

        ScrollView {
            anchors.top: parent.top
            anchors.topMargin: 92
            anchors.left: parent.left
            anchors.leftMargin: 24
            anchors.right: parent.right
            anchors.rightMargin: 24
            anchors.bottom: footer.top
            anchors.bottomMargin: 14
            clip: true

            TextArea {
                id: resultArea
                text: app.aiResult
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.Wrap
                padding: 14
                color: "#1F2633"
                selectionColor: root.theme.brand
                font.family: root.theme.fontFamily
                font.pixelSize: 15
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
                id: closeButton
                width: 96
                height: 40
                radius: 9
                color: closeMouse.containsMouse ? "#F3F6FC" : "#FFFFFF"
                border.width: 1
                border.color: "#E4E8EF"

                Text {
                    anchors.centerIn: parent
                    text: "关闭"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                }

                MouseArea {
                    id: closeMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: app.closeAiResult()
                }
            }

            Rectangle {
                x: parent.width - width
                width: app.aiAction === "draft" && !app.aiBusy ? 118 : 108
                height: 40
                radius: 9
                visible: !app.aiBusy && app.aiResult.length > 0
                color: primaryMouse.containsMouse ? root.theme.brandHover : root.theme.brand

                Text {
                    anchors.centerIn: parent
                    text: app.aiAction === "draft" ? "写入回信" : "复制译文"
                    color: "white"
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: primaryMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: app.applyAiResult()
                }
            }

            Rectangle {
                x: parent.width - (app.aiAction === "draft" && !app.aiBusy ? 118 : 108) - 116
                width: 108
                height: 40
                radius: 9
                visible: !app.aiBusy && app.aiResult.length > 0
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
                    onClicked: app.copyAiResult()
                }
            }
        }
    }
}
