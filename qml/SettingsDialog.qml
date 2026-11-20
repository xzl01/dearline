import QtQuick
import QtQuick.Controls

Item {
    id: root

    property var theme
    property bool shown: false
    signal addAccountRequested()
    signal editAccountRequested(var account)
    signal mailSettingsRequested(var account)
    visible: shown
    z: 210

    onShownChanged: {
        if (shown)
            signatureArea.text = app.signature
    }

    function copy(text, message) {
        app.copyToClipboard(text)
        app.showToast(message, false)
    }

    Rectangle {
        anchors.fill: parent
        color: "#0B0F1750"
        MouseArea { anchors.fill: parent }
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
        width: 700
        // 窗口较矮时卡片跟着收缩，内部列表本来就可以滚动。
        height: Math.min(800, parent.height - 44)
        anchors.centerIn: parent
        radius: 16
        color: "#FFFFFF"

        Text {
            x: 32
            y: 26
            text: "设置"
            color: root.theme.text
            font.family: root.theme.fontFamily
            font.pixelSize: 20
            font.weight: Font.Bold
        }

        Item {
            anchors.right: parent.right
            anchors.rightMargin: 22
            y: 20
            width: 34
            height: 34

            Icon {
                anchors.centerIn: parent
                name: "x"
                Accessible.role: Accessible.Button
                Accessible.name: "关闭"
                Accessible.onPressAction: app.setSettingsVisible(false)
                size: 17
                color: "#6B7383"
                strokeWidth: 1.8
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: app.setSettingsVisible(false)
            }
        }

        Rectangle {
            anchors.top: parent.top
            anchors.topMargin: 70
            width: parent.width
            height: 1
            color: "#EFF1F5"
        }

        Flickable {
            anchors.top: parent.top
            anchors.topMargin: 84
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 48
            anchors.leftMargin: 32
            // 右侧留 12px 给滚动条，正文宽度再扣 20px，避免开关被滚动条压住。
            anchors.rightMargin: 12
            clip: true
            contentHeight: body.height + 24
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                policy: ScrollBar.AsNeeded
                width: 6
                contentItem: Rectangle {
                    implicitWidth: 6
                    radius: 3
                    color: "#D5DBE5"
                    opacity: parent.pressed ? 0.9 : 0.6
                }
            }

            Column {
                id: body
                width: parent.width - 20
                spacing: 0

                Item {
                    width: parent.width
                    height: 26

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "账号"
                        color: root.theme.textSecondary
                        font.family: root.theme.fontFamily
                        font.pixelSize: 13
                        font.weight: Font.Medium
                    }

                    Text {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: "+ 添加账户"
                        color: root.theme.brand
                        font.family: root.theme.fontFamily
                        font.pixelSize: 13

                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -8
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.addAccountRequested()
                        }
                    }
                }

                Repeater {
                    model: app.accounts

                    Item {
                        required property var modelData
                        readonly property bool showSyncState: modelData.mailSyncEnabled === true
                        width: parent.width
                        height: showSyncState ? 78 : 64

                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.editAccountRequested(modelData)
                        }

                        Avatar {
                            y: 9
                            theme: root.theme
                            text: modelData.name.length > 0 ? modelData.name.substring(0, 1) : "账"
                            diameter: 44
                        }

                        Text {
                            x: 58
                            y: 10
                            text: modelData.name
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 15
                            font.weight: Font.Medium
                        }

                        Text {
                            x: 58
                            y: 33
                            text: modelData.email
                            color: root.theme.textMuted
                            font.family: root.theme.fontFamily
                            font.pixelSize: 13
                        }

                        Text {
                            x: 58
                            y: 50
                            // 配置了收信的账户才显示上次结果；失败时给出原因
                            visible: modelData.mailSyncEnabled === true
                                     && ((modelData.lastMailSyncLabel || "").length > 0
                                         || (modelData.lastMailError || "").length > 0)
                            width: parent.width - 240
                            text: {
                                if ((modelData.lastMailError || "").length > 0)
                                    return "上次收信失败：" + modelData.lastMailError
                                return "上次收信 " + modelData.lastMailSyncLabel + " 成功"
                            }
                            color: (modelData.lastMailError || "").length > 0 ? "#D92D20" : root.theme.textMuted
                            font.family: root.theme.fontFamily
                            font.pixelSize: 11
                            elide: Text.ElideRight
                        }

                        Text {
                            anchors.right: deleteAccountButton.left
                            anchors.rightMargin: 100
                            anchors.verticalCenter: parent.verticalCenter
                            text: "邮件"
                            color: mailSettingsMouse.containsMouse ? root.theme.brandHover : root.theme.brand
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12

                            MouseArea {
                                id: mailSettingsMouse
                                anchors.fill: parent
                                anchors.margins: -6
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.mailSettingsRequested(modelData)
                            }
                        }

                        Text {
                            visible: modelData.syncEnabled
                            anchors.right: deleteAccountButton.left
                            anchors.rightMargin: 52
                            anchors.verticalCenter: parent.verticalCenter
                            text: app.syncing ? "同步中…" : "同步"
                            color: syncAccountMouse.containsMouse ? root.theme.brandHover : root.theme.brand
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12

                            MouseArea {
                                id: syncAccountMouse
                                anchors.fill: parent
                                anchors.margins: -6
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: app.syncAccount(modelData.id)
                            }
                        }

                        Text {
                            visible: modelData.current
                            anchors.right: deleteAccountButton.left
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: "当前"
                            color: root.theme.brand
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                        }

                        Item {
                            id: deleteAccountButton
                            visible: app.accounts.length > 1
                            anchors.right: parent.right
                            anchors.rightMargin: 4
                            anchors.verticalCenter: parent.verticalCenter
                            width: 28
                            height: 28

                            Icon {
                                anchors.centerIn: parent
                                name: "trash"
                                size: 14
                                color: deleteAccountMouse.containsMouse ? "#D92D20" : "#B4BCC9"
                                strokeWidth: 1.7
                            }

                            MouseArea {
                                id: deleteAccountMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: app.deleteAccount(modelData.id)
                            }
                        }
                    }
                }

                Rectangle {
                    width: parent.width
                    height: 1
                    color: "#F0F2F6"
                }

                Item {
                    width: parent.width
                    height: 56

                    Text {
                        y: 18
                        text: "存储空间"
                        color: root.theme.textSecondary
                        font.family: root.theme.fontFamily
                        font.pixelSize: 13
                    }

                    Text {
                        x: 92
                        y: 16
                        // 绑定 settingsVisible，每次打开设置都重新统计一次实际占用。
                        text: app.settingsVisible ? store.dataSizeLabel() : ""
                        color: root.theme.text
                        font.family: root.theme.fontFamily
                        font.pixelSize: 15
                        font.weight: Font.Medium
                    }

                    Text {
                        x: 92
                        y: 38
                        text: "邮件、待办与账户都存在本机 SQLite（mail.db）"
                        color: root.theme.textMuted
                        font.family: root.theme.fontFamily
                        font.pixelSize: 11
                    }
                }

                Item { width: 1; height: 22 }

                Text {
                    text: "视图"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }

                Item {
                    width: parent.width
                    height: 52

                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3

                        Text {
                            text: "按会话分组"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 14
                        }

                        Text {
                            text: "同一主题的邮件合并为会话，阅读器内可切换"
                            color: root.theme.textMuted
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                        }
                    }

                    AppSwitch {
                        id: threadSwitch
                        theme: root.theme
                        accessibleName: "按会话分组"
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        checked: app.threaded
                        onCheckedChanged: {
                            if (checked !== app.threaded)
                                app.setThreaded(checked)
                        }
                    }

                    Connections {
                        target: app
                        function onViewStateChanged() {
                            threadSwitch.checked = app.threaded
                        }
                    }
                }

                Item { width: 1; height: 22 }

                Text {
                    text: "收信"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }

                Item {
                    width: parent.width
                    height: 52

                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3

                        Text {
                            text: "自动收信"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 14
                        }

                        Text {
                            text: "配置 IMAP 的账户每 5 分钟检查一次新邮件，失败后自动退避"
                            color: root.theme.textMuted
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                        }
                    }

                    AppSwitch {
                        id: autoSyncSwitch
                        theme: root.theme
                        accessibleName: "自动收信"
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        checked: app.mailAutoSync
                        onCheckedChanged: {
                            if (checked !== app.mailAutoSync)
                                app.setMailAutoSync(checked)
                        }
                    }

                    Connections {
                        target: app
                        function onMailAutoSyncChanged() {
                            autoSyncSwitch.checked = app.mailAutoSync
                        }
                    }
                }

                Item {
                    width: parent.width
                    height: 52

                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3

                        Text {
                            text: "每次收信数量"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 14
                        }

                        Text {
                            text: "大流量邮件列表（如 LKML）建议调大；下次收信生效"
                            color: root.theme.textMuted
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                        }
                    }

                    Row {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8

                        Repeater {
                            model: [30, 100, 200]

                            delegate: Rectangle {
                                required property int modelData
                                width: 56
                                height: 30
                                radius: 8
                                color: app.syncLimit === modelData ? root.theme.brand : "#FFFFFF"
                                border.width: 1
                                border.color: app.syncLimit === modelData ? root.theme.brand : "#E4E8EF"

                                Text {
                                    anchors.centerIn: parent
                                    text: modelData
                                    color: app.syncLimit === modelData ? "white" : root.theme.textSecondary
                                    font.family: root.theme.fontFamily
                                    font.pixelSize: 12
                                }

                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: app.setSyncLimit(modelData)
                                }
                            }
                        }
                    }
                }

                Item { width: 1; height: 22 }

                Text {
                    text: "签名"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }

                Item { width: 1; height: 8 }

                Item {
                    width: parent.width
                    height: 96

                    TextArea {
                        id: signatureArea
                        anchors.fill: parent
                        padding: 10
                        text: app.signature
                        placeholderText: "新邮件与回复会自动带上这段签名"
                        placeholderTextColor: "#A6AEBC"
                        color: root.theme.text
                        selectionColor: root.theme.brand
                        wrapMode: TextEdit.Wrap
                        font.family: root.theme.fontFamily
                        font.pixelSize: 13
                        background: Rectangle {
                            radius: 8
                            color: "#F7F9FD"
                            border.width: 1
                            border.color: signatureArea.activeFocus ? root.theme.brand : "#E8EDF6"
                        }
                    }
                }

                Item { width: 1; height: 10 }

                Item {
                    width: parent.width
                    height: 34

                    Rectangle {
                        width: 96
                        height: 34
                        radius: 8
                        color: saveSigMouse.containsMouse ? root.theme.brandHover : root.theme.brand

                        Accessible.role: Accessible.Button
                        Accessible.name: "保存签名"
                        Accessible.onPressAction: {
                            app.setSignature(signatureArea.text)
                            app.showToast("签名已保存", false)
                        }

                        Text {
                            anchors.centerIn: parent
                            text: "保存签名"
                            color: "white"
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }

                        MouseArea {
                            id: saveSigMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                app.setSignature(signatureArea.text)
                                app.showToast("签名已保存", false)
                            }
                        }
                    }

                    Text {
                        x: 110
                        anchors.verticalCenter: parent.verticalCenter
                        text: "新邮件与回复会自动带上签名"
                        color: root.theme.textMuted
                        font.family: root.theme.fontFamily
                        font.pixelSize: 12
                    }
                }

                Item { width: 1; height: 22 }

                Text {
                    text: "AI 助手"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }

                Item { width: 1; height: 8 }

                Text {
                    width: parent.width
                    text: "填写 API Key 后优先直连 OpenAI-compatible API；留空则使用本机 pi / hermes / claude。"
                    color: root.theme.textMuted
                    font.family: root.theme.fontFamily
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                Item { width: 1; height: 8 }

                Rectangle {
                    width: parent.width
                    height: 36
                    radius: 8
                    color: "#F7F9FD"
                    border.width: 1
                    border.color: apiKeyField.activeFocus ? root.theme.brand : "#E8EDF6"

                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        verticalAlignment: Text.AlignVCenter
                        visible: apiKeyField.text.length === 0
                        text: app.aiApiKeyConfigured ? "已配置 API Key，留空保持不变"
                                                     : "API Key（仅保存在本机，不写日志）"
                        color: "#A6AEBC"
                        elide: Text.ElideRight
                        font.family: root.theme.fontFamily
                        font.pixelSize: 12
                    }

                    TextInput {
                        id: apiKeyField
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        verticalAlignment: TextInput.AlignVCenter
                        echoMode: TextInput.Password
                        color: root.theme.text
                        selectionColor: root.theme.brand
                        font.family: root.theme.monoFontFamily
                        font.pixelSize: 12
                        clip: true
                    }
                }

                Item { width: 1; height: 8 }

                Rectangle {
                    width: parent.width
                    height: 36
                    radius: 8
                    color: "#F7F9FD"
                    border.width: 1
                    border.color: apiBaseField.activeFocus ? root.theme.brand : "#E8EDF6"

                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        verticalAlignment: Text.AlignVCenter
                        visible: apiBaseField.text.length === 0
                        text: "Base URL（可选，空 = https://api.openai.com/v1）"
                        color: "#A6AEBC"
                        elide: Text.ElideRight
                        font.family: root.theme.monoFontFamily
                        font.pixelSize: 12
                    }

                    TextInput {
                        id: apiBaseField
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        verticalAlignment: TextInput.AlignVCenter
                        text: app.aiBaseUrl
                        color: root.theme.text
                        selectionColor: root.theme.brand
                        font.family: root.theme.monoFontFamily
                        font.pixelSize: 12
                        clip: true
                    }
                }

                Item { width: 1; height: 8 }

                Rectangle {
                    width: parent.width
                    height: 36
                    radius: 8
                    color: "#F7F9FD"
                    border.width: 1
                    border.color: apiModelField.activeFocus ? root.theme.brand : "#E8EDF6"

                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        verticalAlignment: Text.AlignVCenter
                        visible: apiModelField.text.length === 0
                        text: "模型名，例如 deepseek-chat / gpt-4o-mini"
                        color: "#A6AEBC"
                        elide: Text.ElideRight
                        font.family: root.theme.monoFontFamily
                        font.pixelSize: 12
                    }

                    TextInput {
                        id: apiModelField
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        verticalAlignment: TextInput.AlignVCenter
                        text: app.aiModel
                        color: root.theme.text
                        selectionColor: root.theme.brand
                        font.family: root.theme.monoFontFamily
                        font.pixelSize: 12
                        clip: true
                    }
                }

                Item { width: 1; height: 8 }

                Rectangle {
                    width: 132
                    height: 32
                    radius: 8
                    color: saveApiMouse.containsMouse ? root.theme.brandHover : root.theme.brand

                    Text {
                        anchors.centerIn: parent
                        text: "保存 API 设置"
                        color: "white"
                        font.family: root.theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    MouseArea {
                        id: saveApiMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            app.setAiProvider(apiKeyField.text, apiBaseField.text, apiModelField.text)
                            apiKeyField.text = ""
                            app.showToast("AI API 设置已保存", false)
                        }
                    }
                }

                Item { width: 1; height: 16 }

                Text {
                    width: parent.width
                    text: "没有 API Key 时使用本机 Agent；也可以填命令模板，用 {prompt} 占位。"
                    color: root.theme.textMuted
                    font.family: root.theme.fontFamily
                    font.pixelSize: 12
                    wrapMode: Text.Wrap
                }

                Item { width: 1; height: 8 }

                Rectangle {
                    width: parent.width
                    height: 38
                    radius: 8
                    color: "#F7F9FD"
                    border.width: 1
                    border.color: assistantCommandField.activeFocus ? root.theme.brand : "#E8EDF6"

                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        verticalAlignment: Text.AlignVCenter
                        visible: assistantCommandField.text.length === 0
                        text: "留空自动探测，例如：pi --print --no-tools {prompt}"
                        color: "#A6AEBC"
                        elide: Text.ElideRight
                        font.family: root.theme.monoFontFamily
                        font.pixelSize: 12
                    }

                    TextInput {
                        id: assistantCommandField
                        anchors.fill: parent
                        anchors.leftMargin: 10
                        anchors.rightMargin: 10
                        verticalAlignment: TextInput.AlignVCenter
                        text: app.assistantCommand
                        color: root.theme.text
                        selectionColor: root.theme.brand
                        font.family: root.theme.monoFontFamily
                        font.pixelSize: 12
                        clip: true
                    }
                }

                Item { width: 1; height: 8 }

                Rectangle {
                    width: 128
                    height: 32
                    radius: 8
                    color: saveAiMouse.containsMouse ? root.theme.brandHover : root.theme.brand

                    Text {
                        anchors.centerIn: parent
                        text: "保存 AI 命令"
                        color: "white"
                        font.family: root.theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.Medium
                    }

                    MouseArea {
                        id: saveAiMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            app.setAssistantCommand(assistantCommandField.text)
                            app.showToast("AI Agent 命令已保存", false)
                        }
                    }
                }

                Item { width: 1; height: 22 }

                Text {
                    text: "Agent 接入"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }

                Item { width: 1; height: 8 }

                Text {
                    width: parent.width
                    text: "见信内置本地 JSON-RPC 接口，Agent 与界面共用同一套操作与撤销栈。任何 agent 的修改都会实时出现在界面上。"
                    color: root.theme.textMuted
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13
                    wrapMode: Text.Wrap
                }

                Item { width: 1; height: 22 }

                Text {
                    text: "Socket"
                    color: root.theme.textMuted
                    font.family: root.theme.fontFamily
                    font.pixelSize: 12
                }

                Rectangle {
                    width: parent.width
                    height: 38
                    radius: 8
                    color: "#F7F9FD"
                    border.width: 1
                    border.color: "#E8EDF6"

                    Text {
                        x: 12
                        width: parent.width - 80
                        anchors.verticalCenter: parent.verticalCenter
                        text: agentServer.socketPath
                        color: "#334155"
                        font.family: root.theme.monoFontFamily
                        font.pixelSize: 12
                        elide: Text.ElideMiddle
                    }

                    Rectangle {
                        x: parent.width - 66
                        y: 6
                        width: 56
                        height: 26
                        radius: 6
                        color: socketCopy.containsMouse ? "#E9EFFA" : "#FFFFFF"

                        Text {
                            anchors.centerIn: parent
                            text: "复制"
                            color: root.theme.brandText
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                        }

                        MouseArea {
                            id: socketCopy
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.copy(agentServer.socketPath, "已复制 socket 路径")
                        }
                    }
                }

                Item { width: 1; height: 16 }

                Text {
                    text: "命令行"
                    color: root.theme.textMuted
                    font.family: root.theme.fontFamily
                    font.pixelSize: 12
                }

                Rectangle {
                    width: parent.width
                    height: 108
                    radius: 8
                    color: "#0F172A"

                    Text {
                        x: 14
                        y: 12
                        text: "dearline-cli list --folder inbox\n"
                              + "dearline-cli read m-1001 --json\n"
                              + "dearline-cli archive m-1014"
                        color: "#D7E2F5"
                        font.family: root.theme.monoFontFamily
                        font.pixelSize: 12
                        lineHeight: 1.5
                    }

                    Rectangle {
                        x: parent.width - 66
                        y: 8
                        width: 56
                        height: 24
                        radius: 6
                        color: cliCopy.containsMouse ? "#24324A" : "#1B2740"

                        Text {
                            anchors.centerIn: parent
                            text: "复制"
                            color: "#9DBBFF"
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                        }

                        MouseArea {
                            id: cliCopy
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.copy("dearline-cli list --folder inbox\ndearline-cli read m-1001 --json\ndearline-cli archive m-1014", "已复制命令")
                        }
                    }
                }

                Item { width: 1; height: 16 }

                Text {
                    text: "MCP（stdio）"
                    color: root.theme.textMuted
                    font.family: root.theme.fontFamily
                    font.pixelSize: 12
                }

                Rectangle {
                    width: parent.width
                    height: 92
                    radius: 8
                    color: "#F7F9FD"
                    border.width: 1
                    border.color: "#E8EDF6"

                    Text {
                        x: 12
                        y: 10
                        text: "{\n  \"mcpServers\": {\n    \"dearline\": { \"command\": \"dearline-mcp\" }\n  }\n}"
                        color: "#334155"
                        font.family: root.theme.monoFontFamily
                        font.pixelSize: 11
                    }

                    Rectangle {
                        x: parent.width - 66
                        y: 8
                        width: 56
                        height: 24
                        radius: 6
                        color: mcpCopy.containsMouse ? "#E9EFFA" : "#FFFFFF"

                        Text {
                            anchors.centerIn: parent
                            text: "复制"
                            color: root.theme.brandText
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                        }

                        MouseArea {
                            id: mcpCopy
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.copy("{\"mcpServers\":{\"dearline\":{\"command\":\"dearline-mcp\"}}}", "已复制 MCP 配置")
                        }
                    }
                }

                Item { width: 1; height: 20 }

                Rectangle {
                    width: 176
                    height: 42
                    radius: 9
                    color: openAgent.containsMouse ? root.theme.brandHover : root.theme.brand

                    Text {
                        anchors.centerIn: parent
                        text: "查看 Agent 活动"
                        color: "white"
                        font.family: root.theme.fontFamily
                        font.pixelSize: 14
                        font.weight: Font.Medium
                    }

                    MouseArea {
                        id: openAgent
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            app.setSettingsVisible(false)
                            app.setAgentPanelVisible(true)
                        }
                    }
                }

                Item { width: 1; height: 20 }
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.leftMargin: 32
            anchors.right: parent.right
            anchors.rightMargin: 32
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 48
            height: 32
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#00FFFFFF" }
                GradientStop { position: 1.0; color: "#FFFFFFFF" }
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.leftMargin: 32
            anchors.right: parent.right
            anchors.rightMargin: 32
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 44
            height: 1
            color: "#F0F2F6"
        }

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 32
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 18
            text: "见信 Dearline " + appVersion + " · 构建 " + buildStamp + " · 基于 Qt 6 / QML"
            color: root.theme.textMuted
            font.family: root.theme.fontFamily
            font.pixelSize: 12
        }
    }
}
