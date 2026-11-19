import QtQuick
import org.deepin.dtk 1.0 as Dtk

Rectangle {
    id: root

    property var theme
    signal composeClicked()
    signal teamMenuClicked()
    signal addAccountRequested()
    signal mailSettingsRequested(var account)

    function showAccountMenu() {
        // 还没有账户时，点账户按钮直接进“添加账户”。
        if (store.accountList.length === 0) {
            root.addAccountRequested()
            return
        }
        accountMenu.showAt(teamBox)
    }

    width: 270
    color: theme.sidebarBg

    gradient: Gradient {
        GradientStop { position: 0.0; color: "#EDF3FE" }
        GradientStop { position: 0.55; color: "#EAF1FB" }
        GradientStop { position: 1.0; color: "#E8F0FA" }
    }

    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: "#E6ECF7"
    }

    SmoothRect {
        id: teamBox
        x: 20
        y: 20
        width: 234
        height: 48
        radius: 12
        color: "#F7FAFF"
        borderWidth: 1
        borderColor: "#DEE7F5"

        Icon {
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            name: "layers"
            size: 20
            color: "#2E3542"
            strokeWidth: 1.6
        }
        Text {
            x: 46
            anchors.verticalCenter: parent.verticalCenter
            text: store.accountList.length > 0 ? store.currentAccountName : "添加账户"
            color: theme.text
            font.family: theme.fontFamily
            font.pixelSize: 18
            font.weight: Font.Medium
        }
        Icon {
            anchors.right: parent.right
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            name: "chevron-down"
            size: 16
            color: "#4B5464"
            strokeWidth: 1.8
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: accountMenu.showAt(teamBox)
        }
    }

    AppMenu {
        id: accountMenu
        parent: root
        theme: root.theme
        preferredWidth: 220

        Repeater {
            model: store.accountList

            AppMenuItem {
                required property var modelData
                theme: root.theme
                menu: accountMenu
                text: modelData.name
                checkable: true
                checked: modelData.current === true
                onTriggered: app.setCurrentAccount(modelData.id)
            }
        }

        AppMenuSeparator { theme: root.theme }

        AppMenuItem {
            theme: root.theme
            menu: accountMenu
            text: "添加账户…"
            onTriggered: root.addAccountRequested()
        }

        AppMenuItem {
            theme: root.theme
            menu: accountMenu
            text: "邮件同步设置…"
            onTriggered: {
                const list = store.accountList
                for (let i = 0; i < list.length; ++i) {
                    if (list[i].current) {
                        root.mailSettingsRequested(list[i])
                        break
                    }
                }
            }
        }

        AppMenuItem {
            theme: root.theme
            menu: accountMenu
            text: "立即收信"
            onTriggered: {
                const list = store.accountList
                for (let i = 0; i < list.length; ++i) {
                    if (list[i].current) {
                        app.syncMailAccount(list[i].id)
                        break
                    }
                }
            }
        }
    }

    SidebarRow {
        y: 154
        width: root.width
        theme: root.theme
        icon: "todo"
        label: "待办"
        badge: app.openTaskCount
        selected: app.todoVisible
        onClicked: app.openTodo()
    }

    SoftShadow {
        target: composeButton
        radius: 12
        blur: 20
        offsetY: 8
        color: "#401550E8"
        fillColor: "#1A55E8"
    }

    Rectangle {
        id: composeButton
        x: 20
        y: 85
        width: 234
        height: 62
        radius: 12
        color: "transparent"

        Rectangle {
            anchors.fill: parent
            radius: 12
            antialiasing: true
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#2A63F2" }
                GradientStop { position: 1.0; color: "#114BDD" }
            }
        }

        Row {
            anchors.centerIn: parent
            spacing: 12
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: "pencil"
                size: 21
                color: "white"
                strokeWidth: 1.7
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "写邮件"
                color: "white"
                font.family: theme.fontFamily
                font.pixelSize: 19
                font.weight: Font.Medium
            }
        }

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.composeClicked()
        }
    }

    Column {
        id: folderColumn
        y: 212
        width: parent.width

        Repeater {
            model: {
                const out = []
                for (let i = 0; i < store.folders.length; ++i) {
                    const f = store.folders[i]
                    if (f.kind === "folder")
                        out.push(f)
                }
                return out
            }

            delegate: SidebarRow {
                required property var modelData
                width: root.width
                theme: root.theme
                icon: modelData.icon
                label: modelData.name
                badge: modelData.badge
                alert: modelData.id === "sent" && app.failedSends > 0
                selected: store.folder === modelData.id
                onClicked: app.setFolder(modelData.id)
            }
        }
    }

    Rectangle {
        id: folderDivider
        x: 20
        y: folderColumn.y + folderColumn.height + 10
        width: 234
        height: 1
        color: "#DDE5F2"
    }

    Text {
        x: 20
        y: folderDivider.y + 27
        text: "标签"
        color: theme.textMuted
        font.family: theme.fontFamily
        font.pixelSize: 14
    }

    Column {
        id: labelColumn
        y: folderDivider.y + 51
        width: parent.width

        Repeater {
            model: {
                const out = []
                for (let i = 0; i < store.folders.length; ++i) {
                    const f = store.folders[i]
                    if (f.kind === "label")
                        out.push(f)
                }
                return out
            }

            delegate: SidebarRow {
                required property var modelData
                width: root.width
                theme: root.theme
                icon: modelData.icon
                label: modelData.name
                selected: store.folder === modelData.id
                trailingChevron: true
                onClicked: app.setFolder(modelData.id)
            }
        }
    }
}
