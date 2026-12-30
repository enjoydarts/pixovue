import QtQuick

Canvas {
    id: series

    property var points: []
    property color ink
    property color rule
    property color accent
    property bool logarithmic: false
    property real gapMs: 0
    property string unit: ""

    onPointsChanged: requestPaint()
    onInkChanged: requestPaint()
    onRuleChanged: requestPaint()
    onAccentChanged: requestPaint()
    onLogarithmicChanged: requestPaint()
    onGapMsChanged: requestPaint()
    onUnitChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    function ordinate(value) {
        if (typeof value !== "number" || !Number.isFinite(value) || (logarithmic && value <= 0)) return null
        return logarithmic ? Math.log10(value) : value
    }

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        const known = points.filter(p => ordinate(p.value) !== null && Number.isFinite(Date.parse(p.time)))
        if (!known.length || width <= 70 || height <= 50) return
        const left = 64, right = width - 28, top = 16, bottom = height - 38
        const values = known.map(p => ordinate(p.value))
        const low = Math.min(...values), high = Math.max(...values)
        const min = low === high ? low - 1 : low, max = low === high ? high + 1 : high
        const first = Math.min(...known.map(p => Date.parse(p.time)))
        const last = Math.max(...known.map(p => Date.parse(p.time)))
        const xAt = time => first === last ? (right + left) / 2 : left + (right - left) * (time - first) / (last - first)
        const yAt = value => bottom - (bottom - top) * (value - min) / (max - min)
        ctx.font = "14px Manrope"
        ctx.lineWidth = 1
        ctx.strokeStyle = rule
        ctx.fillStyle = ink
        for (let step = 0; step <= 3; ++step) {
            const value = min + (max - min) * step / 3
            const y = yAt(value)
            ctx.beginPath()
            ctx.moveTo(left, y)
            ctx.lineTo(right, y)
            ctx.stroke()
            ctx.fillText(logarithmic ? Math.pow(10, value).toExponential(1) :
                Number(value.toPrecision(3)).toString(), 4, y + 4)
        }
        ctx.fillText(unit, 4, height - 10)
        ctx.textAlign = "left"
        ctx.fillText(sceneState.localLabel(new Date(first).toISOString()), left, height - 10)
        if (first !== last) {
            ctx.textAlign = "right"
            ctx.fillText(sceneState.localLabel(new Date(last).toISOString()), right, height - 10)
        }

        let previous = null
        ctx.lineWidth = 2
        ctx.strokeStyle = accent
        ctx.fillStyle = accent
        for (const sample of points) {
            const value = ordinate(sample.value), time = Date.parse(sample.time)
            if (value === null || !Number.isFinite(time)) {
                previous = null
                continue
            }
            const x = xAt(time), y = yAt(value)
            if (previous && time > previous.time && (!gapMs || time - previous.time <= gapMs)) {
                const pieces = sample.forecast ? 8 : 1
                for (let piece = 0; piece < pieces; piece += sample.forecast ? 2 : 1) {
                    const a = piece / pieces, b = (piece + 1) / pieces
                    ctx.beginPath()
                    ctx.moveTo(previous.x + (x - previous.x) * a, previous.y + (y - previous.y) * a)
                    ctx.lineTo(previous.x + (x - previous.x) * b, previous.y + (y - previous.y) * b)
                    ctx.stroke()
                }
            }
            ctx.beginPath()
            ctx.arc(x, y, 3, 0, Math.PI * 2)
            ctx.fill()
            previous = {x, y, time}
        }
    }
}
