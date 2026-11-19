import QtQuick
import QtQuick.Controls

Popup {
    id: root

    property var theme
    property var items: []
    property var anchorItem: null

    width: 200
    padding: 6
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    background: Rectangle {
        radius: 10
        color: "#FFFFFF"
        border.width: 1
        border.color: "#E4E8F0"
    }

    function showAt(item) {
        anchorItem = item
        const p = item.mapToItem(root.parent, 0, item.height + 6)
        x = Math.min(p.x, root.parent.width - width - 8)
        y = p.y
        open()
    }

    contentItem: Column {
        spacing: 2
        Repeater {
            model: root.items
            delegate: Rectangle {
                required property var modelData
                width: root.width - 12
                height: 38
                radius: 7
                color: rowMouse.containsMouse ? "#F2F5FB" : "transparent"

                Text {
                    x: 12
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.label
                    color: modelData.danger ? "#D92D20" : root.theme.text
                    font.family: root.theme.fontFamily
                    font.pixelSize: 14
                }

                Icon {
                    visible: modelData.checked === true
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    name: "check"
                    size: 14
                    color: root.theme.brand
                    strokeWidth: 2
                }

                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        root.close()
                        if (modelData.action)
                            modelData.action()
                    }
                }
            }
        }
    }
}
