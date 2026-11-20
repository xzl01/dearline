import QtQuick

Item {
    id: root
    objectName: "mailListItem"

    property var theme
    property string mailId: ""
    property string avatarText: ""
    property string sender: ""
    property string subject: ""
    property string preview: ""
    property string time: ""
    property bool unread: false
    property bool starred: false
    property bool hasAttachment: false
    property int threadCount: 1
    property bool selected: false
    property bool failed: false
    // 列表滚动期间统一抑制 hover 高亮，避免滚动时指针下方连续多行
    // 来回 enter/exit 造成“两个相邻行同时高亮/闪烁”。
    property bool hoverSuppressed: false
    signal clicked()

    // 无障碍：列表行读出未读状态、发件人与主题。
    Accessible.role: Accessible.ListItem
    Accessible.name: (root.unread ? "未读，" : "") + root.sender + "，" + root.subject
    Accessible.description: root.preview
    Accessible.onPressAction: root.clicked()

    height: 112

    Rectangle {
        anchors.fill: parent
        // 即时切换：列表里 hover/选中都很快，做颜色动画反而会在相邻行之间
        // 出现“两行同时半高亮”的拖影。
        color: root.selected ? root.theme.listSelected
                             : ((mouse.containsMouse && !root.hoverSuppressed)
                                ? root.theme.rowHover : "transparent")
    }

    Rectangle {
        visible: root.selected
        x: 0
        y: 0
        width: 4
        height: parent.height
        radius: 2
        color: root.theme.brand
    }

    Rectangle {
        visible: root.unread
        x: 25
        y: 32
        width: 8
        height: 8
        radius: 4
        color: root.theme.brand
    }

    Avatar {
        x: 33
        y: 34
        theme: root.theme
        text: root.avatarText
        diameter: 44
    }

    Text {
        id: senderText
        x: 95
        y: 13
        width: Math.max(0, parent.width - 95 - 74)
        text: root.sender
        color: root.theme.text
        font.family: root.theme.fontFamily
        font.pixelSize: 18
        font.weight: root.unread ? Font.Bold : Font.Medium
        elide: Text.ElideRight
        maximumLineCount: 1
        clip: true
    }

    Text {
        anchors.right: parent.right
        anchors.rightMargin: 20
        y: 15
        width: 64
        text: root.time
        color: root.theme.textMuted
        font.family: root.theme.fontFamily
        font.pixelSize: 14
        horizontalAlignment: Text.AlignRight
        elide: Text.ElideLeft
        maximumLineCount: 1
        clip: true
    }

    Text {
        x: 95
        y: 41
        width: Math.max(0, parent.width - 95 - 22 - (root.threadCount > 1 ? 46 : 0))
        text: root.subject
        color: root.theme.text
        font.family: root.theme.fontFamily
        font.pixelSize: 18
        font.weight: Font.DemiBold
        elide: Text.ElideRight
        maximumLineCount: 1
        clip: true
    }

    Rectangle {
        visible: root.threadCount > 1
        anchors.right: parent.right
        anchors.rightMargin: 20
        y: 46
        width: 40
        height: 20
        radius: 6
        color: root.theme.brandSoft

        Text {
            anchors.centerIn: parent
            text: root.threadCount + " 封"
            color: root.theme.brandText
            font.family: root.theme.fontFamily
            font.pixelSize: 11
            font.weight: Font.Medium
        }
    }

    Text {
        x: 95
        y: 71
        width: Math.max(0, parent.width - 95 - (root.failed ? 96 : 24))
        text: root.preview
        color: "#6C7481"
        font.family: root.theme.fontFamily
        font.pixelSize: 14
        elide: Text.ElideRight
        maximumLineCount: 1
        clip: true
    }

    Rectangle {
        visible: root.failed
        anchors.right: parent.right
        anchors.rightMargin: 20
        y: 70
        width: 64
        height: 18
        radius: 6
        color: "#FDF0EE"
        border.width: 1
        border.color: "#F2CCC7"

        Text {
            anchors.centerIn: parent
            text: "发送失败"
            color: "#B42318"
            font.family: root.theme.fontFamily
            font.pixelSize: 11
            font.weight: Font.Medium
        }
    }

    Rectangle {
        anchors.left: parent.left
        anchors.leftMargin: 20
        anchors.right: parent.right
        anchors.rightMargin: 20
        anchors.bottom: parent.bottom
        height: 1
        color: "#F0F2F6"
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
