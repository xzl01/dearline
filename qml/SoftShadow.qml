import QtQuick

// 柔和阴影：用若干层向外扩散的半透明圆角矩形叠出近似高斯的效果。
// 之前用 Canvas + ctx.shadowBlur 实现，绘制一次要几秒（CPU 高斯模糊），
// 首帧会被拖到 6 秒以上；这里改成纯 Rectangle，GPU/软件渲染都很快。
Item {
    id: root

    property Item target: null
    property real radius: 16
    property real blur: 24
    property real offsetY: 8
    property color color: "#33000000"
    property color fillColor: "#FFFFFF"

    readonly property real padding: blur * 2 + Math.abs(offsetY)
    readonly property int layers: 20

    visible: target !== null
    anchors.fill: target
    anchors.margins: -padding

    Repeater {
        model: root.layers

        Rectangle {
            // index 0 是最外层（最大、最淡），逐层向卡片收拢。
            // frac 越接近 1 表示越靠外：外圈更淡，避免出现硬边。
            readonly property real frac: (index + 1) / root.layers
            readonly property real grow: root.blur * frac
            readonly property real alpha: root.color.a * 0.22 * (1 - frac) * (1 - frac)

            x: root.padding - grow
            y: root.padding - grow + root.offsetY
            width: Math.max(0, (root.target ? root.target.width : 0) + 2 * grow)
            height: Math.max(0, (root.target ? root.target.height : 0) + 2 * grow)
            radius: root.radius + grow
            color: Qt.rgba(root.color.r, root.color.g, root.color.b, alpha)
            antialiasing: true
        }
    }
}
