import QtQuick

Canvas {
    id: plot
    property var points: []
    property color ink
    property color rule
    property color accent
    property string fontFamily: "Manrope"
    onPointsChanged: requestPaint()
    onInkChanged: requestPaint()
    onRuleChanged: requestPaint()
    onAccentChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    function degree(row) {
        const v = row.temperatureC
        return typeof v === "number" && Number.isFinite(v) ? v : null
    }

    onPaint: {
        const c = getContext("2d")
        c.reset()
        c.font = "13px " + fontFamily
        const values = points.map(degree).filter(value => value !== null)
        if (values.length === 0) {
            c.fillStyle = ink
            c.fillText("時間別気温を取得できません", 15, 26)
            return
        }

        const min = Math.floor(Math.min.apply(null, values))
        const max = Math.max(min + 2, Math.ceil(Math.max.apply(null, values)))
        const left = 42, right = width - 8, top = 14, bottom = height - 26
        const scaleX = (right - left) / Math.max(points.length - 1, 1)
        const scaleY = (bottom - top) / (max - min)
        c.lineWidth = 1
        for (let i = 0; i <= 3; ++i) {
            const y = top + (bottom - top) * i / 3
            c.strokeStyle = rule
            c.beginPath()
            c.moveTo(left, y)
            c.lineTo(right, y)
            c.stroke()
            c.fillStyle = ink
            c.fillText(String(Math.round(max - i * (max - min) / 3)) + "°", 1, y + 4)
        }
        let previous = null
        for (let i = 0; i < points.length; ++i) {
            const v = degree(points[i])
            if (v === null) {
                previous = null
                continue
            }
            const x = left + i * scaleX, y = bottom - (v - min) * scaleY
            if (previous !== null) {
                const dx = x - previous.x, dy = y - previous.y
                const distance = Math.hypot(dx, dy)
                c.lineWidth = 1.7
                c.strokeStyle = accent
                for (let segment = 0; segment < distance; segment += 13) {
                    const a = segment / distance, b = Math.min(segment + 7, distance) / distance
                    c.beginPath()
                    c.moveTo(previous.x + a * dx, previous.y + a * dy)
                    c.lineTo(previous.x + b * dx, previous.y + b * dy)
                    c.stroke()
                }
            }
            c.fillStyle = accent
            c.beginPath()
            c.arc(x, y, 2.5, 0, Math.PI * 2)
            c.fill()
            previous = {x: x, y: y}
            const time = points[i].time || points[i].observedAtUtc || ""
            if (time.length > 10 && (i % 2 === 0 || i === points.length - 1)) {
                c.fillStyle = ink
                c.fillText(time.substring(11, 16), Math.max(left - 10, Math.min(right - 32, x - 14)), height - 3)
            }
        }
    }
}
