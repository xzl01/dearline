import QtQuick
import QtQuick.Controls

Rectangle {
    id: root
    // 固定 objectName：--self-check 用它做 UI 回归检查。
    objectName: "topBar"

    property var theme
    property string searchText: ""
    readonly property bool searchActive: search.activeFocus
    signal openSettings()

    height: 70
    color: theme.topBar

    function focusSearch() {
        search.forceActiveFocus()
        search.selectAll()
    }

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: "#E9EDF6"
    }

    Rectangle {
        id: logoBox
        x: 24
        anchors.verticalCenter: parent.verticalCenter
        width: 46
        height: 46
        radius: 13
        color: theme.brand

        Icon {
            anchors.centerIn: parent
            name: "logo"
            size: 30
            color: "white"
            strokeWidth: 2.5
        }
    }

    Text {
        x: 84
        anchors.verticalCenter: parent.verticalCenter
        text: "见信"
        color: theme.text
        font.family: theme.fontFamily
        font.pixelSize: 30
        font.weight: Font.Bold
        font.letterSpacing: 1.5
    }

    SmoothRect {
        id: searchBox
        // 窄窗口时收缩，避免和右侧齿轮/头像重叠。
        width: Math.min(790, Math.max(320, parent.width - 640))
        height: 48
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.horizontalCenterOffset: 80
        anchors.verticalCenter: parent.verticalCenter
        radius: 12
        color: "#FCFDFF"
        borderWidth: 1
        borderColor: search.activeFocus ? theme.brand : theme.fieldBorder

        Icon {
            x: 18
            anchors.verticalCenter: parent.verticalCenter
            name: "search"
            size: 20
            color: search.activeFocus ? theme.brand : "#6B7383"
            strokeWidth: 1.8
        }

        TextField {
            id: search
            x: 50
            width: parent.width - 50 - 92
            anchors.verticalCenter: parent.verticalCenter
            height: parent.height
            padding: 0
            background: null
            placeholderText: "搜索邮件"
            placeholderTextColor: "#7B8494"
            color: theme.text
            selectionColor: theme.brand
            selectedTextColor: "white"
            font.family: theme.fontFamily
            font.pixelSize: 17
            verticalAlignment: TextInput.AlignVCenter
            onTextChanged: {
                if (app.query !== text)
                    app.setQuery(text)
            }
            onAccepted: focus = false

            Connections {
                target: app
                function onFilterStateChanged() {
                    if (search.text !== app.query)
                        search.text = app.query
                }
            }
        }

        Icon {
            visible: search.text.length > 0
            anchors.right: hint.left
            anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            name: "x"
            size: 15
            color: "#8A93A2"
            strokeWidth: 1.9

            MouseArea {
                anchors.fill: parent
                anchors.margins: -8
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    search.text = ""
                    app.setQuery("")
                    search.forceActiveFocus()
                }
            }
        }

        Text {
            id: hint
            anchors.right: parent.right
            anchors.rightMargin: 18
            anchors.verticalCenter: parent.verticalCenter
            text: "⌘ K"
            color: "#98A2B3"
            font.family: theme.fontFamily
            font.pixelSize: 13
        }
    }

    // 收信状态：同步中转圈，失败时给一个可点击的提示（点开当前账户的邮件设置）。
    Item {
        id: syncStatus
        anchors.right: gearButton.left
        anchors.rightMargin: 26
        anchors.verticalCenter: parent.verticalCenter
        width: syncContent.implicitWidth
        height: 24
        visible: app.mailSyncing || app.mailSyncError.length > 0

        Accessible.role: Accessible.Button
        Accessible.name: app.mailSyncing ? "正在收信" : "收信失败，打开邮件设置"
        Accessible.onPressAction: {
            if (!app.mailSyncing && app.mailSyncError.length > 0)
                app.requestMailSettings()
        }

        Row {
            id: syncContent
            anchors.centerIn: parent
            spacing: 8

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: app.mailSyncing
                name: "spinner"
                size: 16
                color: theme.brandText
                strokeWidth: 2
                RotationAnimation on rotation {
                    running: app.mailSyncing
                    loops: Animation.Infinite
                    from: 0
                    to: 360
                    duration: 900
                }
            }

            Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: !app.mailSyncing && app.mailSyncError.length > 0
                name: "alert"
                size: 16
                color: "#D92D20"
                strokeWidth: 1.8
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: app.mailSyncing ? "正在收信…" : "收信失败"
                color: app.mailSyncing ? theme.textSecondary : "#B42318"
                font.family: theme.fontFamily
                font.pixelSize: 13
                font.weight: Font.Medium
            }
        }

        MouseArea {
            anchors.fill: parent
            anchors.margins: -6
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                if (!app.mailSyncing && app.mailSyncError.length > 0)
                    app.requestMailSettings()
            }
        }
    }

    Item {
        id: gearButton
        anchors.right: avatarItem.left
        anchors.rightMargin: 40
        anchors.verticalCenter: parent.verticalCenter
        width: 32
        height: 32

        Accessible.role: Accessible.Button
        Accessible.name: "设置"
        Accessible.onPressAction: root.openSettings()

        Icon {
            anchors.centerIn: parent
            name: "settings"
            size: 21
            color: "#3C4350"
            strokeWidth: 1.6
        }

        MouseArea {
            anchors.fill: parent
            anchors.margins: -4
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.openSettings()
        }
    }

    Rectangle {
        id: avatarItem
        anchors.right: parent.right
        anchors.rightMargin: 22
        anchors.verticalCenter: parent.verticalCenter
        width: 38
        height: 38
        radius: 19
        color: theme.brand

        Accessible.role: Accessible.Button
        Accessible.name: "账户与设置"
        Accessible.onPressAction: root.openSettings()

        Text {
            anchors.centerIn: parent
            text: "我"
            color: "white"
            font.family: theme.fontFamily
            font.pixelSize: 15
            font.weight: Font.Medium
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: root.openSettings()
        }
    }
}
