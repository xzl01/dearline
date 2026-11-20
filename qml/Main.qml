import QtQuick
import QtQuick.Window
import QtQuick.Controls

Window {
    id: win

    width: 1750
    height: 899
    minimumWidth: 1180
    minimumHeight: 700
    visible: true
    title: "见信"
    color: theme.windowBg

    Theme { id: theme }

    readonly property bool typing: topBar.searchActive || app.composeVisible || app.settingsVisible
                                  || app.labelsVisible || app.sourceVisible || app.todoVisible

    Column {
        id: shell
        anchors.fill: parent

        TopBar {
            id: topBar
            width: parent.width
            height: theme.topBarHeight
            theme: theme
            onOpenSettings: app.openSettings()
        }

        Row {
            id: panes
            width: parent.width
            height: parent.height - theme.topBarHeight

            Sidebar {
                id: sidebar
                height: parent.height
                theme: theme
                onComposeClicked: app.openCompose("new")
                onAddAccountRequested: accountDialog.openNew()
                onMailSettingsRequested: function(account) { mailAccountDialog.openAccount(account) }
            }

            MailListPane {
                id: mailList
                visible: !app.todoVisible
                height: parent.height
                theme: theme
            }

            MailReader {
                id: reader
                visible: !app.todoVisible
                width: panes.width - theme.sidebarWidth - theme.listWidth
                height: parent.height
                theme: theme
            }

            TodoPane {
                id: todoPane
                visible: app.todoVisible
                width: panes.width - theme.sidebarWidth
                height: parent.height
                theme: theme
                onCreateRequested: todoDialog.openNew("", "", "")
                onEditRequested: function(task) { todoDialog.openTask(task) }
            }
        }
    }

    AgentPanel {
        objectName: "agentPanel"
        anchors.top: parent.top
        anchors.topMargin: theme.topBarHeight
        height: parent.height - theme.topBarHeight
        theme: theme
    }

    AssistantDialog {
        id: assistantDialog
        anchors.fill: parent
        theme: theme
    }

    ComposeDialog {
        id: composeDialog
        objectName: "composeDialog"
        anchors.fill: parent
        theme: theme
    }

    SettingsDialog {
        id: settings
        objectName: "settingsDialog"
        anchors.fill: parent
        theme: theme
        shown: app.settingsVisible
        onAddAccountRequested: accountDialog.openNew()
        onEditAccountRequested: function(account) { accountDialog.openAccount(account) }
        onMailSettingsRequested: function(account) { mailAccountDialog.openAccount(account) }
    }

    LabelDialog {
        objectName: "labelDialog"
        anchors.fill: parent
        theme: theme
    }

    SourceDialog {
        objectName: "sourceDialog"
        anchors.fill: parent
        theme: theme
    }

    TodoDialog {
        id: todoDialog
        objectName: "todoDialog"
        anchors.fill: parent
        theme: theme
    }

    AccountDialog {
        id: accountDialog
        objectName: "accountDialog"
        anchors.fill: parent
        theme: theme
    }

    MailAccountDialog {
        id: mailAccountDialog
        objectName: "mailAccountDialog"
        anchors.fill: parent
        theme: theme
    }

    ConfirmDialog {
        id: confirmDialog
        objectName: "confirmDialog"
        anchors.fill: parent
        theme: theme
    }

    // 空邮箱时的“添加邮箱账户”按钮、以及其它入口都走同一条路径。
    Connections {
        target: app
        function onAddAccountRequested() {
            accountDialog.openNew()
        }
    }

    Connections {
        target: app
        function onMailSettingsRequested(account) {
            mailAccountDialog.openAccount(account)
        }
    }

    Rectangle {
        id: agentChip
        visible: agentServer.clientCount > 0 && !app.agentPanelVisible
        anchors.right: parent.right
        anchors.rightMargin: 24
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 22
        width: 132
        height: 34
        radius: 10
        color: "#151A23"
        opacity: 0.94
        z: 90

        Rectangle {
            x: 14
            anchors.verticalCenter: parent.verticalCenter
            width: 7
            height: 7
            radius: 3.5
            color: "#35D07F"
        }
        Text {
            x: 28
            anchors.verticalCenter: parent.verticalCenter
            text: "Agent 在线"
            color: "#EDF1F8"
            font.family: theme.fontFamily
            font.pixelSize: 12
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: app.setAgentPanelVisible(true)
        }
    }

    Toast {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 30
        z: 300
        theme: theme
        text: app.toastText
        shown: app.toastVisible
        undoable: app.toastUndoable
        onUndoClicked: app.undo()
    }

    Shortcut {
        sequence: "Ctrl+K"
        onActivated: topBar.focusSearch()
    }
    Shortcut {
        // macOS 上 Ctrl 会映射成 ⌘：⌘R 立即收信（全部账户）。
        sequence: "Ctrl+R"
        enabled: !typing
        onActivated: app.syncAllMailAccounts()
    }
    Shortcut {
        // ⌘, / Ctrl+, 打开设置。
        sequence: "Ctrl+,"
        onActivated: app.openSettings()
    }
    Shortcut {
        // 平台标准撤销：macOS 是 ⌘Z，其它是 Ctrl+Z。
        // StandardKey 会展开成多个按键，用 sequences 一次性绑定，避免只绑到第一个。
        sequences: [StandardKey.Undo]
        enabled: !typing && app.canUndo
        onActivated: app.undo()
    }
    Shortcut {
        sequence: "Ctrl+Shift+A"
        onActivated: app.toggleAgentPanel()
    }
    Shortcut {
        sequence: "/"
        enabled: !typing
        onActivated: topBar.focusSearch()
    }
    Shortcut {
        sequence: "c"
        enabled: !typing
        onActivated: app.openCompose("new")
    }
    Shortcut {
        sequence: "j"
        enabled: !typing && app.hasSelection
        onActivated: app.selectRelative(1)
    }
    Shortcut {
        sequence: "k"
        enabled: !typing && app.hasSelection
        onActivated: app.selectRelative(-1)
    }
    Shortcut {
        sequence: "e"
        enabled: !typing && app.hasSelection
        onActivated: app.archiveSelected()
    }
    Shortcut {
        // 回收站/垃圾邮件里把当前邮件移回收件箱。
        sequence: "u"
        enabled: !typing && app.hasSelection
        onActivated: app.restoreSelected()
    }
    Shortcut {
        sequence: "Delete"
        enabled: !typing && app.hasSelection
        onActivated: app.trashSelected()
    }
    Shortcut {
        sequence: "s"
        enabled: !typing && app.hasSelection
        onActivated: app.toggleStarSelected()
    }
    Shortcut {
        sequence: "r"
        enabled: !typing && app.hasSelection
        onActivated: app.replySelected()
    }
    Shortcut {
        sequence: "a"
        enabled: !typing && app.hasSelection
        onActivated: app.replyAllSelected()
    }
    Shortcut {
        sequence: "t"
        enabled: !typing
        onActivated: app.setThreaded(!app.threaded)
    }
    Shortcut {
        sequence: "f"
        enabled: !typing && app.hasSelection
        onActivated: app.forwardSelected()
    }
    Shortcut {
        sequence: "Escape"
        enabled: !app.composeVisible
        onActivated: {
            if (topBar.searchActive) {
                app.setQuery("")
                win.contentItem.forceActiveFocus()
            } else if (app.labelsVisible) {
                app.closeLabels()
            } else if (app.sourceVisible) {
                app.closeSource()
            } else if (app.settingsVisible) {
                app.setSettingsVisible(false)
            } else if (app.agentPanelVisible) {
                app.setAgentPanelVisible(false)
            } else if (app.todoVisible) {
                app.closeTodo()
            }
        }
    }

    Component.onCompleted: {
        if (!app.hasSelection && store.model.count > 0)
            app.selectMail(store.model.idAt(0))
        if (startupState === "compose")
            app.openCompose("new")
        else if (startupState === "compose-warning") {
            app.openCompose("new")
            composeDialog.warningVisible = true
        }
        else if (startupState === "compose-attachment") {
            app.openCompose("new")
            app.addComposeAttachment("/tmp/spec.txt")
        }
        else if (startupState === "settings")
            app.openSettings()
        else if (startupState === "agent")
            app.setAgentPanelVisible(true)
        else if (startupState === "reply")
            app.openCompose("reply", app.selectedId)
        else if (startupState === "search")
            app.setQuery("设计")
        else if (startupState === "viewmenu")
            mailList.showViewMenu()
        else if (startupState === "moremenu")
            reader.showMoreMenu()
        else if (startupState === "todo")
            app.openTodo()
        else if (startupState === "todo-dialog") {
            app.openTodo()
            todoDialog.openNew("", "", "")
        }
        else if (startupState === "accounts")
            sidebar.showAccountMenu()
        else if (startupState === "account-dialog")
            accountDialog.openNew()
        else if (startupState === "mail-settings") {
            const list = store.accountList
            for (let i = 0; i < list.length; ++i) {
                if (list[i].current) {
                    mailAccountDialog.openAccount(list[i])
                    break
                }
            }
        }
        else if (startupState === "trash") {
            // 截图用：先移一封邮件进回收站，再打开回收站。
            if (store.model.count > 0) {
                app.selectMail(store.model.idAt(0))
                app.trashSelected()
            }
            app.setFolder("trash")
        }
        else if (startupState === "confirm-trash") {
            app.setFolder("trash")
            app.requestEmptyTrash()
        }
        else if (startupState === "todo-save") {
            app.openTodo()
            todoDialog.openNew("", "QML 保存测试", "来自 QML", "2026-11-25 15:30")
            todoDialog.save()
        }
        else if (startupState === "threaded")
            app.setThreaded(true)
        else if (startupState === "labels")
            app.openLabels()
        else if (startupState === "source")
            app.openSource()
        else if (startupState === "draft") {
            app.setFolder("drafts")
            if (store.model.count > 0)
                app.openDraft(store.model.idAt(0))
        }
    }
}
