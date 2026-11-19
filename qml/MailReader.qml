import QtQuick
import QtQuick.Controls

Rectangle {
    id: root

    property var theme
    property var mail: app.selectedMail

    color: theme.surface
    clip: true

    // ---------------- toolbar ----------------
    Item {
        id: toolbar
        width: parent.width
        height: 70

        Row {
            x: 20
            anchors.verticalCenter: parent.verticalCenter
            spacing: 34

            ActionButton {
                theme: root.theme
                icon: "archive"
                text: "归档"
                enabled: app.hasSelection
                onClicked: app.archiveSelected()
            }
            ActionButton {
                theme: root.theme
                icon: "mail"
                text: "标为未读"
                enabled: app.hasSelection
                onClicked: app.markUnreadSelected()
            }
            ActionButton {
                id: moveButton
                theme: root.theme
                icon: "folder"
                text: "移动到"
                trailingIcon: "chevron-down"
                enabled: app.hasSelection
                onClicked: moveMenu.showAt(moveButton)
            }
            ActionButton {
                theme: root.theme
                icon: "trash"
                text: "删除"
                enabled: app.hasSelection
                onClicked: app.trashSelected()
            }
            Item {
                width: 40
                height: 40

                Icon {
                    anchors.centerIn: parent
                    name: "more"
                    size: 20
                    color: root.theme.textSecondary
                    strokeWidth: 2.4
                }

                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: moreMenu.showAt(parent)
                }
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: "#EFF1F5"
        }
    }

    // ---------------- empty state ----------------
    Column {
        visible: !app.hasSelection
        anchors.centerIn: parent
        spacing: 16

        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            name: "mail-open"
            size: 54
            color: "#C9D1DE"
            strokeWidth: 1.2
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "选择一封邮件开始阅读"
            color: root.theme.textMuted
            font.family: root.theme.fontFamily
            font.pixelSize: 15
        }
    }

    // ---------------- content ----------------
    Flickable {
        id: scroller
        visible: app.hasSelection
        anchors.top: toolbar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        contentWidth: width
        contentHeight: contentColumn.height + 100
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
            width: 6
            contentItem: Rectangle {
                implicitWidth: 6
                radius: 3
                color: "#DCE1EA"
                opacity: parent.pressed ? 0.9 : 0.55
            }
        }

        Column {
            id: contentColumn
            x: 30
            y: 13
            width: root.width - 60
            spacing: 0

            Row {
                id: subjectRow
                spacing: 18
                height: 60

                Text {
                    id: subjectText
                    text: root.mail.subject || ""
                    color: root.theme.text
                    font.family: root.theme.fontFamily
                    font.pixelSize: 35
                    font.weight: Font.Bold
                    width: Math.min(implicitWidth, root.width - 60 - 100)
                    elide: Text.ElideRight
                    maximumLineCount: 1
                    anchors.top: parent.top
                    anchors.topMargin: 8
                }

                Item {
                    width: chip.visible ? chip.width : 0
                    height: 26
                    anchors.top: parent.top
                    anchors.topMargin: 21

                    TagChip {
                        id: chip
                        theme: root.theme
                        visible: root.mail.labelNames !== undefined && root.mail.labelNames.length > 0
                        text: root.mail.labelNames !== undefined && root.mail.labelNames.length > 0
                              ? root.mail.labelNames[0] : ""
                    }
                }
            }

            Item { width: 1; height: 26 }

            Item {
                id: senderBlock
                width: parent.width
                height: 81

                Avatar {
                    x: 0
                    y: 0
                    theme: root.theme
                    text: root.mail.avatar || ""
                    diameter: 56
                }

                Text {
                    x: 74
                    y: 0
                    text: root.mail.fromName || ""
                    color: root.theme.text
                    font.family: root.theme.fontFamily
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                }

                Row {
                    x: 74
                    y: 32
                    spacing: 6

                    Text {
                        text: "发送给我"
                        color: root.theme.textSecondary
                        font.family: root.theme.fontFamily
                        font.pixelSize: 16
                    }
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: "chevron-down"
                        size: 13
                        color: root.theme.textMuted
                        strokeWidth: 1.8
                    }
                }

                Text {
                    anchors.right: starButton.left
                    anchors.rightMargin: 22
                    y: 10
                    text: root.mail.dateLabel || ""
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 15
                }

                Item {
                    id: starButton
                    anchors.right: parent.right
                    anchors.rightMargin: 2
                    y: 8
                    width: 32
                    height: 32

                    Icon {
                        anchors.centerIn: parent
                        name: "star"
                        size: 21
                        filled: root.mail.starred === true
                        color: root.mail.starred === true ? "#F5B301" : "#7C8494"
                        strokeWidth: 1.6
                    }

                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: app.toggleStarSelected()
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: "#EEF0F4"
            }

            Item { width: 1; height: 24 }

            Text {
                width: Math.min(parent.width, 900)
                text: root.mail.body || ""
                textFormat: Text.PlainText
                color: "#14181F"
                font.family: root.theme.fontFamily
                font.pixelSize: 20
                font.weight: Font.Medium
                lineHeight: 0.95
                wrapMode: Text.WordWrap
            }

            Item { width: 1; height: 33 }

            Column {
                spacing: 14

                Repeater {
                    model: root.mail.attachments !== undefined ? root.mail.attachments : []
                    delegate: AttachmentCard {
                        required property var modelData
                        theme: root.theme
                        fileName: modelData.name
                        fileSize: modelData.sizeLabel
                    }
                }
            }

            Item { width: 1; height: 44 }

            Row {
                spacing: 14

                Rectangle {
                    width: 142
                    height: 55
                    radius: 10
                    color: replyMouse.containsMouse ? "#F7F9FD" : "#FFFFFF"
                    border.width: 1
                    border.color: "#E5E8EF"

                    Row {
                        anchors.centerIn: parent
                        spacing: 10
                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "reply"
                            size: 19
                            color: "#2A303B"
                            strokeWidth: 1.7
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "回复"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.Medium
                        }
                    }

                    MouseArea {
                        id: replyMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: app.replySelected()
                    }
                }

                Rectangle {
                    width: 122
                    height: 55
                    radius: 10
                    color: forwardMouse.containsMouse ? "#F7F9FD" : "#FFFFFF"
                    border.width: 1
                    border.color: "#E5E8EF"

                    Row {
                        anchors.centerIn: parent
                        spacing: 10
                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "forward"
                            size: 19
                            color: "#2A303B"
                            strokeWidth: 1.7
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "转发"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.Medium
                        }
                    }

                    MouseArea {
                        id: forwardMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: app.forwardSelected()
                    }
                }
            }
        }
    }

    PopupMenu {
        id: moveMenu
        parent: root
        theme: root.theme
        items: [
            { label: "收件箱", action: function() { app.moveSelected("inbox") } },
            { label: "归档", action: function() { app.moveSelected("archive") } },
            { label: "垃圾邮件", action: function() { app.moveSelected("trash") } }
        ]
    }

    PopupMenu {
        id: moreMenu
        parent: root
        theme: root.theme
        items: [
            { label: "标为未读", action: function() { app.markUnreadSelected() } },
            { label: "标为已读", action: function() { if (app.selectedId) store.markRead([app.selectedId], true) } },
            { label: "移至垃圾邮件", action: function() { app.moveSelected("trash") } },
            { label: "Agent 活动", action: function() { app.toggleAgentPanel() } }
        ]
    }
}
