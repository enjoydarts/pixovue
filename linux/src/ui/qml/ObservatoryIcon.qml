import QtQuick

Item {
    id: icon
    required property var t
    required property string kind
    required property bool night
    readonly property string meaning: kind.trim().toLowerCase()
    readonly property bool known: /晴|clear|sunny|雨|rain|shower|drizzle|曇|くもり|cloud|雪|snow|雷|thunder|fog|mist|霧/.test(meaning)
    Accessible.role: Accessible.Graphic
    Accessible.name: kind || "天候不明"
    onMeaningChanged: drawing.requestPaint()
    onNightChanged: drawing.requestPaint()
    onTChanged: drawing.requestPaint()
    Canvas {
        id: drawing
        width: parent.width * 2
        height: parent.height * 2
        transformOrigin: Item.TopLeft
        scale: 0.5
        onPaint: {
            const c = getContext("2d")
            c.reset()
            if (!icon.known) return
            c.scale(width / 80, height / 80)
            c.translate(40, 40)
            c.lineJoin = "round"
            c.lineCap = "round"
            function line(x, y, u, v, weight) {
                c.beginPath()
                c.lineWidth = weight
                c.moveTo(x, y)
                c.lineTo(u, v)
                c.stroke()
            }
            const m = icon.meaning
            c.lineWidth = 3
            if (/晴|clear|sunny/.test(m)) {
                c.strokeStyle = icon.t.accent
                c.beginPath()
                if (icon.night) {
                    c.moveTo(13, -32)
                    c.bezierCurveTo(-44,-40,-46,40,13,32)
                    c.bezierCurveTo(-10,16,-10,-16,13,-32)
                    c.stroke()
                    line(27,-23,27,-11,2.1)
                    line(21,-17,33,-17,2.1)
                } else {
                    c.arc(0,0,19,0,2*Math.PI)
                    c.stroke()
                    for (let i = 0; i < 12; ++i) {
                        c.rotate(Math.PI / 6)
                        line(0,-27,0,-35,3)
                    }
                }
                return
            }
            c.strokeStyle = icon.t.muted
            if (/霧|fog|mist/.test(m)) {
                line(-28,-14,17,-14,3)
                line(-19,0,31,0,3)
                line(-28,14,17,14,3)
                return
            }
            c.beginPath()
            c.moveTo(-19,17)
            c.bezierCurveTo(-39,17,-41,-8,-26,-9)
            c.bezierCurveTo(-25,-35,6,-39,13,-18)
            c.lineTo(15,-15)
            c.bezierCurveTo(39,-18,43,17,19,17)
            c.closePath()
            c.stroke()
            if (/雷|thunder/.test(m)) {
                c.strokeStyle = icon.t.accent
                line(5,20,-4,28,3)
                line(-4,28,4,28,3)
                line(4,28,-4,36,3)
            } else if (/雪|snow/.test(m)) {
                for (let x of [-18,0,18]) {
                    line(x-5,30,x+5,30,2)
                    line(x,25,x,35,2)
                }
            } else if (/雨|rain|shower|drizzle/.test(m)) {
                for (let x of [-18,0,18]) line(x+4,25,x-3,35,2.8)
            }
        }
    }
    ObservatoryText {
        t: icon.t
        visible: !icon.known
        width: parent.width
        y: parent.height / 2
        pin: "center"
        align: Text.AlignHCenter
        text: "—"
        size: Math.round(parent.width * 0.5)
        color: icon.t.faint
    }
}
