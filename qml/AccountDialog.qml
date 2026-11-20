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

    function securityIndex(value) {
        if (value === "starttls")
            return 1
        if (value === "none")
            return 2
        return 0
    }

    function securityValue(index) {
        if (index === 1)
            return "starttls"
        if (index === 2)
            return "none"
        return "ssl"
    }

    function openNew() {
        editingId = ""
        nameField.text = ""
        emailField.text = ""
        imapHost.text = ""
        imapPort.text = "993"
        imapSecurity.currentIndex = 0
        smtpHost.text = ""
        smtpPort.text = "465"
        smtpSecurity.currentIndex = 0
        username.text = ""
        password.text = ""
        mailEnabled.checked = true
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
        imapHost.text = account.imapHost || ""
        imapPort.text = account.imapPort ? String(account.imapPort) : "993"
        imapSecurity.currentIndex = securityIndex(account.imapSecurity)
        smtpHost.text = account.smtpHost || ""
        smtpPort.text = account.smtpPort ? String(account.smtpPort) : "465"
        smtpSecurity.currentIndex = securityIndex(account.smtpSecurity)
        username.text = account.username || ""
        password.text = ""
        mailEnabled.checked = account.mailSyncEnabled === true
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

    function collectFields() {
        const url = syncUrlField.text.trim()
        const fields = {
            "name": nameField.text.trim(),
            "email": emailField.text.trim(),
            "color": selectedColor,
            "syncUrl": url,
            "syncUser": syncUserField.text.trim(),
            "syncEnabled": url.length > 0
        }
        if (syncPasswordField.text.length > 0 || editingId.length === 0)
            fields["syncPassword"] = syncPasswordField.text

        const imap = imapHost.text.trim()
        const smtp = smtpHost.text.trim()
        fields["imapHost"] = imap
        fields["imapPort"] = parseInt(imapPort.text) || 993
        fields["imapSecurity"] = securityValue(imapSecurity.currentIndex)
        fields["imapFolder"] = "INBOX"
        fields["smtpHost"] = smtp
        fields["smtpPort"] = parseInt(smtpPort.text) || (smtpSecurity.currentIndex === 1 ? 587 : 465)
        fields["smtpSecurity"] = securityValue(smtpSecurity.currentIndex)
        fields["username"] = username.text.trim()
        fields["mailSyncEnabled"] = mailEnabled.checked && imap.length > 0
        if (password.text.length > 0)
            fields["password"] = password.text
        return fields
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
        if (mailEnabled.checked) {
            if (imapHost.text.trim().length === 0) {
                errorText.text = "启用收发需要填写 IMAP 服务器"
                return
            }
            if (username.text.trim().length === 0) {
                errorText.text = "启用收发需要填写用户名"
                return
            }
        }
        const fields = collectFields()

        if (editingId.length > 0) {
            if (app.updateAccount(editingId, fields)) {
                if (fields["mailSyncEnabled"])
                    app.syncMailAccount(editingId)
                close()
            }
            return
        }
        const id = app.createAccount(nameField.text, emailField.text, selectedColor)
        if (id.length > 0) {
            app.updateAccount(id, fields)
            if (fields["mailSyncEnabled"])
                app.syncMailAccount(id)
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
        width: 600
        // 窗口较矮时卡片跟着收缩，表单区可以滚动。
        height: Math.min(720, parent.height - 44)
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
            text: "填写邮箱地址与服务器信息，保存后即可收发"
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
            Accessible.role: Accessible.Button
            Accessible.name: "关闭"
            Accessible.onPressAction: root.close()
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

        Flickable {
            x: 30
            y: 96
            width: parent.width - 60
            height: parent.height - 96 - 88
            contentHeight: form.height
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
                width: 6
                contentItem: Rectangle {
                    implicitWidth: 6
                    radius: 3
                    color: "#D5DBE5"
                    opacity: 0.6
                }
            }

            Column {
                id: form
                width: parent.width
                spacing: 12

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
                    placeholderText: "邮箱地址，如 me@example.com"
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
                    text: "邮件服务器"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                Row {
                    width: parent.width
                    spacing: 8

                    TextField {
                        id: imapHost
                        width: parent.width - 74 - 110 - 16
                        height: 42
                        padding: 12
                        placeholderText: "IMAP 服务器"
                        placeholderTextColor: "#9AA4B3"
                        color: root.theme.text
                        font.family: root.theme.fontFamily
                        font.pixelSize: 13
                        background: Rectangle {
                            radius: 9
                            color: "#F4F7FC"
                            border.width: 1
                            border.color: imapHost.activeFocus ? root.theme.brand : "#E4EAF3"
                        }
                    }

                    TextField {
                        id: imapPort
                        width: 74
                        height: 42
                        padding: 8
                        horizontalAlignment: TextInput.AlignHCenter
                        placeholderText: "993"
                        placeholderTextColor: "#9AA4B3"
                        color: root.theme.text
                        font.family: root.theme.fontFamily
                        font.pixelSize: 13
                        inputMethodHints: Qt.ImhDigitsOnly
                        background: Rectangle {
                            radius: 9
                            color: "#F4F7FC"
                            border.width: 1
                            border.color: imapPort.activeFocus ? root.theme.brand : "#E4EAF3"
                        }
                    }

                    ComboBox {
                        id: imapSecurity
                        width: 110
                        height: 42
                        model: ["SSL/TLS", "STARTTLS", "无加密"]
                        font.family: root.theme.fontFamily
                        font.pixelSize: 12
                        background: Rectangle {
                            radius: 9
                            color: "#F4F7FC"
                            border.width: 1
                            border.color: "#E4EAF3"
                        }
                        contentItem: Text {
                            leftPadding: 10
                            rightPadding: 20
                            text: imapSecurity.displayText
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                        }
                        indicator: Icon {
                            x: imapSecurity.width - 18
                            y: (imapSecurity.height - height) / 2
                            name: "chevron-down"
                            size: 11
                            color: root.theme.textMuted
                            strokeWidth: 1.8
                        }
                    }
                }

                Row {
                    width: parent.width
                    spacing: 8

                    TextField {
                        id: smtpHost
                        width: parent.width - 74 - 110 - 16
                        height: 42
                        padding: 12
                        placeholderText: "SMTP 服务器"
                        placeholderTextColor: "#9AA4B3"
                        color: root.theme.text
                        font.family: root.theme.fontFamily
                        font.pixelSize: 13
                        background: Rectangle {
                            radius: 9
                            color: "#F4F7FC"
                            border.width: 1
                            border.color: smtpHost.activeFocus ? root.theme.brand : "#E4EAF3"
                        }
                    }

                    TextField {
                        id: smtpPort
                        width: 74
                        height: 42
                        padding: 8
                        horizontalAlignment: TextInput.AlignHCenter
                        placeholderText: "465"
                        placeholderTextColor: "#9AA4B3"
                        color: root.theme.text
                        font.family: root.theme.fontFamily
                        font.pixelSize: 13
                        inputMethodHints: Qt.ImhDigitsOnly
                        background: Rectangle {
                            radius: 9
                            color: "#F4F7FC"
                            border.width: 1
                            border.color: smtpPort.activeFocus ? root.theme.brand : "#E4EAF3"
                        }
                    }

                    ComboBox {
                        id: smtpSecurity
                        width: 110
                        height: 42
                        model: ["SSL/TLS", "STARTTLS", "无加密"]
                        font.family: root.theme.fontFamily
                        font.pixelSize: 12
                        background: Rectangle {
                            radius: 9
                            color: "#F4F7FC"
                            border.width: 1
                            border.color: "#E4EAF3"
                        }
                        contentItem: Text {
                            leftPadding: 10
                            rightPadding: 20
                            text: smtpSecurity.displayText
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                        }
                        indicator: Icon {
                            x: smtpSecurity.width - 18
                            y: (smtpSecurity.height - height) / 2
                            name: "chevron-down"
                            size: 11
                            color: root.theme.textMuted
                            strokeWidth: 1.8
                        }
                    }
                }

                Row {
                    width: parent.width
                    spacing: 8

                    TextField {
                        id: username
                        width: (parent.width - 8) / 2
                        height: 42
                        padding: 12
                        placeholderText: "用户名 / 完整邮箱"
                        placeholderTextColor: "#9AA4B3"
                        color: root.theme.text
                        font.family: root.theme.fontFamily
                        font.pixelSize: 13
                        background: Rectangle {
                            radius: 9
                            color: "#F4F7FC"
                            border.width: 1
                            border.color: username.activeFocus ? root.theme.brand : "#E4EAF3"
                        }
                    }

                    TextField {
                        id: password
                        width: (parent.width - 8) / 2
                        height: 42
                        padding: 12
                        echoMode: TextInput.Password
                        placeholderText: "密码 / 应用令牌（编辑时留空不变）"
                        placeholderTextColor: "#9AA4B3"
                        color: root.theme.text
                        font.family: root.theme.fontFamily
                        font.pixelSize: 12
                        background: Rectangle {
                            radius: 9
                            color: "#F4F7FC"
                            border.width: 1
                            border.color: password.activeFocus ? root.theme.brand : "#E4EAF3"
                        }
                    }
                }

                Row {
                    width: parent.width
                    spacing: 10

                    AppSwitch {
                        id: mailEnabled
                        theme: root.theme
                        accessibleName: "启用 IMAP 收信与 SMTP 发信"
                        anchors.verticalCenter: parent.verticalCenter
                        checked: true
                    }

                    Text {
                        width: parent.width - 60
                        anchors.verticalCenter: parent.verticalCenter
                        text: "启用 IMAP 收信与 SMTP 发信"
                        color: root.theme.textSecondary
                        font.family: root.theme.fontFamily
                        font.pixelSize: 12
                        wrapMode: Text.WordWrap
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
                        placeholderText: "CalDAV 密码 / 令牌"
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
                    Accessible.role: Accessible.Button
                    Accessible.name: "取消"
                    Accessible.onPressAction: root.close()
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
                width: 108
                height: 40
                radius: 9
                color: saveMouse.containsMouse ? root.theme.brandHover : root.theme.brand

                Text {
                    anchors.centerIn: parent
                    text: root.editingId.length > 0 ? "保存" : "添加账户"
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
