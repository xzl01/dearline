import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs

Item {
    id: root

    property var theme
    visible: app.composeVisible
    z: 200

    readonly property string mode: app.composeData.mode !== undefined ? app.composeData.mode : "new"
    property bool warningVisible: false
    property int loadedRevision: -1
    property string initialTo: ""
    property string initialCc: ""
    property string initialSubject: ""
    property string initialBody: ""

    function loadCompose() {
        const d = app.composeData
        toField.text = d.to !== undefined ? d.to : ""
        ccField.text = d.cc !== undefined ? d.cc : ""
        subjectField.text = d.subject !== undefined ? d.subject : ""
        let body = d.body !== undefined ? d.body : ""
        if (d.quote !== undefined && d.quote)
            body += d.quote
        if (d.forwarded !== undefined && d.forwarded) {
            const f = d.forwarded
            body += "\n\n------------------ 转发邮件 ------------------\n"
            body += "发件人：" + (f.fromName || "") + " <" + (f.fromEmail || "") + ">\n"
            body += "时间：" + (f.dateLabel || "") + "\n"
            body += "主题：" + (f.subject || "") + "\n\n"
            body += (f.body || "")
        }
        bodyArea.text = body
        root.initialTo = toField.text
        root.initialCc = ccField.text
        root.initialSubject = subjectField.text
        root.initialBody = bodyArea.text
        root.loadedRevision = app.composeRevision
        root.warningVisible = false
        if (toField.text.length === 0)
            toField.forceActiveFocus()
        else
            bodyArea.forceActiveFocus()
    }

    function mentionsAttachment() {
        return /(附件|attach)/i.test(subjectField.text + " " + bodyArea.text)
    }

    function requestSend(force) {
        const attachments = app.composeData.attachments
        if (!force && (!attachments || attachments.length === 0) && mentionsAttachment()) {
            warningVisible = true
            return
        }
        warningVisible = false
        app.sendCompose(toField.text, ccField.text, subjectField.text, bodyArea.text)
    }

    function closeAndSave() {
        const changed = toField.text !== initialTo || ccField.text !== initialCc
                        || subjectField.text !== initialSubject || bodyArea.text !== initialBody
        if (changed && (toField.text.trim().length > 0 || ccField.text.trim().length > 0
                || subjectField.text.trim().length > 0 || bodyArea.text.trim().length > 0)) {
            app.saveDraftCompose(toField.text, ccField.text, subjectField.text, bodyArea.text)
        } else {
            app.closeCompose()
        }
    }

    Connections {
        target: app
        function onComposeChanged() {
            if (app.composeVisible && app.composeRevision !== root.loadedRevision)
                root.loadCompose()
        }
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
        width: 760
        height: 640
        anchors.centerIn: parent
        radius: 16
        color: "#FFFFFF"

        Text {
            x: 30
            y: 24
            text: root.mode === "reply" || root.mode === "replyAll" ? "回复邮件"
                  : (root.mode === "replyList" ? "回复列表"
                  : (root.mode === "forward" ? "转发邮件"
                  : (root.mode === "draft" ? "编辑草稿" : "写邮件")))
            color: root.theme.text
            font.family: root.theme.fontFamily
            font.pixelSize: 18
            font.weight: Font.DemiBold
        }

        Text {
            // 多账户时明确告诉用户这封信会从哪个身份发出。
            x: 30
            y: 50
            // 绑定打开写信窗口时的账户身份；Agent 中途切换账户不能让显示/投递身份漂移。
            text: "发件：" + (app.composeData.accountName || store.currentAccountName)
                  + " · " + (app.composeData.fromEmail || store.currentAccountEmail)
            color: root.theme.textMuted
            font.family: root.theme.fontFamily
            font.pixelSize: 11
            elide: Text.ElideRight
            width: parent.width - 120
        }

        Item {
            id: closeButton
            anchors.right: parent.right
            anchors.rightMargin: 20
            y: 18
            width: 34
            height: 34

            Accessible.role: Accessible.Button
            Accessible.name: "关闭并保存草稿"
            Accessible.onPressAction: root.closeAndSave()

            Icon {
                anchors.centerIn: parent
                name: "x"
                size: 17
                color: "#6B7383"
                strokeWidth: 1.8
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: root.closeAndSave()
            }
        }

        Rectangle {
            anchors.top: parent.top
            anchors.topMargin: 66
            width: parent.width
            height: 1
            color: "#EFF1F5"
        }

        Column {
            x: 30
            y: 82
            width: parent.width - 60
            spacing: 0

            Item {
                width: parent.width
                height: 50

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "收件人"
                    width: 60
                    color: root.theme.textMuted
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                }

                TextField {
                    id: toField
                    x: 72
                    width: parent.width - 72
                    height: parent.height
                    padding: 0
                    background: null
                    placeholderText: "输入邮箱地址，多个用逗号分隔"
                    placeholderTextColor: "#A6AEBC"
                    color: root.theme.text
                    selectionColor: root.theme.brand
                    selectedTextColor: "white"
                    font.family: root.theme.fontFamily
                    font.pixelSize: 15
                    verticalAlignment: TextInput.AlignVCenter
                    onTextChanged: app.updateComposeField("to", text)
                }
            }

            Rectangle { width: parent.width; height: 1; color: "#F0F2F6" }

            Item {
                width: parent.width
                height: 40

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "抄送"
                    width: 60
                    color: root.theme.textMuted
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                }

                TextField {
                    id: ccField
                    x: 72
                    width: parent.width - 72
                    height: parent.height
                    padding: 0
                    background: null
                    placeholderText: "抄送（可选），多个用逗号分隔"
                    placeholderTextColor: "#A6AEBC"
                    color: root.theme.text
                    selectionColor: root.theme.brand
                    selectedTextColor: "white"
                    font.family: root.theme.fontFamily
                    font.pixelSize: 15
                    verticalAlignment: TextInput.AlignVCenter
                    onTextChanged: app.updateComposeField("cc", text)
                }
            }

            Rectangle { width: parent.width; height: 1; color: "#F0F2F6" }

            Item {
                width: parent.width
                height: 50

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "主题"
                    width: 60
                    color: root.theme.textMuted
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                }

                TextField {
                    id: subjectField
                    x: 72
                    width: parent.width - 72
                    height: parent.height
                    padding: 0
                    background: null
                    placeholderText: "邮件主题"
                    placeholderTextColor: "#A6AEBC"
                    color: root.theme.text
                    selectionColor: root.theme.brand
                    selectedTextColor: "white"
                    font.family: root.theme.fontFamily
                    font.pixelSize: 15
                    verticalAlignment: TextInput.AlignVCenter
                    onTextChanged: app.updateComposeField("subject", text)
                }
            }

            Rectangle { width: parent.width; height: 1; color: "#F0F2F6" }

            ScrollView {
                width: parent.width
                height: (app.composeData.attachments !== undefined && app.composeData.attachments.length > 0) ? 259 : 309
                clip: true
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                TextArea {
                    id: bodyArea
                    width: card.width - 60
                    padding: 16
                    placeholderText: "写点什么…"
                    placeholderTextColor: "#A6AEBC"
                    color: "#14181F"
                    selectionColor: root.theme.brand
                    selectedTextColor: "white"
                    font.family: root.theme.fontFamily
                    font.pixelSize: 15
                    wrapMode: TextEdit.Wrap
                    background: null
                    onTextChanged: app.updateComposeField("body", text)
                }
            }
        }

        Flickable {
            id: attachStrip
            visible: app.composeData.attachments !== undefined && app.composeData.attachments.length > 0
            x: 30
            y: 490
            width: card.width - 60
            height: 34
            contentWidth: attachRow.width
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Row {
                id: attachRow
                spacing: 8

                Repeater {
                    model: app.composeData.attachments !== undefined ? app.composeData.attachments : []
                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        width: Math.min(230, chipLabel.implicitWidth + 64)
                        height: 30
                        radius: 7
                        color: "#F4F7FD"
                        border.width: 1
                        border.color: "#E5EBF5"

                        Icon {
                            x: 9
                            anchors.verticalCenter: parent.verticalCenter
                            name: "paperclip"
                            size: 13
                            color: root.theme.textMuted
                            strokeWidth: 1.7
                        }

                        Text {
                            id: chipLabel
                            x: 27
                            width: parent.width - 52
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.name
                            color: root.theme.textSecondary
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                            elide: Text.ElideMiddle
                        }

                        Item {
                            anchors.right: parent.right
                            anchors.rightMargin: 4
                            anchors.verticalCenter: parent.verticalCenter
                            width: 22
                            height: 22

                            Icon {
                                anchors.centerIn: parent
                                name: "x"
                                size: 11
                                color: removeMouse.containsMouse ? "#D92D20" : "#98A2B3"
                                strokeWidth: 1.9
                            }

                            MouseArea {
                                id: removeMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: app.removeComposeAttachment(index)
                            }
                        }
                    }
                }
            }
        }

        Rectangle {
            visible: root.warningVisible
            z: 10
            x: 30
            y: 476
            width: card.width - 60
            height: 64
            radius: 10
            color: "#FFF9E8"
            border.width: 1
            border.color: "#F0D48A"

            Icon {
                x: 14
                y: 20
                name: "alert"
                size: 18
                color: "#B7791F"
                strokeWidth: 1.7
            }

            Text {
                x: 42
                y: 14
                width: parent.width - 300
                text: "正文提到了附件，但还没有添加附件。"
                color: "#7A5310"
                font.family: root.theme.fontFamily
                font.pixelSize: 13
            }

            Text {
                x: 42
                y: 34
                width: parent.width - 300
                text: "需要的话先返回添加，或仍然发送。"
                color: "#9A742F"
                font.family: root.theme.fontFamily
                font.pixelSize: 12
            }

            Rectangle {
                anchors.right: parent.right
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                width: 82
                height: 32
                radius: 7
                color: stillMouse.containsMouse ? root.theme.brandHover : root.theme.brand

                Text {
                    anchors.centerIn: parent
                    text: "仍然发送"
                    color: "white"
                    font.family: root.theme.fontFamily
                    font.pixelSize: 12
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: stillMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.requestSend(true)
                }
            }

            Rectangle {
                anchors.right: parent.right
                anchors.rightMargin: 102
                anchors.verticalCenter: parent.verticalCenter
                width: 62
                height: 32
                radius: 7
                color: backMouse.containsMouse ? "#F6F8FC" : "#FFFFFF"
                border.width: 1
                border.color: "#E6D9B4"

                Text {
                    anchors.centerIn: parent
                    text: "返回"
                    color: "#7A5310"
                    font.family: root.theme.fontFamily
                    font.pixelSize: 12
                }

                MouseArea {
                    id: backMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.warningVisible = false
                }
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 76
            width: parent.width
            height: 1
            color: "#EFF1F5"
        }

        Rectangle {
            anchors.left: parent.left
            anchors.leftMargin: 28
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 18
            width: 106
            height: 42
            radius: 9
            color: attachMouse.containsMouse ? "#F6F8FC" : "#FFFFFF"
            border.width: 1
            border.color: "#E4E8EF"

            Accessible.role: Accessible.Button
            Accessible.name: "添加附件"
            Accessible.onPressAction: attachDialog.open()

            Row {
                anchors.centerIn: parent
                spacing: 7

                Icon {
                    anchors.verticalCenter: parent.verticalCenter
                    name: "paperclip"
                    size: 14
                    color: root.theme.textSecondary
                    strokeWidth: 1.7
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "添加附件"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13
                }
            }

            MouseArea {
                id: attachMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: attachDialog.open()
            }
        }

        Row {
            anchors.right: parent.right
            anchors.rightMargin: 28
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 18
            spacing: 12

            Rectangle {
                id: formatButton
                objectName: "composeFormatButton"
                width: 132
                height: 42
                radius: 9
                color: formatMouse.containsMouse ? "#F6F8FC" : "#FFFFFF"
                border.width: 1
                border.color: "#E4E8EF"

                Accessible.role: Accessible.Button
                Accessible.name: app.composeFormat === "html"
                                 ? "当前为 HTML 格式，点击切换为纯文本"
                                 : "当前为纯文本格式，点击切换为 HTML"
                Accessible.onPressAction: app.setComposeFormat(app.composeFormat === "html" ? "text" : "html")

                Text {
                    anchors.centerIn: parent
                    text: app.composeFormat === "html" ? "格式：HTML" : "格式：纯文本"
                    color: app.composeFormat === "html" ? root.theme.brand : root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                }

                MouseArea {
                    id: formatMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: app.setComposeFormat(app.composeFormat === "html" ? "text" : "html")
                }
            }

            Rectangle {
                width: 108
                height: 42
                radius: 9
                color: draftMouse.containsMouse ? "#F6F8FC" : "#FFFFFF"
                border.width: 1
                border.color: "#E4E8EF"

                Accessible.role: Accessible.Button
                Accessible.name: "保存草稿"
                Accessible.onPressAction: app.saveDraftCompose(toField.text, ccField.text, subjectField.text, bodyArea.text)

                Text {
                    anchors.centerIn: parent
                    text: "保存草稿"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                }

                MouseArea {
                    id: draftMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: app.saveDraftCompose(toField.text, ccField.text, subjectField.text, bodyArea.text)
                }
            }

            Rectangle {
                width: 96
                height: 42
                radius: 9
                color: sendMouse.containsMouse ? root.theme.brandHover : root.theme.brand

                Accessible.role: Accessible.Button
                Accessible.name: "发送"
                Accessible.onPressAction: root.requestSend(false)

                Text {
                    anchors.centerIn: parent
                    text: "发送"
                    color: "white"
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: sendMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.requestSend(false)
                }
            }
        }

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 150
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 26
            text: "Ctrl + Enter 发送"
            color: "#A6AEBC"
            font.family: root.theme.fontFamily
            font.pixelSize: 12
        }

        Shortcut {
            sequence: "Ctrl+Return"
            enabled: root.visible
            onActivated: root.requestSend(false)
        }
        Shortcut {
            sequence: "Escape"
            enabled: root.visible
            onActivated: root.closeAndSave()
        }
    }

    FileDialog {
        id: attachDialog
        title: "添加附件"
        fileMode: FileDialog.OpenFiles
        onAccepted: {
            for (let i = 0; i < selectedFiles.length; ++i)
                app.addComposeAttachment(selectedFiles[i])
        }
    }
}
