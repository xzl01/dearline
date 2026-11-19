import QtQuick
import QtQuick.Controls

// 应用统一的菜单浮层：圆角卡片 + 柔和阴影 + 36px 行高。
// 不再依赖 DTK 的 Menu 样式，Linux 与 macOS 表现一致。
Popup {
    id: menu

    property var theme
    property int preferredWidth: 220

    function showAt(item) {
        if (!item)
            return
        const target = menu.parent ? menu.parent : null
        const p = target ? item.mapToItem(target, 0, item.height + 6)
                         : item.mapToItem(null, 0, item.height + 6)
        menu.x = Math.round(p.x)
        menu.y = Math.round(p.y)
        menu.open()
    }

    function showAtPoint(px, py) {
        menu.x = Math.round(px)
        menu.y = Math.round(py)
        menu.open()
    }

    // 20 = 8 的阴影留白 + 12 的卡片内边距
    padding: 20
    margins: 0
    closePolicy: Popup.CloseOnPressOutside | Popup.CloseOnEscape
    width: Math.max(preferredWidth, contentItem.implicitWidth + 40)
    height: contentItem.implicitHeight + 40

    background: Item {
        // 几层渐隐圆角矩形代替模糊，打开菜单不会卡顿。
        Repeater {
            model: 4

            Rectangle {
                anchors.fill: card
                anchors.margins: -(index + 1) * 1.5
                radius: 10 + (index + 1) * 1.5
                color: Qt.rgba(0.04, 0.06, 0.10, 0.05)
                antialiasing: true
            }
        }

        Rectangle {
            id: card
            anchors.fill: parent
            anchors.margins: 8
            radius: 10
            color: "white"
            border.width: 1
            border.color: "#E6EAF2"
        }
    }

    contentItem: Column {
        spacing: 2
    }
}
