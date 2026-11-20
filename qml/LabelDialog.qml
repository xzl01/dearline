import QtQuick
import QtQuick.Controls

Item {
    id: root

    property var theme
    visible: app.labelsVisible
    z: 220

    function isActive(labelId) {
        const list = app.selectedMail.labels
        if (!list)
            return false
        return list.indexOf(labelId) >= 0
    }

    Rectangle {
        anchors.fill: parent
        color: "#0B0F1750"
        MouseArea { anchors.fill: parent }
    }

    SoftShadow {
        target: card
        radius: 16
        blur: 26
        offsetY: 9
        color: "#5A000000"
    }

    Rectangle {
        id: card
        width: 470
        height: 500
        anchors.centerIn: parent
        radius: 16
        color: "#FFFFFF"

        Text {
            x: 26
            y: 22
            text: "标签"
            color: root.theme.text
            font.family: root.theme.fontFamily
            font.pixelSize: 20
            font.weight: Font.Bold
        }

        Text {
            x: 26
            y: 54
            width: parent.width - 52
            text: "为选中的邮件添加或移除标签；也可以新建标签。"
            color: root.theme.textMuted
            font.family: root.theme.fontFamily
            font.pixelSize: 13
            wrapMode: Text.Wrap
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
                Accessible.onPressAction: app.closeLabels()
                size: 17
                color: "#6B7383"
                strokeWidth: 1.8
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: app.closeLabels()
            }
        }

        Rectangle {
            anchors.top: parent.top
            anchors.topMargin: 88
            width: parent.width
            height: 1
            color: "#EFF1F5"
        }

        ListView {
            id: labelList
            x: 16
            y: 98
            width: parent.width - 32
            height: 270
            clip: true
            model: store.labels
            spacing: 2

            delegate: Rectangle {
                required property var modelData
                width: labelList.width
                height: 46
                radius: 8
                color: rowMouse.containsMouse ? "#F6F8FC" : "transparent"

                Rectangle {
                    id: checkbox
                    x: 10
                    anchors.verticalCenter: parent.verticalCenter
                    width: 22
                    height: 22
                    radius: 6
                    color: root.isActive(modelData.id) ? root.theme.brand : "transparent"
                    border.width: root.isActive(modelData.id) ? 0 : 1.5
                    border.color: "#C7CEDA"

                    Icon {
                        anchors.centerIn: parent
                        visible: root.isActive(modelData.id)
                        name: "check"
                        size: 13
                        color: "white"
                        strokeWidth: 2.4
                    }
                }

                Text {
                    x: 46
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.name
                    color: root.theme.text
                    font.family: root.theme.fontFamily
                    font.pixelSize: 15
                }

                Text {
                    anchors.right: deleteButton.left
                    anchors.rightMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.count + " 封"
                    color: root.theme.textMuted
                    font.family: root.theme.fontFamily
                    font.pixelSize: 12
                }

                Item {
                    id: deleteButton
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    width: 26
                    height: 26

                    Icon {
                        anchors.centerIn: parent
                        name: "trash"
                        size: 14
                        color: deleteMouse.containsMouse ? "#D92D20" : "#B4BCC9"
                        strokeWidth: 1.7
                    }

                    MouseArea {
                        id: deleteMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: app.deleteLabel(modelData.id)
                    }
                }

                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    anchors.rightMargin: 70
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: app.toggleLabel(modelData.id)
                }
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 74
            x: 26
            width: parent.width - 52
            height: 1
            color: "#EFF1F5"
        }

        Item {
            anchors.left: parent.left
            anchors.leftMargin: 26
            anchors.right: parent.right
            anchors.rightMargin: 26
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 20
            height: 40

            TextField {
                id: newLabelField
                width: parent.width - 92
                height: 40
                padding: 0
                leftPadding: 12
                background: Rectangle {
                    radius: 8
                    color: "#F7F9FD"
                    border.width: 1
                    border.color: newLabelField.activeFocus ? root.theme.brand : "#E4E8F0"
                }
                placeholderText: "新建标签…"
                placeholderTextColor: "#A6AEBC"
                color: root.theme.text
                selectionColor: root.theme.brand
                font.family: root.theme.fontFamily
                font.pixelSize: 14
                onAccepted: {
                    if (text.trim().length > 0) {
                        app.createLabel(text)
                        text = ""
                    }
                }
            }

            Rectangle {
                x: parent.width - 82
                width: 82
                height: 40
                radius: 8
                color: createMouse.containsMouse ? root.theme.brandHover : root.theme.brand

                Text {
                    anchors.centerIn: parent
                    text: "新建"
                    color: "white"
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: createMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (newLabelField.text.trim().length > 0) {
                            app.createLabel(newLabelField.text)
                            newLabelField.text = ""
                        }
                    }
                }
            }
        }
    }
}
