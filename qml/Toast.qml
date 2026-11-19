import QtQuick

Item {
    id: root

    property var theme
    property string text: ""
    property bool shown: false
    property bool undoable: false
    signal undoClicked()

    width: pill.width
    height: pill.height
    opacity: shown ? 1 : 0
    visible: opacity > 0.01
    y: shown ? 0 : 12

    Behavior on opacity { NumberAnimation { duration: 140 } }
    Behavior on y { NumberAnimation { duration: 140 } }

    SoftShadow {
        target: pill
        radius: 12
        blur: 18
        offsetY: 6
        color: "#55000000"
        fillColor: root.theme.dark
    }

    Rectangle {
        id: pill
        height: 46
        width: row.implicitWidth + 44
        radius: 12
        color: theme.dark

        Row {
            id: row
            anchors.centerIn: parent
            spacing: 18

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: root.text
                color: "#F3F5F9"
                font.family: root.theme.fontFamily
                font.pixelSize: 14
            }

            Rectangle {
                visible: root.undoable
                anchors.verticalCenter: parent.verticalCenter
                width: undoLabel.implicitWidth + 18
                height: 28
                radius: 7
                color: undoArea.containsMouse ? "#343A46" : "#2A303B"

                Text {
                    id: undoLabel
                    anchors.centerIn: parent
                    text: "撤销"
                    color: "#9DBBFF"
                    font.family: root.theme.fontFamily
                    font.pixelSize: 13
                    font.weight: Font.Medium
                }

                MouseArea {
                    id: undoArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.undoClicked()
                }
            }
        }
    }
}
