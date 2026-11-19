import QtQuick

Rectangle {
    id: root

    property var theme
    property string fileName: ""
    property string fileSize: ""
    property string mailId: ""
    property int attachmentIndex: 0

    width: 445
    height: 86
    radius: 10
    color: "#FFFFFF"
    border.width: 1
    border.color: "#E5E8EF"

    Rectangle {
        x: 20
        anchors.verticalCenter: parent.verticalCenter
        width: 38
        height: 44
        radius: 4
        color: "transparent"

        Icon {
            anchors.centerIn: parent
            name: "pdf"
            size: 34
            color: "#E0303B"
            strokeWidth: 1.5
        }
    }

    Text {
        x: 72
        y: 17
        width: parent.width - 88
        text: root.fileName
        color: root.theme.text
        font.family: root.theme.fontFamily
        font.pixelSize: 19
        font.weight: Font.Medium
        elide: Text.ElideMiddle
    }

    Text {
        x: 72
        y: 45
        text: root.fileSize
        color: root.theme.textMuted
        font.family: root.theme.fontFamily
        font.pixelSize: 13
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: app.openAttachment(root.mailId, root.attachmentIndex)
    }
}
