import QtQuick

// Labels are native Text in the same column as their points (WeatherFace).
Canvas {
    id: plot
    property var points: []
    property color accent
    property color background
    onPointsChanged: requestPaint()
    onAccentChanged: requestPaint()
    onBackgroundChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    onPaint: {
        const c = getContext("2d")
        c.reset()
        const values = points.map(row => row.temperatureC).filter(Number.isFinite)
        if (!values.length || width < 1 || height < 20) return
        const low = Math.min(...values), high = Math.max(...values)
        const span = Math.max(2, high - low)
        const offset = (low + high) * 0.5
        c.strokeStyle = accent
        c.lineWidth = 3
        c.lineCap = "round"
        let prev = null
        for (let i = 0; i < points.length; ++i) {
            const row = points[i], v = row.temperatureC
            if (!Number.isFinite(v)) { prev = null; continue }
            const x = (i + 0.5) * width / points.length
            const y = height * 0.5 - (v - offset) / span * (height - 20)
            const t = Date.parse(row.time || row.observedAtUtc || "")
            if (prev && t > prev.t && t - prev.t <= 5400000) {
                const dx = x - prev.x, dy = y - prev.y
                const steps = Math.max(1, Math.round(Math.hypot(dx, dy) / 18))
                c.beginPath()
                for (let j = 0; j < steps; ++j) {
                    c.moveTo(prev.x + dx*j/steps, prev.y + dy*j/steps)
                    c.lineTo(prev.x + dx*(j+0.48)/steps, prev.y + dy*(j+0.48)/steps)
                }
                c.stroke()
            }
            prev = {x,y,t}
        }
        for (let i = 0; i < points.length; ++i) {
            const v = points[i].temperatureC
            if (!Number.isFinite(v)) continue
            const x = (i + 0.5) * width / points.length
            const y = height * 0.5 - (v - offset) / span * (height - 20)
            c.fillStyle = background
            c.beginPath()
            c.arc(x, y, 6, 0, 2*Math.PI)
            c.fill()
            c.stroke()
        }
    }
}
