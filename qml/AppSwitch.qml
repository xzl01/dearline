import QtQuick

// 与设计稿一致的开关：圆角药丸 + 白色滑块，替代 DTK 默认样式。
Item {
    id: root

    property var theme
    property bool checked: false
    property string accessibleName: ""

    signal toggled(bool checked)
    signal checkedChangeRequested(bool checked)

    width: 44
    height: 24

    Accessible.role: Accessible.CheckBox
    Accessible.name: root.accessibleName
    Accessible.checkable: true
    Accessible.checked: root.checked
    Accessible.onPressAction: root.checked = !root.checked

    Rectangle {
        id: track
        anchors.fill: parent
        radius: height / 2
        color: root.checked ? (root.theme ? root.theme.brand : "#1552E8") : "#D8DEE8"

        Behavior on color {
            ColorAnimation { duration: 140; easing.type: Easing.OutCubic }
        }
    }

    Rectangle {
        id: knob
        width: 20
        height: 20
        radius: 10
        y: 2
        x: root.checked ? root.width - width - 2 : 2
        color: "#FFFFFF"

        Behavior on x {
            NumberAnimation { duration: 140; easing.type: Easing.OutCubic }
        }

        // 轻阴影，避免滑块和轨道糊在一起
        Rectangle {
            anchors.fill: parent
            anchors.margins: -1
            radius: 11
            color: "#1F000000"
            z: -1
        }
    }

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.checked = !root.checked
    }
}
