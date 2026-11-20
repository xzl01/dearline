import QtQuick
import QtQuick.Controls

Rectangle {
    id: root
    objectName: "mailListPane"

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

                Accessible.role: Accessible.Button
                Accessible.name: "全部邮件"
                Accessible.onPressAction: app.setUnreadOnly(false)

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

                Accessible.role: Accessible.Button
                Accessible.name: "只看未读"
                Accessible.onPressAction: app.setUnreadOnly(true)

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

Item {
        id: trashBar
        anchors.top: header.bottom
        width: parent.width
        height: visible ? 40 : 0
        visible: app.folder === "trash"

        Text {
            x: 20
            anchors.verticalCenter: parent.verticalCenter
            text: "回收站里的邮件可以恢复，清空后只能撤销一次"
            color: theme.textMuted
            font.family: theme.fontFamily
            font.pixelSize: 12
        }

        Rectangle {
            anchors.right: parent.right
            anchors.rightMargin: 20
            anchors.verticalCenter: parent.verticalCenter
            width: 96
            height: 28
            radius: 8
            color: emptyTrashMouse.containsMouse ? "#FDF0EE" : "transparent"
            border.width: 1
            border.color: "#F2CCC7"

            Text {
                anchors.centerIn: parent
                text: "清空回收站"
                color: "#D92D20"
                font.family: theme.fontFamily
                font.pixelSize: 12
            }

            MouseArea {
                id: emptyTrashMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: app.requestEmptyTrash()
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: "#F3F0EE"
        }
    }

    // 发送失败提示条：已发送里还有没发出去的邮件时显示，可直接全部重发。
    Item {
        id: sendBar
        anchors.top: trashBar.bottom
        width: parent.width
        height: visible ? 40 : 0
        visible: app.folder === "sent" && app.failedSends > 0

        Text {
            x: 20
            anchors.verticalCenter: parent.verticalCenter
            text: app.failedSends + " 封邮件没有发出去"
            color: "#B42318"
            font.family: theme.fontFamily
            font.pixelSize: 12
        }

        Rectangle {
            anchors.right: parent.right
            anchors.rightMargin: 20
            anchors.verticalCenter: parent.verticalCenter
            width: 88
            height: 28
            radius: 8
            color: retryAllMouse.containsMouse ? "#FDF0EE" : "transparent"
            border.width: 1
            border.color: "#F2CCC7"

            Text {
                anchors.centerIn: parent
                text: "重新发送"
                color: "#D92D20"
                font.family: theme.fontFamily
                font.pixelSize: 12
            }

            MouseArea {
                id: retryAllMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: app.retryFailedSends()
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: "#F3F0EE"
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

    Timer {
        id: hoverResumeTimer
        interval: 140
        repeat: false
        onTriggered: listView.hoverSuppressed = false
    }

    ListView {
        id: listView
        anchors.top: sendBar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        topMargin: 10
        model: store.model
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AlwaysOff }

        // 滚动时先关掉所有行 hover，停下 140ms 后再恢复；否则指针下的行
        // 会被连续 enter/exit，出现相邻两行同时高亮的闪烁。
        property bool hoverSuppressed: false
        onContentYChanged: {
            hoverSuppressed = true
            hoverResumeTimer.restart()
        }

        footer: Item {
            width: listView.width
            height: visible ? 64 : 0
            visible: listView.count > 0 && app.folder === "inbox" && app.syncLimit < 500

            Rectangle {
                anchors.centerIn: parent
                width: 132
                height: 34
                radius: 8
                color: loadMoreMouse.containsMouse ? "#F6F8FC" : "#FFFFFF"
                border.width: 1
                border.color: "#E4E8EF"

                Accessible.role: Accessible.Button
                Accessible.name: "加载更早邮件"
                Accessible.onPressAction: app.loadMoreMails()

                Text {
                    anchors.centerIn: parent
                    text: "加载更早邮件"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13
                }

                MouseArea {
                    id: loadMoreMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: app.loadMoreMails()
                }
            }
        }

        delegate: MailListItem {
            required property var model

            width: listView.width
            theme: root.theme
            hoverSuppressed: listView.hoverSuppressed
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
            failed: model.smtpStatus === "failed"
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

            function emptyTitle() {
                if (app.query.length > 0)
                    return "没有找到匹配的邮件"
                switch (app.folder) {
                case "trash": return "回收站是空的"
                case "spam": return "没有垃圾邮件"
                case "drafts": return "没有草稿"
                case "sent": return "还没有发出邮件"
                case "archive": return "归档里是空的"
                case "starred": return "还没有加星标的邮件"
                default: return "这里还没有邮件"
                }
            }

            Column {
                id: emptyColumn
                width: parent.width
                spacing: 14

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: emptyColumn.parent.emptyTitle()
                    color: root.theme.textMuted
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                }

                Column {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: app.query.length === 0 && store.accountList.length === 0
                    spacing: 6

                    Repeater {
                        model: ["① 点下面的按钮，填账户名和邮箱地址",
                                "② 填 IMAP / SMTP 后可「测试连接」；只填名称和邮箱就是本地账户",
                                "③ 保存后会立刻收一次信，之后随时点「立即收信」"]

                        Text {
                            required property string modelData
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: modelData
                            color: root.theme.textFaint
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                            horizontalAlignment: Text.AlignHCenter
                        }
                    }
                }

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    visible: app.query.length === 0 && store.accountList.length === 0
                    width: 132
                    height: 38
                    radius: 9
                    color: addAccountMouse.containsMouse ? root.theme.brandHover : root.theme.brand

                    Accessible.role: Accessible.Button
                    Accessible.name: "添加邮箱账户"
                    Accessible.onPressAction: app.requestAddAccount()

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
