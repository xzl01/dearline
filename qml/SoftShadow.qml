import QtQuick

Item {
    id: root

    property Item target: null
    property real radius: 16
    property real blur: 24
    property real offsetY: 8
    property color color: "#33000000"
    property color fillColor: "#FFFFFF"

    readonly property real padding: blur * 2 + Math.abs(offsetY)

    anchors.fill: target
    anchors.margins: -padding

    function css(c) {
        return "rgba(" + Math.round(c.r * 255) + "," + Math.round(c.g * 255) + ","
                + Math.round(c.b * 255) + "," + c.a + ")"
    }

    Canvas {
        id: canvas
        anchors.fill: parent
        antialiasing: true

        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            if (!root.target)
                return
            const p = root.padding
            const w = root.target.width
            const h = root.target.height
            const r = Math.max(0, Math.min(root.radius, Math.min(w, h) / 2))

            ctx.shadowColor = root.css(root.color)
            ctx.shadowBlur = root.blur
            ctx.shadowOffsetY = root.offsetY
            ctx.fillStyle = root.css(root.fillColor)

            ctx.beginPath()
            ctx.moveTo(p + r, p)
            ctx.lineTo(p + w - r, p)
            ctx.quadraticCurveTo(p + w, p, p + w, p + r)
            ctx.lineTo(p + w, p + h - r)
            ctx.quadraticCurveTo(p + w, p + h, p + w - r, p + h)
            ctx.lineTo(p + r, p + h)
            ctx.quadraticCurveTo(p, p + h, p, p + h - r)
            ctx.lineTo(p, p + r)
            ctx.quadraticCurveTo(p, p, p + r, p)
            ctx.closePath()
            ctx.fill()
        }
    }

    onWidthChanged: canvas.requestPaint()
    onHeightChanged: canvas.requestPaint()
    onBlurChanged: canvas.requestPaint()
    onRadiusChanged: canvas.requestPaint()
    onOffsetYChanged: canvas.requestPaint()
    onColorChanged: canvas.requestPaint()
    onFillColorChanged: canvas.requestPaint()
}
