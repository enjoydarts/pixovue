import QtQuick

Canvas {
    id: icon
    property string condition: ""
    property color muted: "#ABBBC7"
    property color accent: "#8BC8F4"
    property color sunshine: "#F1C77B"
    property string meaning: condition.trim()
    onMeaningChanged: requestPaint()
    onMutedChanged: requestPaint()
    onAccentChanged: requestPaint()
    onSunshineChanged: requestPaint()
    onPaint: {
        const c = getContext("2d")
        c.reset()
        c.scale(width / 64, height / 64)
        const weather = meaning.toLowerCase()
        const sunny = /晴|^clear$|^sunny$/.test(weather)
        const snow = /雪|snow/.test(weather)
        const rainy = /雨|rain|shower|drizzle|thunder/.test(weather)
        if (sunny) {
            c.fillStyle = sunshine
            c.beginPath()
            c.arc(32, 32, 14, 0, Math.PI * 2)
            c.fill()
            c.strokeStyle = sunshine
            c.lineWidth = 2.4
            for (let i = 0; i < 8; ++i) {
                const a = i * Math.PI / 4
                c.beginPath()
                c.moveTo(32 + 21 * Math.cos(a), 32 + 21 * Math.sin(a))
                c.lineTo(32 + 28 * Math.cos(a), 32 + 28 * Math.sin(a))
                c.stroke()
            }
        } else if (weather.length > 0 && weather !== "—" && weather !== "unknown" && weather !== "天候不明") {
            c.fillStyle = muted
            // Separate fills keep overlapping arcs opaque on Qt's raster backend.
            for (const arc of [[21, 33, 9], [31, 28, 13], [45, 34, 8]]) {
                c.beginPath()
                c.arc(arc[0], arc[1], arc[2], 0, Math.PI * 2)
                c.fill()
            }
            c.fillRect(19, 32, 29, 10)
            if (rainy || snow) {
                c.strokeStyle = accent
                c.lineWidth = 2.6
                for (let x = 23; x <= 43; x += 10) {
                    c.beginPath()
                    c.moveTo(x, 46)
                    c.lineTo(x - 3, snow ? 49 : 54)
                    c.stroke()
                }
            }
        }
    }
}
