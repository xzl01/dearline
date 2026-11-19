import QtQuick
import QtQuick.Controls

Rectangle {
    id: root

    property var theme

    width: 460
    color: theme.surface

    Rectangle {
        anchors.left: parent.left
        width: 1
        height: parent.height
        color: "#E8EDF5"
    }

    Item {
        id: header
        width: parent.width
        height: 68

        Text {
            x: 20
            anchors.verticalCenter: parent.verticalCenter
            text: app.listTitle
            color: theme.text
            font.family: theme.fontFamily
            font.pixelSize: 23
            font.weight: Font.Bold
        }

        Row {
            anchors.right: parent.right
            anchors.rightMargin: 50
            anchors.verticalCenter: parent.verticalCenter
            spacing: 28

            Item {
                width: allLabel.implicitWidth
                height: 40

                Text {
                    id: allLabel
                    anchors.centerIn: parent
                    text: "全部"
                    color: app.unreadOnly ? theme.textSecondary : theme.brand
                    font.family: theme.fontFamily
                    font.pixelSize: 18
                    font.weight: app.unreadOnly ? Font.Normal : Font.DemiBold
                }

                Rectangle {
                    visible: !app.unreadOnly
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 2
                    width: parent.width
                    height: 3
                    radius: 1.5
                    color: theme.brand
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: app.setUnreadOnly(false)
                }
            }

            Item {
                width: unreadLabel.implicitWidth
                height: 40

                Text {
                    id: unreadLabel
                    anchors.centerIn: parent
                    text: "未读"
                    color: app.unreadOnly ? theme.brand : theme.textSecondary
                    font.family: theme.fontFamily
                    font.pixelSize: 18
                    font.weight: app.unreadOnly ? Font.DemiBold : Font.Normal
                }

                Rectangle {
                    visible: app.unreadOnly
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 2
                    width: parent.width
                    height: 3
                    radius: 1.5
                    color: theme.brand
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: app.setUnreadOnly(true)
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

    ListView {
        id: listView
        anchors.top: header.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        topMargin: 10
        model: store.model
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AlwaysOff }

        delegate: MailListItem {
            required property var model

            width: listView.width
            theme: root.theme
            mailId: model.mailId
            avatarText: model.avatar
            sender: model.sender
            subject: model.subject
            preview: model.preview
            time: model.time
            unread: model.unread
            starred: model.starred
            hasAttachment: model.hasAttachment
            selected: app.selectedId === model.mailId
            onClicked: app.selectMail(model.mailId)
        }

        Text {
            anchors.centerIn: parent
            visible: listView.count === 0
            text: app.query.length > 0 ? "没有找到匹配的邮件" : "这里还没有邮件"
            color: root.theme.textMuted
            font.family: root.theme.fontFamily
            font.pixelSize: 14
        }
    }
}
