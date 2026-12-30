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
        } else if (weather.length > 0 && weather !== "—") {
            c.fillStyle = muted
            c.beginPath()
            c.arc(21, 33, 9, 0, Math.PI * 2)
            c.arc(31, 28, 13, 0, Math.PI * 2)
            c.arc(45, 34, 8, 0, Math.PI * 2)
            c.rect(19, 32, 29, 10)
            c.fill()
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
