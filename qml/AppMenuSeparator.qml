import QtQuick

Item {
    property var theme

    height: 9
    width: parent ? parent.width : 0

    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        x: 4
        width: parent.width - 8
        height: 1
        color: "#EDF0F5"
    }
}
