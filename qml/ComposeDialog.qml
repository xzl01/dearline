import QtQuick
import QtQuick.Controls

Item {
    id: root

    property var theme
    visible: app.composeVisible
    z: 200

    readonly property string mode: app.composeData.mode !== undefined ? app.composeData.mode : "new"

    function loadCompose() {
        const d = app.composeData
        toField.text = d.to !== undefined ? d.to : ""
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
        if (toField.text.length === 0)
            toField.forceActiveFocus()
        else
            bodyArea.forceActiveFocus()
    }

    function closeAndSave() {
        if (toField.text.trim().length > 0 || subjectField.text.trim().length > 0
                || bodyArea.text.trim().length > 0) {
            app.saveDraftCompose(toField.text, subjectField.text, bodyArea.text)
        } else {
            app.closeCompose()
        }
    }

    Connections {
        target: app
        function onComposeChanged() {
            if (app.composeVisible)
                root.loadCompose()
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "#0B0F1750"

        MouseArea { anchors.fill: parent }
    }

    Rectangle {
        id: card
        width: 760
        height: 640
        anchors.centerIn: parent
        radius: 16
        color: "#FFFFFF"
        border.width: 1
        border.color: "#E3E7EF"

        Text {
            x: 30
            y: 24
            text: root.mode === "reply" || root.mode === "replyAll" ? "回复邮件"
                  : (root.mode === "forward" ? "转发邮件" : "写邮件")
            color: root.theme.text
            font.family: root.theme.fontFamily
            font.pixelSize: 18
            font.weight: Font.DemiBold
        }

        Item {
            id: closeButton
            anchors.right: parent.right
            anchors.rightMargin: 20
            y: 18
            width: 34
            height: 34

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
                }
            }

            Rectangle { width: parent.width; height: 1; color: "#F0F2F6" }

            ScrollView {
                width: parent.width
                height: 350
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

        Row {
            anchors.right: parent.right
            anchors.rightMargin: 28
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 18
            spacing: 12

            Rectangle {
                width: 108
                height: 42
                radius: 9
                color: draftMouse.containsMouse ? "#F6F8FC" : "#FFFFFF"
                border.width: 1
                border.color: "#E4E8EF"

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
                    onClicked: app.saveDraftCompose(toField.text, subjectField.text, bodyArea.text)
                }
            }

            Rectangle {
                width: 96
                height: 42
                radius: 9
                color: sendMouse.containsMouse ? root.theme.brandHover : root.theme.brand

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
                    onClicked: app.sendCompose(toField.text, subjectField.text, bodyArea.text)
                }
            }
        }

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 30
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
            onActivated: app.sendCompose(toField.text, subjectField.text, bodyArea.text)
        }
        Shortcut {
            sequence: "Escape"
            enabled: root.visible
            onActivated: root.closeAndSave()
        }
    }
}
