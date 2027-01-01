import QtQuick

Canvas {
    id: icon
    property string condition: ""
    property color muted: "#BEC4C2"
    property color accent: "#A7CDD7"
    property color sunshine: "#D8B68F"
    readonly property string meaning: condition.trim().toLowerCase()
    onMeaningChanged: requestPaint()
    onMutedChanged: requestPaint()
    onAccentChanged: requestPaint()
    onSunshineChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()

    onPaint: {
        const c = getContext("2d")
        c.reset()
        if (!meaning || ["—","unknown","天候不明"].includes(meaning)) return
        c.scale(width / 64, height / 64)
        c.lineWidth = width >= 100 ? 1.8 : 2.8
        c.lineJoin = "round"
        c.lineCap = "round"
        function stroke(x1,y1,x2,y2) {
            c.beginPath()
            c.moveTo(x1,y1)
            c.lineTo(x2,y2)
            c.stroke()
        }
        if (/晴|^clear$|^sunny$/.test(meaning)) {
            c.fillStyle = sunshine
            c.strokeStyle = sunshine
            c.beginPath()
            c.arc(32,32,15,0,Math.PI*2)
            c.fill()
            for (let i = 0; i < 12; ++i) {
                const a = i * Math.PI/6, x = Math.cos(a), y = Math.sin(a)
                const r = i%3 === 0 ? 29 : 26.5
                stroke(32+21*x,32+21*y,32+r*x,32+r*y)
            }
            return
        }
        if (/霧|fog|mist/.test(meaning)) {
            c.strokeStyle = muted
            stroke(12,22,46,22)
            stroke(20,32,55,32)
            stroke(9,42,42,42)
            return
        }
        const snow = /雪|snow/.test(meaning)
        const rain = /雨|rain|shower|drizzle/.test(meaning)
        const lightning = /雷|thunder/.test(meaning)
        c.fillStyle = muted
        c.translate(0, snow || rain || lightning ? -4 : 2)
        c.beginPath()
        c.moveTo(18,43)
        c.bezierCurveTo(3,43,4,22,18,22)
        c.bezierCurveTo(23,7,45,10,46,27)
        c.bezierCurveTo(58,26,60,43,47,43)
        c.closePath()
        c.fill()
        c.strokeStyle = lightning ? sunshine : accent
        if (lightning) {
            c.beginPath()
            c.moveTo(34,46)
            c.lineTo(29,52)
            c.lineTo(35,52)
            c.lineTo(30,59)
            c.stroke()
        } else if (snow || rain) {
            for (const x of [22,32,42]) {
                if (snow) {
                    c.fillStyle = accent
                    c.beginPath()
                    c.arc(x,x === 32 ? 55 : 50,2,0,2*Math.PI)
                    c.fill()
                } else stroke(x+1,48,x-2,x === 32 ? 58 : 54)
            }
        }
    }
}
