import QtQuick
import QtQuick.Controls

Rectangle {
    id: root

    property var theme
    width: 420
    visible: app.agentPanelVisible
    opacity: app.agentPanelVisible ? 1 : 0
    x: app.agentPanelVisible ? parent.width - width : parent.width
    z: 80
    color: "#FFFFFF"

    Behavior on x { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
    Behavior on opacity { NumberAnimation { duration: 150 } }

    Rectangle {
        width: 1
        height: parent.height
        color: "#E6EAF2"
    }

    Text {
        x: 26
        y: 24
        text: "Agent"
        color: root.theme.text
        font.family: root.theme.fontFamily
        font.pixelSize: 22
        font.weight: Font.Bold
    }

    Text {
        x: 26
        y: 57
        text: "与界面共享同一套操作，任何修改都可以撤销"
        color: root.theme.textMuted
        font.family: root.theme.fontFamily
        font.pixelSize: 13
    }

    Item {
        id: closeBtn
        anchors.right: parent.right
        anchors.rightMargin: 20
        anchors.top: parent.top
        anchors.topMargin: 20
        width: 32
        height: 32

        Icon {
            anchors.centerIn: parent
            name: "x"
            Accessible.role: Accessible.Button
            Accessible.name: "关闭"
            Accessible.onPressAction: app.setAgentPanelVisible(false)
            size: 17
            color: "#6B7383"
            strokeWidth: 1.8
        }

        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: app.setAgentPanelVisible(false)
        }
    }

    Rectangle {
        x: 20
        y: 92
        width: parent.width - 40
        height: 112
        radius: 12
        color: "#F6F9FF"
        border.width: 1
        border.color: "#E4EBF8"

        Rectangle {
            id: statusDot
            x: 16
            y: 16
            width: 8
            height: 8
            radius: 4
            color: agentServer.clientCount > 0 ? "#12B76A" : "#C4CBD8"
        }

        Text {
            x: 32
            y: 10
            text: agentServer.clientCount > 0 ? "已连接 · " + agentServer.clientCount + " 个客户端" : "等待 agent 连接"
            color: root.theme.text
            font.family: root.theme.fontFamily
            font.pixelSize: 14
            font.weight: Font.Medium
        }

        Text {
            x: 16
            y: 40
            width: parent.width - 80
            text: agentServer.socketPath
            color: root.theme.textMuted
            font.family: root.theme.monoFontFamily
            font.pixelSize: 11
            elide: Text.ElideMiddle
        }

        Rectangle {
            x: 16
            y: 66
            width: parent.width - 32
            height: 30
            radius: 6
            color: "#FFFFFF"
            border.width: 1
            border.color: "#E6ECF7"

            Text {
                x: 10
                anchors.verticalCenter: parent.verticalCenter
                text: "dearline-cli list --folder inbox"
                color: "#334155"
                font.family: root.theme.monoFontFamily
                font.pixelSize: 11
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    app.copyToClipboard("dearline-cli list --folder inbox")
                    app.showToast("已复制命令", false)
                }
            }
        }
    }

    Text {
        x: 20
        y: 224
        text: "最近操作"
        color: root.theme.textSecondary
        font.family: root.theme.fontFamily
        font.pixelSize: 14
        font.weight: Font.Medium
    }

    ListView {
        id: activityList
        x: 0
        y: 252
        width: parent.width
        height: parent.height - 272
        clip: true
        spacing: 0
        model: app.activities
        boundsBehavior: Flickable.StopAtBounds

        delegate: Item {
            required property var modelData
            width: activityList.width
            height: 62

            Rectangle {
                x: 20
                y: 14
                width: 3
                height: parent.height - 28
                radius: 1.5
                color: modelData.actor === "agent" ? root.theme.brand : "#D7DDE8"
            }

            Text {
                x: 36
                y: 10
                text: modelData.summary
                width: parent.width - 60
                color: root.theme.text
                font.family: root.theme.fontFamily
                font.pixelSize: 14
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
            }

            Text {
                x: 36
                y: 36
                text: modelData.time + " · " + (modelData.actor === "agent" ? "Agent" : "你")
                color: root.theme.textMuted
                font.family: root.theme.fontFamily
                font.pixelSize: 12
            }

            Rectangle {
                anchors.bottom: parent.bottom
                x: 36
                width: parent.width - 56
                height: 1
                color: "#F1F3F7"
            }
        }

        Text {
            anchors.centerIn: parent
            visible: activityList.count === 0
            text: "还没有操作记录"
            color: root.theme.textMuted
            font.family: root.theme.fontFamily
            font.pixelSize: 13
        }
    }
}
