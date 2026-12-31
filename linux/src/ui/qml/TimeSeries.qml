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
        const values = known.map(p => ordinate(p.value))
        const low = Math.min(...values), high = Math.max(...values)
        const min = low === high ? low - 1 : low, max = low === high ? high + 1 : high
        const first = Math.min(...known.map(p => Date.parse(p.time)))
        const last = Math.max(...known.map(p => Date.parse(p.time)))

        // A reading taken at midnight is still a timed observation.
        const calendarDates = known.every(p => p.calendarDate === true)
        const timeLabel = time => {
            const iso = new Date(time).toISOString()
            return calendarDates ? iso.slice(0, 10) : sceneState.localLabel(iso)
        }

        const tickStep = (max - min) / 3
        const decimals = Math.max(0, Math.ceil(-Math.log10(tickStep)))
        const magnitude = Math.max(Math.abs(min), Math.abs(max))
        const scientificDigits = Math.min(16, Math.max(1, Math.ceil(Math.log10(magnitude / tickStep))))
        const tickValues = [min, min + tickStep, max - tickStep, max]
        const tickLabels = tickValues.map(value => logarithmic ? Math.pow(10, value).toExponential(1) :
            decimals > 6 || magnitude >= 1e9 ? value.toExponential(scientificDigits) : value.toFixed(decimals))

        ctx.font = "14px Manrope"
        const labelWidth = Math.max(...tickLabels.map(label => ctx.measureText(label).width))
        const left = Math.max(64, Math.ceil(labelWidth) + 14), right = width - 28
        const top = unit ? 34 : 16, bottom = height - 38
        if (left >= right || top >= bottom) return
        const xAt = time => first === last ? (right + left) / 2 : left + (right - left) * (time - first) / (last - first)
        const yAt = value => bottom - (bottom - top) * (value - min) / (max - min)
        ctx.lineWidth = 1
        ctx.strokeStyle = rule
        ctx.fillStyle = ink
        ctx.textAlign = "right"
        for (let step = 0; step < tickValues.length; ++step) {
            const y = yAt(tickValues[step])
            ctx.beginPath()
            ctx.moveTo(left, y)
            ctx.lineTo(right, y)
            ctx.stroke()
            ctx.fillText(tickLabels[step], left - 8, y + 4)
        }
        ctx.textAlign = "left"
        if (unit) ctx.fillText(unit, 4, 14)
        const startLabel = timeLabel(first)
        if (first === last) {
            ctx.textAlign = "center"
            ctx.fillText(startLabel, xAt(first), height - 10)
        } else {
            const endLabel = timeLabel(last)
            ctx.fillText(startLabel, left, height - 10)
            if (ctx.measureText(startLabel).width + ctx.measureText(endLabel).width + 8 <= right - left) {
                ctx.textAlign = "right"
                ctx.fillText(endLabel, right, height - 10)
            }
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
