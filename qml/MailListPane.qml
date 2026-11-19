import QtQuick
import QtQuick.Controls
import org.deepin.dtk 1.0 as Dtk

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

        Row {
            x: 20
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            Text {
                text: app.listTitle
                color: theme.text
                font.family: theme.fontFamily
                font.pixelSize: 23
                font.weight: Font.Bold
            }

            Item {
                id: viewButton
                width: 26
                height: 26
                anchors.verticalCenter: parent.verticalCenter

                Icon {
                    anchors.centerIn: parent
                    name: "chevron-down"
                    size: 15
                    color: viewMouse.containsMouse ? theme.brand : theme.textMuted
                    strokeWidth: 2
                }

                MouseArea {
                    id: viewMouse
                    anchors.fill: parent
                    anchors.margins: -4
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: viewMenu.showAt(viewButton)
                }
            }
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

    function showViewMenu() {
        viewMenu.showAt(viewButton)
    }

    AppMenu {
        id: viewMenu
        parent: root
        theme: root.theme
        preferredWidth: 200

        AppMenuItem {
            theme: root.theme
            menu: viewMenu
            text: "按会话分组"
            checkable: true
            checked: app.threaded
            onTriggered: app.setThreaded(!app.threaded)
        }

        AppMenuSeparator { theme: root.theme }

        AppMenuItem {
            theme: root.theme
            menu: viewMenu
            text: "日期：新 → 旧"
            checkable: true
            checked: app.sortMode === 0
            onTriggered: app.setSortMode(0)
        }
        AppMenuItem {
            theme: root.theme
            menu: viewMenu
            text: "日期：旧 → 新"
            checkable: true
            checked: app.sortMode === 1
            onTriggered: app.setSortMode(1)
        }
        AppMenuItem {
            theme: root.theme
            menu: viewMenu
            text: "按发件人排序"
            checkable: true
            checked: app.sortMode === 2
            onTriggered: app.setSortMode(2)
        }
        AppMenuItem {
            theme: root.theme
            menu: viewMenu
            text: "按主题排序"
            checkable: true
            checked: app.sortMode === 3
            onTriggered: app.setSortMode(3)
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
            threadCount: model.threadCount
            selected: app.selectedId === model.mailId
            onClicked: {
                if (model.folder === "drafts")
                    app.openDraft(model.mailId)
                else
                    app.selectMail(model.mailId)
            }
        }

        Item {
            anchors.centerIn: parent
            visible: listView.count === 0
            width: parent.width - 80
            height: emptyColumn.height

            Column {
                id: emptyColumn
                width: parent.width
                spacing: 14

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: app.query.length > 0 ? "没有找到匹配的邮件" : "这里还没有邮件"
                    color: root.theme.textMuted
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                }

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: app.query.length === 0
                    text: "添加一个邮箱账户，填好 IMAP / SMTP 就能收发"
                    color: root.theme.textFaint
                    font.family: root.theme.fontFamily
                    font.pixelSize: 12
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    width: parent.width
                }

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: app.query.length === 0
                    width: 132
                    height: 38
                    radius: 9
                    color: addAccountMouse.containsMouse ? root.theme.brandHover : root.theme.brand

                    Text {
                        anchors.centerIn: parent
                        text: "添加邮箱账户"
                        color: "white"
                        font.family: root.theme.fontFamily
                        font.pixelSize: 13
                        font.weight: Font.Medium
                    }

                    MouseArea {
                        id: addAccountMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: app.requestAddAccount()
                    }
                }
            }
        }
    }
}
