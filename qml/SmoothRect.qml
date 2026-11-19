import QtQuick

Item {
    id: root

    property color color: "#FFFFFF"
    property color borderColor: "transparent"
    property real borderWidth: 0
    property real radius: 12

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
            const w = width
            const h = height
            const b = Math.max(0, root.borderWidth)
            const r = Math.max(0, Math.min(root.radius, Math.min(w, h) / 2))

            function rounded(x, y, ww, hh, rr) {
                if (ww <= 0 || hh <= 0)
                    return
                rr = Math.max(0, Math.min(rr, Math.min(ww, hh) / 2))
                ctx.beginPath()
                ctx.moveTo(x + rr, y)
                ctx.lineTo(x + ww - rr, y)
                ctx.quadraticCurveTo(x + ww, y, x + ww, y + rr)
                ctx.lineTo(x + ww, y + hh - rr)
                ctx.quadraticCurveTo(x + ww, y + hh, x + ww - rr, y + hh)
                ctx.lineTo(x + rr, y + hh)
                ctx.quadraticCurveTo(x, y + hh, x, y + hh - rr)
                ctx.lineTo(x, y + rr)
                ctx.quadraticCurveTo(x, y, x + rr, y)
                ctx.closePath()
            }

            if (b > 0 && root.borderColor.a > 0) {
                ctx.fillStyle = css(root.borderColor)
                rounded(0, 0, w, h, r)
                ctx.fill()
                ctx.fillStyle = css(root.color)
                rounded(b, b, w - 2 * b, h - 2 * b, r - b)
                ctx.fill()
            } else {
                ctx.fillStyle = css(root.color)
                rounded(0, 0, w, h, r)
                ctx.fill()
            }
        }
    }

    onColorChanged: canvas.requestPaint()
    onBorderColorChanged: canvas.requestPaint()
    onBorderWidthChanged: canvas.requestPaint()
    onRadiusChanged: canvas.requestPaint()
    onWidthChanged: canvas.requestPaint()
    onHeightChanged: canvas.requestPaint()
}
