import QtQuick
import QtQuick.Controls

Item {
    id: root

    property var theme
    property bool shown: false
    property string editingId: ""
    property string selectedColor: "#1552E8"

    visible: shown
    z: 232

    function openNew() {
        editingId = ""
        nameField.text = ""
        emailField.text = ""
        syncUrlField.text = ""
        syncUserField.text = ""
        syncPasswordField.text = ""
        selectedColor = "#1552E8"
        errorText.text = ""
        shown = true
        nameField.forceActiveFocus()
    }

    function openAccount(account) {
        editingId = account.id
        nameField.text = account.name
        emailField.text = account.email
        syncUrlField.text = account.syncUrl || ""
        syncUserField.text = account.syncUser || ""
        syncPasswordField.text = ""
        selectedColor = account.color || "#1552E8"
        errorText.text = ""
        shown = true
        nameField.forceActiveFocus()
    }

    function close() {
        shown = false
    }

    function save() {
        if (nameField.text.trim().length === 0) {
            errorText.text = "账户名称不能为空"
            return
        }
        if (emailField.text.trim().length === 0) {
            errorText.text = "邮箱地址不能为空"
            return
        }
        const url = syncUrlField.text.trim()
        const fields = {
            "name": nameField.text,
            "email": emailField.text,
            "color": selectedColor,
            "syncUrl": url,
            "syncUser": syncUserField.text.trim(),
            "syncEnabled": url.length > 0
        }
        if (syncPasswordField.text.length > 0 || editingId.length === 0)
            fields["syncPassword"] = syncPasswordField.text

        if (editingId.length > 0) {
            if (app.updateAccount(editingId, fields))
                close()
            return
        }
        const id = app.createAccount(nameField.text, emailField.text, selectedColor)
        if (id.length > 0) {
            app.updateAccount(id, fields)
            close()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "#0B0F1750"

        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }
    }

    SoftShadow {
        target: card
        radius: 16
        blur: 26
        offsetY: 9
        color: "#5A000000"
    }

    Rectangle {
        id: card
        width: 520
        height: 620
        anchors.centerIn: parent
        radius: 16
        color: "white"

        MouseArea { anchors.fill: parent }

        Text {
            x: 30
            y: 24
            text: root.editingId.length > 0 ? "编辑邮箱账户" : "添加邮箱账户"
            color: root.theme.text
            font.family: root.theme.fontFamily
            font.pixelSize: 21
            font.weight: Font.DemiBold
        }

        Text {
            x: 30
            y: 58
            text: "本地账户；IMAP/SMTP 连接将在后续版本接入"
            color: root.theme.textMuted
            font.family: root.theme.fontFamily
            font.pixelSize: 12
        }

        Icon {
            anchors.right: parent.right
            anchors.rightMargin: 24
            anchors.top: parent.top
            anchors.topMargin: 24
            name: "x"
            size: 18
            color: closeMouse.containsMouse ? root.theme.text : root.theme.textMuted
            strokeWidth: 1.8

            MouseArea {
                id: closeMouse
                anchors.fill: parent
                anchors.margins: -8
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.close()
            }
        }

        Column {
            x: 30
            y: 96
            width: parent.width - 60
            spacing: 14

            TextField {
                id: nameField
                width: parent.width
                height: 46
                padding: 14
                placeholderText: "账户名称，如 工作室"
                placeholderTextColor: "#9AA4B3"
                color: root.theme.text
                font.family: root.theme.fontFamily
                font.pixelSize: 15
                background: Rectangle {
                    radius: 9
                    color: "#F4F7FC"
                    border.width: 1
                    border.color: nameField.activeFocus ? root.theme.brand : "#E4EAF3"
                }
            }

            TextField {
                id: emailField
                width: parent.width
                height: 46
                padding: 14
                placeholderText: "邮箱地址"
                placeholderTextColor: "#9AA4B3"
                color: root.theme.text
                font.family: root.theme.fontFamily
                font.pixelSize: 15
                background: Rectangle {
                    radius: 9
                    color: "#F4F7FC"
                    border.width: 1
                    border.color: emailField.activeFocus ? root.theme.brand : "#E4EAF3"
                }
            }

            Text {
                width: parent.width
                text: "CalDAV 待办同步（可选）"
                color: root.theme.textSecondary
                font.family: root.theme.fontFamily
                font.pixelSize: 12
            }

            TextField {
                id: syncUrlField
                width: parent.width
                height: 42
                padding: 12
                placeholderText: "日历集合地址，如 https://server/caldav/user/calendar/"
                placeholderTextColor: "#9AA4B3"
                color: root.theme.text
                font.family: root.theme.fontFamily
                font.pixelSize: 12
                background: Rectangle {
                    radius: 9
                    color: "#F4F7FC"
                    border.width: 1
                    border.color: syncUrlField.activeFocus ? root.theme.brand : "#E4EAF3"
                }
            }

            Row {
                width: parent.width
                spacing: 10

                TextField {
                    id: syncUserField
                    width: (parent.width - 10) / 2
                    height: 40
                    padding: 12
                    placeholderText: "CalDAV 用户名"
                    placeholderTextColor: "#9AA4B3"
                    color: root.theme.text
                    font.family: root.theme.fontFamily
                    font.pixelSize: 12
                    background: Rectangle {
                        radius: 9
                        color: "#F4F7FC"
                        border.width: 1
                        border.color: syncUserField.activeFocus ? root.theme.brand : "#E4EAF3"
                    }
                }

                TextField {
                    id: syncPasswordField
                    width: (parent.width - 10) / 2
                    height: 40
                    padding: 12
                    echoMode: TextInput.Password
                    placeholderText: "密码 / 应用令牌"
                    placeholderTextColor: "#9AA4B3"
                    color: root.theme.text
                    font.family: root.theme.fontFamily
                    font.pixelSize: 12
                    background: Rectangle {
                        radius: 9
                        color: "#F4F7FC"
                        border.width: 1
                        border.color: syncPasswordField.activeFocus ? root.theme.brand : "#E4EAF3"
                    }
                }
            }

            Row {
                spacing: 12

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "标识色"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13
                }

                Repeater {
                    model: ["#1552E8", "#0F766E", "#B45309", "#7C3AED", "#D92D20"]

                    Rectangle {
                        required property string modelData
                        width: 28
                        height: 28
                        radius: 14
                        color: modelData
                        border.width: root.selectedColor === modelData ? 3 : 0
                        border.color: "#FFFFFF"

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.selectedColor = modelData
                        }
                    }
                }
            }

            Text {
                id: errorText
                width: parent.width
                height: 18
                color: "#D92D20"
                font.family: root.theme.fontFamily
                font.pixelSize: 12
            }
        }

        Row {
            anchors.right: parent.right
            anchors.rightMargin: 28
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 24
            spacing: 10

            Rectangle {
                width: 88
                height: 40
                radius: 9
                color: cancelMouse.containsMouse ? "#F6F8FC" : "#FFFFFF"
                border.width: 1
                border.color: "#E4E8EF"

                Text {
                    anchors.centerIn: parent
                    text: "取消"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                }

                MouseArea {
                    id: cancelMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.close()
                }
            }

            Rectangle {
                width: 96
                height: 40
                radius: 9
                color: saveMouse.containsMouse ? root.theme.brandHover : root.theme.brand

                Text {
                    anchors.centerIn: parent
                    text: root.editingId.length > 0 ? "保存" : "添加"
                    color: "white"
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: saveMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.save()
                }
            }
        }
    }
}
