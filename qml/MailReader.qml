import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs

Rectangle {
    id: root
    objectName: "reader"

    property var theme
    property var mail: app.selectedMail

    color: theme.surface
    clip: true

    // ---------------- toolbar ----------------
    Item {
        id: toolbar
        width: parent.width
        height: 70

        Row {
            x: 20
            anchors.verticalCenter: parent.verticalCenter
            spacing: 34

            // 回收站里用「恢复」替代归档；垃圾邮件里是「不是垃圾邮件」。
            ActionButton {
                theme: root.theme
                icon: "inbox"
                text: app.folder === "spam" ? "不是垃圾邮件" : "恢复"
                compact: root.width < 640
                visible: app.folder === "trash" || app.folder === "spam"
                enabled: app.hasSelection
                onClicked: app.restoreSelected()
            }
            ActionButton {
                theme: root.theme
                icon: "archive"
                text: "归档"
                compact: root.width < 640
                visible: app.folder !== "trash"
                enabled: app.hasSelection
                onClicked: app.archiveSelected()
            }
            ActionButton {
                theme: root.theme
                icon: "mail"
                text: "标为未读"
                compact: root.width < 640
                visible: app.folder !== "trash"
                enabled: app.hasSelection
                onClicked: app.markUnreadSelected()
            }
            ActionButton {
                id: moveButton
                theme: root.theme
                icon: "folder"
                text: "移动到"
                trailingIcon: "chevron-down"
                compact: root.width < 640
                visible: app.folder !== "trash"
                enabled: app.hasSelection
                onClicked: moveMenu.showAt(moveButton)
            }
            ActionButton {
                theme: root.theme
                icon: "trash"
                text: app.folder === "trash" ? "永久删除" : "删除"
                enabled: app.hasSelection
                onClicked: app.trashSelected()
            }
            Item {
                id: moreButton
                width: 40
                height: 40

                Accessible.role: Accessible.Button
                Accessible.name: "更多操作"
                Accessible.onPressAction: moreMenu.showAt(moreButton)

                Icon {
                    anchors.centerIn: parent
                    name: "more"
                    size: 20
                    color: root.theme.textSecondary
                    strokeWidth: 2.4
                }

                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: moreMenu.showAt(parent)
                }
            }
        }

        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: "#EFF1F5"
        }
    }

    function showMoreMenu() {
        moreMenu.showAt(moreButton)
    }

    // ---------------- empty state ----------------
    Column {
        visible: !app.hasSelection
        anchors.centerIn: parent
        spacing: 16

        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            name: "mail-open"
            size: 54
            color: "#C9D1DE"
            strokeWidth: 1.2
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "选择一封邮件开始阅读"
            color: root.theme.textMuted
            font.family: root.theme.fontFamily
            font.pixelSize: 15
        }
    }

    // ---------------- content ----------------
    Flickable {
        id: scroller
        visible: app.hasSelection
        anchors.top: toolbar.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        clip: true
        contentWidth: Math.max(width, contentColumn.implicitWidth + 60)
        contentHeight: contentColumn.height + 100
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
            width: 6
            contentItem: Rectangle {
                implicitWidth: 6
                radius: 3
                color: "#DCE1EA"
                opacity: parent.pressed ? 0.9 : 0.55
            }
        }
        ScrollBar.horizontal: ScrollBar {
            policy: ScrollBar.AsNeeded
            height: 6
            contentItem: Rectangle {
                implicitHeight: 6
                radius: 3
                color: "#DCE1EA"
                opacity: parent.pressed ? 0.9 : 0.55
            }
        }

        Column {
            id: contentColumn
            x: 30
            y: 13
            width: root.width - 60
            spacing: 0

            // 发送失败提示：直接在这里重试，不用再去翻「已发送」。
            Rectangle {
                id: sendFailBanner
                visible: (root.mail.smtpStatus || "") === "failed"
                width: parent.width
                height: visible ? 48 : 0
                radius: 8
                color: "#FDF0EE"
                border.width: 1
                border.color: "#F2CCC7"

                Text {
                    x: 14
                    width: parent.width - 150
                    anchors.verticalCenter: parent.verticalCenter
                    text: "发送失败：" + ((root.mail.smtpError || "").length > 0 ? root.mail.smtpError : "未知原因")
                    color: "#B42318"
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13
                    elide: Text.ElideRight
                    maximumLineCount: 1
                }

                Rectangle {
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    width: 80
                    height: 28
                    radius: 8
                    color: sendFailRetryMouse.containsMouse ? "#FBE3DF" : "white"
                    border.width: 1
                    border.color: "#E7B4AC"

                    Text {
                        anchors.centerIn: parent
                        text: "重试发送"
                        color: "#B42318"
                        font.family: root.theme.fontFamily
                        font.pixelSize: 12
                    }

                    MouseArea {
                        id: sendFailRetryMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: app.retrySend(root.mail.id)
                    }
                }
            }

            Item {
                width: 1
                height: sendFailBanner.visible ? 16 : 0
            }

            Row {
                id: subjectRow
                spacing: 18
                height: 60

                Text {
                    id: subjectText
                    objectName: "readerSubject"
                    text: root.mail.subject || ""
                    color: root.theme.text
                    font.family: root.theme.fontFamily
                    font.pixelSize: 35
                    font.weight: Font.Bold
                    width: Math.min(implicitWidth, root.width - 60 - 100)
                    elide: Text.ElideRight
                    maximumLineCount: 1
                    anchors.top: parent.top
                    anchors.topMargin: 8
                }

                Item {
                    width: chip.visible ? chip.width : 0
                    height: 26
                    anchors.top: parent.top
                    anchors.topMargin: 21

                    TagChip {
                        id: chip
                        theme: root.theme
                        visible: root.mail.labelNames !== undefined && root.mail.labelNames.length > 0
                        text: root.mail.labelNames !== undefined && root.mail.labelNames.length > 0
                              ? root.mail.labelNames[0] : ""
                    }
                }
            }

            Item {
                width: parent.width
                height: app.threaded && app.threadMails.length > 1 ? 42 : 0
                visible: height > 0

                Flickable {
                    width: parent.width
                    height: 30
                    contentWidth: threadRow.width
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    Row {
                        id: threadRow
                        spacing: 8

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "会话 " + app.threadMails.length + " 封"
                            color: root.theme.textMuted
                            font.family: root.theme.fontFamily
                            font.pixelSize: 12
                        }

                        Repeater {
                            model: app.threadMails
                            delegate: Rectangle {
                                required property var modelData
                                width: Math.min(150, label.implicitWidth + 26)
                                height: 28
                                radius: 8
                                color: modelData.selected ? root.theme.brandSoft
                                                          : (threadMouse.containsMouse ? "#EEF2F9" : "#F4F6FA")

                                Text {
                                    id: label
                                    anchors.centerIn: parent
                                    width: parent.width - 20
                                    text: modelData.fromName + " · " + modelData.dateLabel
                                    color: modelData.selected ? root.theme.brandText : root.theme.textSecondary
                                    font.family: root.theme.fontFamily
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                }

                                MouseArea {
                                    id: threadMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: app.selectMail(modelData.id)
                                }
                            }
                        }
                    }
                }
            }

            Item { width: 1; height: 26 }

            Item {
                id: senderBlock
                width: parent.width
                height: 81

                Avatar {
                    x: 0
                    y: 0
                    theme: root.theme
                    text: root.mail.avatar || ""
                    diameter: 56
                }

                Text {
                    x: 74
                    y: 0
                    // 长邮箱/名字要截断，不能压到右侧日期和星标上。
                    width: Math.max(0, parent.width - 74 - 140)
                    text: root.mail.fromName || ""
                    color: root.theme.text
                    font.family: root.theme.fontFamily
                    font.pixelSize: 20
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    maximumLineCount: 1
                    clip: true
                }

                Row {
                    x: 74
                    y: 32
                    spacing: 6

                    Text {
                        text: "发送给我"
                        color: root.theme.textSecondary
                        font.family: root.theme.fontFamily
                        font.pixelSize: 16
                    }
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: "chevron-down"
                        size: 13
                        color: root.theme.textMuted
                        strokeWidth: 1.8
                    }
                }

                Text {
                    anchors.right: starButton.left
                    anchors.rightMargin: 22
                    y: 10
                    text: root.mail.dateLabel || ""
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 15
                }

                Item {
                    id: starButton
                    anchors.right: parent.right
                    anchors.rightMargin: 2
                    y: 8
                    width: 32
                    height: 32

                    Accessible.role: Accessible.Button
                    Accessible.name: root.mail.starred === true ? "取消星标" : "加星标"
                    Accessible.onPressAction: app.toggleStarSelected()

                    Icon {
                        anchors.centerIn: parent
                        name: "star"
                        size: 21
                        filled: root.mail.starred === true
                        color: root.mail.starred === true ? "#F5B301" : "#7C8494"
                        strokeWidth: 1.6
                    }

                    MouseArea {
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: app.toggleStarSelected()
                    }
                }
            }

            Rectangle {
                width: parent.width
                height: 1
                color: "#EEF0F4"
            }

            Item { width: 1; height: 24 }

            Loader {
                id: webLoader
                objectName: "readerWeb"
                width: Math.min(parent.width, 900)
                height: active ? Math.max(120, item ? item.implicitHeight : 120) : 0
                active: bodyText.showRich && app.webEngineAvailable
                source: "WebMailView.qml"

                onLoaded: {
                    item.theme = root.theme
                    item.outerScroller = scroller
                    item.maxViewportHeight = Math.max(240, Math.min(720, root.height - 430))
                    item.sourceUrl = Qt.binding(function() { return app.webHtmlUrl || "" })
                    item.html = Qt.binding(function() { return app.webHtml || root.mail.bodyHtml || "" })
                }
            }

            TextEdit {
                id: bodyText
                objectName: "readerBody"
                visible: !webLoader.active
                // HTML 邮件可以在「HTML 排版 / 纯文本」之间切换；纯文本邮件始终按纯文本显示。
                readonly property bool showRich: app.mailRichText
                                                 && (root.mail.bodyHtml || "").length > 0
                                                 && (app.readerHtml || "").length > 0

                // 老数据/未经过清洗脚本的 HTML 里 pre/code 没有等宽字体，
                // 渲染前补一层 span；新清洗的数据已经有标记，直接跳过。
                function withMonoFont(html) {
                    if (!html || html.indexOf("font-family:Menlo") >= 0)
                        return html
                    const mono = '<span style="font-family:Menlo,Consolas,monospace">'
                    return html
                        .replace(/<\s*pre\b[^>]*>/gi, "<pre>" + mono)
                        .replace(/<\s*\/\s*pre\s*>/gi, "</span></pre>")
                        .replace(/<\s*code\b[^>]*>/gi, "<code>" + mono)
                        .replace(/<\s*\/\s*code\s*>/gi, "</span></code>")
                }

                // 深色背景邮件：MimeParser 会保留 body bgcolor 并打标记，
                // 这里把默认文字色切成白色，避免“深底深字”。
                readonly property bool darkHtml: showRich
                    && /data-dearline-dark="1"/.test(root.mail.bodyHtml || "")

                // 超长不可断行 token（URL / 代码）在 Wrap 模式下会被裁掉；
                // 只对这类内容切到 WrapAnywhere，普通邮件保持按词换行。
                readonly property bool hasLongToken: {
                    const source = showRich ? (root.mail.bodyHtml || "") : (root.mail.body || "")
                    if (source.length === 0)
                        return false
                    const stripped = showRich ? source.replace(/<[^>]*>/g, " ") : source
                    return /[^\s]{80,}/.test(stripped)
                           || /(^|\n)[ \t]*[^\n]{120,}/.test(source)
                }

                text: showRich ? withMonoFont(app.readerHtml) : (root.mail.body || "")
                textFormat: showRich ? TextEdit.RichText : TextEdit.PlainText
                readOnly: true
                selectByMouse: true
                selectionColor: root.theme.brand
                selectedTextColor: "white"
                color: bodyText.darkHtml ? "#FFFFFF" : "#14181F"
                font.family: app.mailMonospace ? root.theme.monoFontFamily : root.theme.fontFamily
                font.pixelSize: app.mailMonospace ? 16 : 20
                font.weight: app.mailMonospace ? Font.Normal : Font.Medium
                wrapMode: app.mailNoWrap ? TextEdit.NoWrap
                          : (bodyText.hasLongToken ? TextEdit.WrapAnywhere : TextEdit.Wrap)
                height: visible ? contentHeight : 0
                width: showRich ? Math.min(parent.width, 900)
                                : (app.mailNoWrap ? Math.max(parent.width, contentWidth)
                                                  : Math.min(parent.width, 900))
                Accessible.role: Accessible.StaticText
                Accessible.name: "邮件正文，可选择复制"
                onLinkActivated: function(link) { app.openLink(link) }
            }

            // TextEdit 的行距比原 Text(lineHeight 0.95) 稍高，这里扣掉 9px 保持附件卡/按钮的设计位置。
            Item { width: 1; height: 24 }

            Column {
                spacing: 14

                Repeater {
                    model: root.mail.attachments !== undefined ? root.mail.attachments : []
                    delegate: AttachmentCard {
                        objectName: "attachmentCard"
                        required property var modelData
                        required property int index
                        theme: root.theme
                        mailId: root.mail.id || ""
                        attachmentIndex: index
                        fileName: modelData.name
                        fileSize: modelData.sizeLabel
                    }
                }
            }

            Item { width: 1; height: 44 }

            Row {
                spacing: 14

                SmoothRect {
                    width: 142
                    height: 55
                    radius: 10
                    color: replyMouse.containsMouse ? "#F7F9FD" : "#FFFFFF"
                    borderWidth: 1
                    borderColor: "#E5E8EF"

                    objectName: "replyButton"
                    Accessible.role: Accessible.Button
                    Accessible.name: "回复"
                    Accessible.onPressAction: app.replySelected()

                    Row {
                        anchors.centerIn: parent
                        spacing: 10
                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "reply"
                            size: 19
                            color: "#2A303B"
                            strokeWidth: 1.7
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "回复"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.Medium
                        }
                    }

                    MouseArea {
                        id: replyMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: app.replySelected()
                    }
                }

                SmoothRect {
                    width: 122
                    height: 55
                    radius: 10
                    color: forwardMouse.containsMouse ? "#F7F9FD" : "#FFFFFF"
                    borderWidth: 1
                    borderColor: "#E5E8EF"

                    objectName: "forwardButton"
                    Accessible.role: Accessible.Button
                    Accessible.name: "转发"
                    Accessible.onPressAction: app.forwardSelected()

                    Row {
                        anchors.centerIn: parent
                        spacing: 10
                        Icon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "forward"
                            size: 19
                            color: "#2A303B"
                            strokeWidth: 1.7
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "转发"
                            color: root.theme.text
                            font.family: root.theme.fontFamily
                            font.pixelSize: 16
                            font.weight: Font.Medium
                        }
                    }

                    MouseArea {
                        id: forwardMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: app.forwardSelected()
                    }
                }
            }
        }
    }

    AppMenu {
        id: moveMenu
        parent: root
        theme: root.theme
        preferredWidth: 180

        AppMenuItem {
            theme: root.theme
            menu: moveMenu
            text: "收件箱"
            onTriggered: app.moveSelected("inbox")
        }
        AppMenuItem {
            theme: root.theme
            menu: moveMenu
            text: "归档"
            onTriggered: app.moveSelected("archive")
        }
        AppMenuItem {
            theme: root.theme
            menu: moveMenu
            text: "垃圾邮件"
            onTriggered: app.moveSelected("trash")
        }
    }

    AppMenu {
        id: moreMenu
        parent: root
        theme: root.theme
        preferredWidth: 200

        AppMenuItem {
            theme: root.theme
            menu: moreMenu
            text: app.mailRichText ? "以纯文本显示正文" : "以 HTML 排版显示正文"
            enabled: (root.mail.bodyHtml || "").length > 0
            onTriggered: app.toggleMailRichText()
        }
        AppMenuSeparator { theme: root.theme }
        AppMenuItem {
            theme: root.theme
            menu: moreMenu
            text: "等宽字体"
            checkable: true
            checked: app.mailMonospace
            onTriggered: app.toggleMailMonospace()
        }
        AppMenuItem {
            theme: root.theme
            menu: moreMenu
            text: "不自动换行"
            checkable: true
            checked: app.mailNoWrap
            onTriggered: app.toggleMailNoWrap()
        }
        AppMenuItem {
            theme: root.theme
            menu: moreMenu
            text: "复制正文"
            onTriggered: app.copyToClipboard(root.mail.body || "")
        }
        AppMenuSeparator { theme: root.theme }
        AppMenuItem {
            theme: root.theme
            menu: moreMenu
            text: "回复全部"
            onTriggered: app.replyAllSelected()
        }
        AppMenuItem {
            theme: root.theme
            menu: moreMenu
            text: "回复列表"
            onTriggered: app.replyListSelected()
        }
        AppMenuItem {
            theme: root.theme
            menu: moreMenu
            text: "标为未读"
            onTriggered: app.markUnreadSelected()
        }
        AppMenuItem {
            theme: root.theme
            menu: moreMenu
            text: "标为已读"
            onTriggered: app.markReadSelected()
        }

        AppMenuSeparator { theme: root.theme }

        AppMenuItem {
            theme: root.theme
            menu: moreMenu
            text: "标签…"
            onTriggered: app.openLabels()
        }
        AppMenuItem {
            theme: root.theme
            menu: moreMenu
            text: "转为待办"
            onTriggered: {
                app.convertSelectedToTask()
                app.openTodo()
            }
        }
        AppMenuItem {
            theme: root.theme
            menu: moreMenu
            text: "查看原文"
            onTriggered: app.openSource()
        }
        AppMenuItem {
            theme: root.theme
            menu: moreMenu
            text: "导出为 .eml"
            onTriggered: saveDialog.open()
        }

        AppMenuSeparator { theme: root.theme }

        AppMenuItem {
            theme: root.theme
            menu: moreMenu
            text: "AI 起草回信"
            enabled: app.hasSelection
            onTriggered: app.startAiDraftReply()
        }
        AppMenuItem {
            theme: root.theme
            menu: moreMenu
            text: "AI 翻译来信"
            enabled: app.hasSelection
            onTriggered: app.startAiTranslation()
        }

        AppMenuSeparator { theme: root.theme }

        AppMenuItem {
            theme: root.theme
            menu: moreMenu
            text: "移至垃圾邮件"
            onTriggered: app.moveSelected("trash")
        }
        AppMenuItem {
            theme: root.theme
            menu: moreMenu
            text: "Agent 活动"
            onTriggered: app.toggleAgentPanel()
        }
    }

    FileDialog {
        id: saveDialog
        title: "导出邮件"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "eml"
        nameFilters: ["邮件 (*.eml)"]
        onAccepted: app.exportSource(selectedFile)
    }
}
