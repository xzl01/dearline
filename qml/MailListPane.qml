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

    Dtk.Menu {
        id: viewMenu
        parent: root

        Dtk.MenuItem {
            text: (app.threaded ? "✓  " : "     ") + "按会话分组"
            onTriggered: app.setThreaded(!app.threaded)
        }
        Dtk.MenuSeparator { }
        Dtk.MenuItem {
            text: (app.sortMode === 0 ? "✓  " : "     ") + "日期：新 → 旧"
            onTriggered: app.setSortMode(0)
        }
        Dtk.MenuItem {
            text: (app.sortMode === 1 ? "✓  " : "     ") + "日期：旧 → 新"
            onTriggered: app.setSortMode(1)
        }
        Dtk.MenuItem {
            text: (app.sortMode === 2 ? "✓  " : "     ") + "按发件人排序"
            onTriggered: app.setSortMode(2)
        }
        Dtk.MenuItem {
            text: (app.sortMode === 3 ? "✓  " : "     ") + "按主题排序"
            onTriggered: app.setSortMode(3)
        }

        function showAt(item) {
            const p = item.mapToItem(root, 0, item.height + 6)
            x = p.x
            y = p.y
            open()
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
