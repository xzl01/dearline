import QtQuick
import QtQuick.Shapes
import "IconPaths.js" as IconPaths

Item {
    id: root

    property string name: "circle"
    property color color: "#0B0F17"
    property real size: 20
    property real strokeWidth: 1.7
    property bool filled: false

    width: size
    height: size
    implicitWidth: size
    implicitHeight: size

    Shape {
        width: 24
        height: 24
        scale: root.size / 24
        transformOrigin: Item.TopLeft
        layer.enabled: false

        ShapePath {
            strokeColor: root.filled ? "transparent" : root.color
            strokeWidth: root.filled ? 0 : root.strokeWidth
            fillColor: root.filled ? root.color : "transparent"
            capStyle: ShapePath.RoundCap
            joinStyle: ShapePath.RoundJoin
            PathSvg { path: IconPaths.path(root.name) }
        }
    }
}
