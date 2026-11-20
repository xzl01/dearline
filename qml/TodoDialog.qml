import QtQuick
import QtQuick.Controls

Item {
    id: root

    property var theme
    property bool shown: false
    property string editingId: ""
    property string linkedMailId: ""
    property int priority: 1
    property string accountId: ""

    visible: shown
    z: 230

    function accountIndex(id) {
        for (let i = 0; i < app.accounts.length; ++i) {
            if (app.accounts[i].id === id)
                return i
        }
        return 0
    }

    function dateText(d) {
        if (!d || isNaN(d.getTime()))
            return ""
        return Qt.formatDateTime(d, "yyyy-MM-dd HH:mm")
    }

    function parseDate(text) {
        const s = text.trim()
        if (!s)
            return null
        const d = new Date(s.replace(" ", "T"))
        return isNaN(d.getTime()) ? null : d
    }

    function openNew(mailId, title, notes, dueText) {
        editingId = ""
        linkedMailId = mailId || ""
        titleField.text = title || ""
        notesArea.text = notes || ""
        dueField.text = dueText || ""
        priority = 1
        priorityRow.current = 1
        accountId = store.currentAccountId
        accountCombo.currentIndex = accountIndex(accountId)
        errorText.text = ""
        shown = true
        titleField.forceActiveFocus()
    }

    function openTask(task) {
        editingId = task.id
        linkedMailId = task.mailId || ""
        titleField.text = task.title
        notesArea.text = task.notes || ""
        dueField.text = dateText(new Date(task.due))
        priority = task.priority
        accountId = task.accountId
        accountCombo.currentIndex = accountIndex(accountId)
        priorityRow.current = priority
        errorText.text = ""
        shown = true
        titleField.forceActiveFocus()
    }

    function close() {
        shown = false
    }

    function save() {
        if (titleField.text.trim().length === 0) {
            errorText.text = "标题不能为空"
            return
        }
        const dueText = dueField.text.trim()
        const due = parseDate(dueText)
        if (dueText.length > 0 && !due) {
            errorText.text = "时间格式应为 YYYY-MM-DD HH:mm"
            return
        }
        const account = app.accounts[accountCombo.currentIndex]
        const targetAccount = account ? account.id : accountId
        if (editingId.length === 0) {
            const id = app.createTask(titleField.text, due ? due : new Date(NaN),
                                      notesArea.text, linkedMailId, priorityRow.current, targetAccount)
            if (id.length > 0)
                close()
        } else {
            const fields = {
                "title": titleField.text,
                "notes": notesArea.text,
                "due": due ? due : "",
                "priority": priorityRow.current,
                "accountId": targetAccount
            }
            if (app.updateTask(editingId, fields))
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
        width: 620
        height: 600
        anchors.centerIn: parent
        radius: 16
        color: "white"

        MouseArea { anchors.fill: parent }

        Text {
            x: 30
            y: 24
            text: root.editingId.length === 0 ? "新建待办" : "编辑待办"
            color: root.theme.text
            font.family: root.theme.fontFamily
            font.pixelSize: 21
            font.weight: Font.DemiBold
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

        Column {
            x: 30
            y: 78
            width: parent.width - 60
            spacing: 14

            Rectangle {
                width: parent.width
                height: 46
                radius: 9
                color: "#F4F7FC"
                border.width: 1
                border.color: titleField.activeFocus ? root.theme.brand : "#E4EAF3"

                TextField {
                    id: titleField
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 14
                    padding: 0
                    background: null
                    placeholderText: "待办标题"
                    placeholderTextColor: "#9AA4B3"
                    color: root.theme.text
                    selectionColor: root.theme.brand
                    selectedTextColor: "white"
                    font.family: root.theme.fontFamily
                    font.pixelSize: 15
                    verticalAlignment: TextInput.AlignVCenter
                }
            }

            Rectangle {
                width: parent.width
                height: 118
                radius: 9
                color: "#F4F7FC"
                border.width: 1
                border.color: notesArea.activeFocus ? root.theme.brand : "#E4EAF3"

                ScrollView {
                    anchors.fill: parent
                    anchors.margins: 10
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff

                    TextArea {
                        id: notesArea
                        width: card.width - 80
                        padding: 0
                        background: null
                        placeholderText: "备注（可选）"
                        placeholderTextColor: "#9AA4B3"
                        color: root.theme.text
                        selectionColor: root.theme.brand
                        selectedTextColor: "white"
                        font.family: root.theme.fontFamily
                        font.pixelSize: 14
                        wrapMode: TextEdit.Wrap
                    }
                }
            }

            Item {
                width: parent.width
                height: 44

                Rectangle {
                    width: 330
                    height: 44
                    radius: 9
                    color: "#F4F7FC"
                    border.width: 1
                    border.color: dueField.activeFocus ? root.theme.brand : "#E4EAF3"

                    Icon {
                        x: 13
                        anchors.verticalCenter: parent.verticalCenter
                        name: "clock"
                        size: 15
                        color: root.theme.textMuted
                        strokeWidth: 1.7
                    }

                    TextField {
                        id: dueField
                        anchors.left: parent.left
                        anchors.leftMargin: 38
                        anchors.right: parent.right
                        anchors.rightMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        height: parent.height
                        padding: 0
                        background: null
                        placeholderText: "截止时间：YYYY-MM-DD HH:mm"
                        placeholderTextColor: "#9AA4B3"
                        color: root.theme.text
                        selectionColor: root.theme.brand
                        selectedTextColor: "white"
                        font.family: root.theme.fontFamily
                        font.pixelSize: 14
                        verticalAlignment: TextInput.AlignVCenter
                    }
                }

                Row {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8

                    Repeater {
                        model: ["今天", "明天", "清除"]

                        Rectangle {
                            required property string modelData
                            width: 52
                            height: 30
                            radius: 8
                            color: quickMouse.containsMouse ? "#EDF2FA" : "#F7F9FC"

                            Text {
                                anchors.centerIn: parent
                                text: modelData
                                color: root.theme.textSecondary
                                font.family: root.theme.fontFamily
                                font.pixelSize: 12
                            }

                            MouseArea {
                                id: quickMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    const d = new Date()
                                    if (modelData === "今天") {
                                        d.setHours(18, 0, 0, 0)
                                        dueField.text = root.dateText(d)
                                    } else if (modelData === "明天") {
                                        d.setDate(d.getDate() + 1)
                                        d.setHours(9, 0, 0, 0)
                                        dueField.text = root.dateText(d)
                                    } else {
                                        dueField.text = ""
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Item {
                width: parent.width
                height: 38

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "优先级"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13
                }

                Row {
                    id: priorityRow
                    property int current: 1
                    x: 70
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8

                    Repeater {
                        model: ["低", "中", "高"]

                        Rectangle {
                            required property int index
                            required property string modelData
                            width: 58
                            height: 30
                            radius: 8
                            color: priorityRow.current === index
                                       ? (index === 2 ? "#D92D20" : root.theme.brand)
                                       : "#F4F7FC"

                            Text {
                                anchors.centerIn: parent
                                text: modelData
                                color: priorityRow.current === index ? "white" : root.theme.textSecondary
                                font.family: root.theme.fontFamily
                                font.pixelSize: 12
                            }

                            MouseArea {
                                anchors.fill: parent
                                cursorShape: Qt.PointingHandCursor
                                onClicked: priorityRow.current = index
                            }
                        }
                    }
                }
            }

            Item {
                width: parent.width
                height: 40

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "账户"
                    color: root.theme.textSecondary
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13
                }

                ComboBox {
                    id: accountCombo
                    x: 70
                    width: 240
                    height: 36
                    model: app.accounts
                    textRole: "name"
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13

                    background: Rectangle {
                        radius: 8
                        color: "#F4F7FC"
                        border.width: 1
                        border.color: "#E4EAF3"
                    }
                    contentItem: Text {
                        leftPadding: 12
                        text: accountCombo.displayText
                        color: root.theme.text
                        font.family: root.theme.fontFamily
                        font.pixelSize: 13
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                }

                Row {
                    visible: root.linkedMailId.length > 0
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6

                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: "mail-open"
                        size: 14
                        color: root.theme.brand
                        strokeWidth: 1.7
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "已关联邮件"
                        color: root.theme.brand
                        font.family: root.theme.fontFamily
                        font.pixelSize: 12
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
