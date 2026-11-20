import QtQuick
import QtQuick.Controls

Rectangle {
    id: root
    objectName: "sidebar"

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

    // 账户菜单里显示「名称 · 上次收信/失败」，状态太长时 AppMenuItem 会省略。
    function accountMenuLabel(account) {
        if ((account.lastMailError || "").length > 0)
            return account.name + " · 收信失败"
        if ((account.lastMailSyncLabel || "").length > 0)
            return account.name + " · " + account.lastMailSyncLabel
        return account.name
    }

    width: 270
    color: theme.sidebarBg

    // 同一时刻只允许一行 hover；不依赖每个 MouseArea 是否恰好收到 exit。
    property string hoveredKey: ""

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
        objectName: "accountBox"
        x: 20
        y: 20
        width: 234
        height: 48
        radius: 12
        color: "#F7FAFF"
        borderWidth: 1
        borderColor: "#DEE7F5"

        Accessible.role: Accessible.Button
        Accessible.name: store.accountList.length > 0
                         ? ("当前账户 " + store.currentAccountName + "，打开账户菜单")
                         : "添加账户"
        Accessible.onPressAction: accountMenu.showAt(teamBox)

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
        preferredWidth: 240

        Repeater {
            model: store.accountList

            AppMenuItem {
                required property var modelData
                theme: root.theme
                menu: accountMenu
                // 每个账户后面带上一次收信的结果，失败时能直接看出来。
                text: root.accountMenuLabel(modelData)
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
            text: "立即收信（全部）"
            onTriggered: app.syncAllMailAccounts()
        }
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
        objectName: "composeButton"
        x: 20
        y: 85
        width: 234
        height: 62
        radius: 12
        color: "transparent"

        Accessible.role: Accessible.Button
        Accessible.name: "写邮件"
        Accessible.onPressAction: root.composeClicked()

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

    // 账号下拉、写邮件按钮固定在顶部；文件夹 / 标签在窗口较矮时可以滚动。
    Flickable {
        id: navScroll
        objectName: "navScroll"
        y: 154
        width: parent.width
        height: parent.height - y
        clip: true
        contentHeight: navColumn.implicitHeight + 14
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
            width: 4
            contentItem: Rectangle {
                implicitWidth: 4
                radius: 2
                color: "#C9D3E4"
                opacity: 0.7
            }
        }

        Column {
            id: navColumn
            width: parent.width

            SidebarRow {
                width: root.width
                theme: root.theme
                icon: "todo"
                label: "待办"
                badge: app.openTaskCount
                selected: app.todoVisible
                hovered: root.hoveredKey === "todo"
                onHoverEntered: root.hoveredKey = "todo"
                onHoverExited: {
                    if (root.hoveredKey === "todo")
                        root.hoveredKey = ""
                }
                onClicked: app.openTodo()
            }

            Item { width: 1; height: 5 }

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
                    readonly property string navKey: "folder/" + modelData.id
                    width: root.width
                    theme: root.theme
                    icon: modelData.icon
                    label: modelData.name
                    badge: modelData.badge
                    alert: modelData.id === "sent" && app.failedSends > 0
                    // 待办面板打开时侧栏只高亮「待办」，文件夹不再保持第二个高亮。
                    selected: !app.todoVisible && store.folder === modelData.id
                    hovered: root.hoveredKey === navKey
                    onHoverEntered: root.hoveredKey = navKey
                    onHoverExited: {
                        if (root.hoveredKey === navKey)
                            root.hoveredKey = ""
                    }
                    onClicked: app.setFolder(modelData.id)
                }
            }

            Item { width: 1; height: 10 }

            Rectangle {
                x: 20
                width: 234
                height: 1
                color: "#DDE5F2"
            }

            Item { width: 1; height: 26 }

            Text {
                x: 20
                text: "标签"
                color: theme.textMuted
                font.family: theme.fontFamily
                font.pixelSize: 14
            }

            Item { width: 1; height: 8 }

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
                    readonly property string navKey: "label/" + modelData.id
                    width: root.width
                    theme: root.theme
                    icon: modelData.icon
                    label: modelData.name
                    selected: !app.todoVisible && store.folder === modelData.id
                    hovered: root.hoveredKey === navKey
                    onHoverEntered: root.hoveredKey = navKey
                    onHoverExited: {
                        if (root.hoveredKey === navKey)
                            root.hoveredKey = ""
                    }
                    trailingChevron: true
                    onClicked: app.setFolder(modelData.id)
                }
            }
        }
    }
}

