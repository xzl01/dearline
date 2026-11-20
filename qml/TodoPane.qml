import QtQuick
import QtQuick.Controls

Rectangle {
    id: root

    property var theme
    property int filterMode: 0
    signal createRequested()
    signal editRequested(var task)

    width: 1480
    color: "#FBFCFE"

    readonly property var sourceTasks: app.tasks
    readonly property var shownTasks: {
        const out = []
        for (let i = 0; i < sourceTasks.length; ++i) {
            const t = sourceTasks[i]
            if (filterMode === 0 && t.completed)
                continue
            if (filterMode === 2 && !t.completed)
                continue
            out.push(t)
        }
        return out
    }

    Rectangle {
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: "#E8EDF5"
    }

    Item {
        id: header
        x: 48
        y: 30
        width: parent.width - 96
        height: 96

        Text {
            id: title
            text: "待办"
            color: theme.text
            font.family: theme.fontFamily
            font.pixelSize: 32
            font.weight: Font.Bold
        }

        Text {
            anchors.left: parent.left
            anchors.top: title.bottom
            anchors.topMargin: 10
            text: app.openTaskCount + " 项未完成 · " + store.currentAccountName
            color: theme.textMuted
            font.family: theme.fontFamily
            font.pixelSize: 14
        }

        Rectangle {
            id: newButton
            anchors.right: parent.right
            anchors.top: parent.top
            width: 138
            height: 44
            radius: 11
            color: newMouse.containsMouse ? theme.brandHover : theme.brand

            Row {
                anchors.centerIn: parent
                spacing: 8
                Icon { anchors.verticalCenter: parent.verticalCenter; name: "plus"; size: 16; color: "white"; strokeWidth: 2 }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "新建待办"
                    Accessible.role: Accessible.Button
                    Accessible.name: "新建待办"
                    Accessible.onPressAction: root.createRequested()
                    color: "white"
                    font.family: theme.fontFamily
                    font.pixelSize: 15
                    font.weight: Font.Medium
                }
            }

            MouseArea {
                id: newMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.createRequested()
            }
        }
    }

    Row {
        id: filters
        x: 48
        y: 126
        spacing: 30

        Repeater {
            model: ["未完成", "全部", "已完成"]

            Item {
                required property int index
                required property string modelData
                width: tabText.implicitWidth
                height: 40

                Accessible.role: Accessible.Button
                Accessible.name: modelData
                Accessible.onPressAction: root.filterMode = index

                Text {
                    id: tabText
                    anchors.centerIn: parent
                    text: modelData
                    color: root.filterMode === index ? theme.brand : theme.textSecondary
                    font.family: theme.fontFamily
                    font.pixelSize: 16
                    font.weight: root.filterMode === index ? Font.DemiBold : Font.Normal
                }

                Rectangle {
                    visible: root.filterMode === index
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 2
                    width: parent.width
                    height: 3
                    radius: 1.5
                    color: theme.brand
                }

                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.filterMode = index
                }
            }
        }
    }

    ListView {
        id: list
        x: 48
        y: 184
        width: Math.min(1100, parent.width - 96)
        height: parent.height - 214
        clip: true
        spacing: 8
        model: root.shownTasks
        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AsNeeded
            visible: list.count > 0
            width: 6
            contentItem: Rectangle {
                implicitWidth: 6
                radius: 3
                color: "#D5DBE5"
                opacity: 0.6
            }
        }

        delegate: Rectangle {
            required property var modelData
            width: list.width
            height: 78
            radius: 12
            color: cardMouse.containsMouse ? "#F5F8FD" : "#FFFFFF"
            border.width: 1
            border.color: "#ECF0F6"

            MouseArea {
                id: cardMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: root.editRequested(modelData)
            }

            Rectangle {
                id: checkbox
                x: 20
                anchors.verticalCenter: parent.verticalCenter
                width: 22
                height: 22
                radius: 7
                color: modelData.completed ? theme.brand : "transparent"
                border.width: modelData.completed ? 0 : 1.5
                border.color: "#C7CEDA"

                Icon {
                    anchors.centerIn: parent
                    visible: modelData.completed
                    name: "check"
                    size: 13
                    color: "white"
                    strokeWidth: 2.4
                }

                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -6
                    cursorShape: Qt.PointingHandCursor
                    onClicked: app.completeTask(modelData.id, !modelData.completed)
                }
            }

            Text {
                x: 58
                anchors.top: parent.top
                anchors.topMargin: 17
                width: parent.width - 220
                text: modelData.title
                elide: Text.ElideRight
                color: modelData.completed ? theme.textMuted : theme.text
                font.family: theme.fontFamily
                font.pixelSize: 17
                font.weight: Font.Medium
                font.strikeout: modelData.completed
            }

            Row {
                id: metaRow
                x: 58
                anchors.top: parent.top
                anchors.topMargin: 45
                spacing: 16

                Row {
                    visible: modelData.dueLabel.length > 0
                    spacing: 5
                    Icon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: "clock"
                        size: 13
                        color: modelData.overdue ? "#D92D20" : theme.textMuted
                        strokeWidth: 1.7
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.dueLabel
                        color: modelData.overdue ? "#D92D20" : theme.textMuted
                        font.family: theme.fontFamily
                        font.pixelSize: 13
                    }
                }

                Text {
                    visible: app.accounts.length > 1
                    text: modelData.accountName
                    color: theme.textMuted
                    font.family: theme.fontFamily
                    font.pixelSize: 13
                }

                Text {
                    id: mailLink
                    visible: modelData.mailId !== undefined && modelData.mailId.length > 0
                    width: 280
                    text: "邮件 · " + modelData.mailSubject
                    elide: Text.ElideRight
                    color: theme.brand
                    font.family: theme.fontFamily
                    font.pixelSize: 13

                    TapHandler {
                        onTapped: app.selectMail(modelData.mailId)
                    }
                }
            }

            Rectangle {
                visible: modelData.priority >= 2
                anchors.right: deleteButton.left
                anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                width: 8
                height: 8
                radius: 4
                color: "#D92D20"
            }

            Item {
                id: deleteButton
                anchors.right: parent.right
                anchors.rightMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                width: 28
                height: 28

                Icon {
                    anchors.centerIn: parent
                    name: "trash"
                    size: 14
                    color: deleteMouse.containsMouse ? "#D92D20" : "#B4BCC9"
                    strokeWidth: 1.7
                }

                MouseArea {
                    id: deleteMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: app.deleteTask(modelData.id)
                }
            }
        }
    }

    Column {
        anchors.centerIn: parent
        spacing: 12
        visible: root.shownTasks.length === 0

        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            name: "todo"
            size: 46
            color: "#B7C1D2"
            strokeWidth: 1.5
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.filterMode === 2 ? "还没有已完成的待办" : "没有待办"
            color: theme.textSecondary
            font.family: theme.fontFamily
            font.pixelSize: 18
            font.weight: Font.Medium
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "从邮件转换，或新建一条独立待办"
            color: theme.textMuted
            font.family: theme.fontFamily
            font.pixelSize: 13
        }
    }
}
