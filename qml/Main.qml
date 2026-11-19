import QtQuick
import QtQuick.Window
import QtQuick.Controls

Window {
    id: win

    width: 1750
    height: 899
    minimumWidth: 1400
    minimumHeight: 760
    visible: true
    title: "见信"
    color: theme.windowBg

    Theme { id: theme }

    readonly property bool typing: topBar.searchActive || app.composeVisible || app.settingsVisible
                                  || app.labelsVisible || app.sourceVisible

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
                height: parent.height
                theme: theme
                onComposeClicked: app.openCompose("new")
                onTeamMenuClicked: app.showToast("当前账号：团队邮箱 me@dearline.app", false)
            }

            MailListPane {
                id: mailList
                height: parent.height
                theme: theme
            }

            MailReader {
                id: reader
                width: panes.width - theme.sidebarWidth - theme.listWidth
                height: parent.height
                theme: theme
            }
        }
    }

    AgentPanel {
        anchors.top: parent.top
        anchors.topMargin: theme.topBarHeight
        height: parent.height - theme.topBarHeight
        theme: theme
    }

    ComposeDialog {
        id: composeDialog
        anchors.fill: parent
        theme: theme
    }

    SettingsDialog {
        id: settings
        anchors.fill: parent
        theme: theme
        shown: app.settingsVisible
    }

    LabelDialog {
        anchors.fill: parent
        theme: theme
    }

    SourceDialog {
        anchors.fill: parent
        theme: theme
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
