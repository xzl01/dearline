import QtQuick
import QtQuick.Controls
import org.deepin.dtk 1.0 as Dtk

Item {
    id: root

    property var theme
    property bool shown: false
    property string accountId: ""
    property string accountEmail: ""
    property string accountName: ""
    property bool testing: false
    property bool statusOk: false
    property string statusText: ""

    visible: shown
    z: 233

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

    function openAccount(account) {
        accountId = account.id
        accountName = account.name
        accountEmail = account.email
        imapHost.text = account.imapHost || ""
        imapPort.text = account.imapPort ? String(account.imapPort) : "993"
        imapSecurity.currentIndex = securityIndex(account.imapSecurity)
        imapFolder.text = account.imapFolder || "INBOX"
        smtpHost.text = account.smtpHost || ""
        smtpPort.text = account.smtpPort ? String(account.smtpPort) : "465"
        smtpSecurity.currentIndex = securityIndex(account.smtpSecurity)
        username.text = account.username || ""
        password.text = ""
        enabledSwitch.checked = account.mailSyncEnabled
        errorText.text = ""
        statusText = ""
        testing = false
        shown = true
        imapHost.forceActiveFocus()
    }

    function close() {
        shown = false
    }

    function currentFields() {
        const fields = {
            "imapHost": imapHost.text.trim(),
            "imapPort": parseInt(imapPort.text) || 993,
            "imapSecurity": securityValue(imapSecurity.currentIndex),
            "imapFolder": imapFolder.text.trim().length > 0 ? imapFolder.text.trim() : "INBOX",
            "smtpHost": smtpHost.text.trim(),
            "smtpPort": parseInt(smtpPort.text) || (smtpSecurity.currentIndex === 1 ? 587 : 465),
            "smtpSecurity": securityValue(smtpSecurity.currentIndex),
            "username": username.text.trim(),
            "mailSyncEnabled": enabledSwitch.checked
        }
        if (password.text.length > 0)
            fields["password"] = password.text
        return fields
    }

    // 只做连通性验证：连服务器、握手、认证，不发送也不拉取邮件。
    function testConnection() {
        statusText = ""
        errorText.text = ""
        if (imapHost.text.trim().length === 0 && smtpHost.text.trim().length === 0) {
            statusOk = false
            statusText = "请先填写服务器"
            return
        }
        testing = true
        const fields = currentFields()
        fields["id"] = accountId
        app.testMailSettings(fields)
    }

    Connections {
        target: app
        function onMailTestFinished(ok, message) {
            root.testing = false
            root.statusOk = ok
            root.statusText = message
        }
    }

    function save() {
        if (imapHost.text.trim().length === 0) {
            errorText.text = "IMAP 服务器不能为空"
            return
        }
        if (username.text.trim().length === 0) {
            errorText.text = "用户名不能为空"
            return
        }
        const fields = currentFields()
        if (app.updateAccount(accountId, fields)) {
            if (enabledSwitch.checked)
                app.syncMailAccount(accountId)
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
        blur: 28
        offsetY: 10
        color: "#5A000000"
    }

    Rectangle {
        id: card
        width: 640
        height: 620
        anchors.centerIn: parent
        radius: 16
        color: "white"

        MouseArea { anchors.fill: parent }

        Text {
            x: 30
            y: 24
            text: "邮件账户"
            color: root.theme.text
            font.family: root.theme.fontFamily
            font.pixelSize: 21
            font.weight: Font.DemiBold
        }

        Text {
            x: 30
            y: 56
            text: root.accountName + " · " + root.accountEmail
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
            y: 88
            width: parent.width - 60
            height: parent.height - 174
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
                spacing: 10

                Text {
                    text: "IMAP 收信"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                Row {
                    width: parent.width
                    spacing: 8

                    Rectangle {
                        width: parent.width - 202
                        height: 40
                        radius: 8
                        color: "#F4F7FC"
                        border.width: 1
                        border.color: imapHost.activeFocus ? root.theme.brand : "#E4EAF3"

                        TextField {
                            id: imapHost
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            padding: 0
                            background: null
                            placeholderText: "imap.example.com"
                            placeholderTextColor: "#9AA4B3"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 13
                            verticalAlignment: TextInput.AlignVCenter
                        }
                    }

                    Rectangle {
                        width: 76
                        height: 40
                        radius: 8
                        color: "#F4F7FC"
                        border.width: 1
                        border.color: imapPort.activeFocus ? root.theme.brand : "#E4EAF3"

                        TextField {
                            id: imapPort
                            anchors.fill: parent
                            horizontalAlignment: TextInput.AlignHCenter
                            padding: 0
                            background: null
                            placeholderText: "993"
                            placeholderTextColor: "#9AA4B3"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 13
                            verticalAlignment: TextInput.AlignVCenter
                            inputMethodHints: Qt.ImhDigitsOnly
                        }
                    }

                    ComboBox {
                        id: imapSecurity
                        width: 110
                        height: 40
                        model: ["SSL/TLS", "STARTTLS", "无加密"]
                        font.family: root.theme.fontFamily
                        font.pixelSize: 12
                        background: Rectangle {
                            radius: 8
                            color: "#F4F7FC"
                            border.width: 1
                            border.color: "#E4EAF3"
                        }
                        contentItem: Text {
                            leftPadding: 10
                            rightPadding: 18
                            text: imapSecurity.displayText
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                        }
                        indicator: Icon {
                            x: imapSecurity.width - 20
                            y: (imapSecurity.height - height) / 2
                            name: "chevron-down"
                            size: 12
                            color: root.theme.textMuted
                            strokeWidth: 1.8
                        }
                    }
                }

                Row {
                    width: parent.width
                    spacing: 8

                    Rectangle {
                        width: parent.width - 202
                        height: 40
                        radius: 8
                        color: "#F4F7FC"
                        border.width: 1
                        border.color: username.activeFocus ? root.theme.brand : "#E4EAF3"

                        TextField {
                            id: username
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            padding: 0
                            background: null
                            placeholderText: "用户名 / 邮箱"
                            placeholderTextColor: "#9AA4B3"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 13
                            verticalAlignment: TextInput.AlignVCenter
                        }
                    }

                    Rectangle {
                        width: 182
                        height: 40
                        radius: 8
                        color: "#F4F7FC"
                        border.width: 1
                        border.color: password.activeFocus ? root.theme.brand : "#E4EAF3"

                        TextField {
                            id: password
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            padding: 0
                            background: null
                            echoMode: TextInput.Password
                            placeholderText: "密码 / 应用令牌（留空不变）"
                            placeholderTextColor: "#9AA4B3"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                            verticalAlignment: TextInput.AlignVCenter
                        }
                    }
                }

                Row {
                    width: parent.width
                    spacing: 8

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "收件箱"
                        color: root.theme.textSecondary
                        font.family: root.theme.fontFamily
                        font.pixelSize: 12
                    }

                    Rectangle {
                        width: 180
                        height: 36
                        radius: 8
                        color: "#F4F7FC"
                        border.width: 1
                        border.color: "#E4EAF3"

                        TextField {
                            id: imapFolder
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            padding: 0
                            background: null
                            placeholderText: "INBOX"
                            placeholderTextColor: "#9AA4B3"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                            verticalAlignment: TextInput.AlignVCenter
                        }
                    }

                    Dtk.Switch {
                        id: enabledSwitch
                        anchors.verticalCenter: parent.verticalCenter
                        checked: true
                        palette.highlight: root.theme.brand
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "启用收信"
                        color: root.theme.textSecondary
                        font.family: root.theme.fontFamily
                        font.pixelSize: 12
                    }
                }

                Item { width: 1; height: 4 }

                Text {
                    text: "SMTP 发信"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                Row {
                    width: parent.width
                    spacing: 8

                    Rectangle {
                        width: parent.width - 202
                        height: 40
                        radius: 8
                        color: "#F4F7FC"
                        border.width: 1
                        border.color: smtpHost.activeFocus ? root.theme.brand : "#E4EAF3"

                        TextField {
                            id: smtpHost
                            anchors.fill: parent
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            padding: 0
                            background: null
                            placeholderText: "smtp.example.com"
                            placeholderTextColor: "#9AA4B3"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 13
                            verticalAlignment: TextInput.AlignVCenter
                        }
                    }

                    Rectangle {
                        width: 76
                        height: 40
                        radius: 8
                        color: "#F4F7FC"
                        border.width: 1
                        border.color: smtpPort.activeFocus ? root.theme.brand : "#E4EAF3"

                        TextField {
                            id: smtpPort
                            anchors.fill: parent
                            horizontalAlignment: TextInput.AlignHCenter
                            padding: 0
                            background: null
                            placeholderText: "465"
                            placeholderTextColor: "#9AA4B3"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 13
                            verticalAlignment: TextInput.AlignVCenter
                            inputMethodHints: Qt.ImhDigitsOnly
                        }
                    }

                    ComboBox {
                        id: smtpSecurity
                        width: 110
                        height: 40
                        model: ["SSL/TLS", "STARTTLS", "无加密"]
                        font.family: root.theme.fontFamily
                        font.pixelSize: 12
                        background: Rectangle {
                            radius: 8
                            color: "#F4F7FC"
                            border.width: 1
                            border.color: "#E4EAF3"
                        }
                        contentItem: Text {
                            leftPadding: 10
                            rightPadding: 18
                            text: smtpSecurity.displayText
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                            verticalAlignment: Text.AlignVCenter
                            elide: Text.ElideRight
                        }
                        indicator: Icon {
                            x: smtpSecurity.width - 20
                            y: (smtpSecurity.height - height) / 2
                            name: "chevron-down"
                            size: 12
                            color: root.theme.textMuted
                            strokeWidth: 1.8
                        }
                    }
                }

                Text {
                    width: parent.width
                    text: "密码不会显示；留空表示保留当前密码。真实邮箱通常需要应用专用密码。"
                    color: root.theme.textMuted
                    font.family: root.theme.fontFamily
                    font.pixelSize: 11
                    wrapMode: Text.WordWrap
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
            anchors.left: parent.left
            anchors.leftMargin: 28
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 24
            spacing: 12

            Rectangle {
                width: 104
                height: 40
                radius: 9
                color: testMouse.containsMouse && !root.testing ? "#F6F8FC" : "#FFFFFF"
                border.width: 1
                border.color: "#E4E8EF"

                Text {
                    anchors.centerIn: parent
                    text: root.testing ? "测试中…" : "测试连接"
                    color: root.testing ? root.theme.textMuted : root.theme.brand
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13
                }

                MouseArea {
                    id: testMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.testConnection()
                }
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: 240
                text: root.statusText
                color: root.statusOk ? "#0F766E" : "#D92D20"
                font.family: root.theme.fontFamily
                font.pixelSize: 12
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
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
                width: 96
                height: 40
                radius: 9
                color: saveMouse.containsMouse ? root.theme.brandHover : root.theme.brand

                Text {
                    anchors.centerIn: parent
                    text: "保存"
                    Accessible.role: Accessible.Button
                    Accessible.name: "保存"
                    Accessible.onPressAction: root.save()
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
