import QtQuick
import "ScenePresentation.js" as Presentation

Item {
    id: plot
    required property var t
    required property var view
    required property real resolution
    property color lineColor: t.secondary
    property bool market: false
    property bool geomagnetic: false
    readonly property var points: view.points.map(p => ({
        time: Date.parse(p.time), calendar: p.calendarDate, value: p.value,
        gap: p.breakBefore, forecast: p.forecast,
        valid: Number.isFinite(p.value) && (!view.log || p.value > 0) && Number.isFinite(Date.parse(p.time))
    }))
    readonly property var known: points.filter(p => p.valid)
    readonly property bool prediction: known.some(p => p.forecast)
    readonly property real first: known.length ? Math.min(...known.map(p => p.time)) : 0
    readonly property real last: known.length ? Math.max(...known.map(p => p.time)) : 0
    readonly property real low: geomagnetic || !known.length ? 0 : Math.min(...known.map(p => ordinate(p.value)))
    readonly property real high: geomagnetic ? 9 : !known.length ? 1 : Math.max(...known.map(p => ordinate(p.value)))
    readonly property real padding: geomagnetic ? 0 : Math.max(market ? 0.015 : 0,
        high === low ? Math.max(Math.abs(high) * 0.08, 0.5) : (high - low) * 0.14)
    function ordinate(value) { return view.log ? Math.log10(value) : value }
    function xAt(p) { return first === last ? width / 2 : width * (p.time - first) / (last - first) }
    function yAt(p) {
        return height * (1 - Math.max(0, Math.min(1, (ordinate(p.value) - low + padding) / (high - low + 2 * padding))))
    }
    function format(n) {
        if (view.log) return n.toExponential(1)
        return market ? Presentation.marketPrice(Math.round(n * 10000)) : Presentation.formatted(n, view.pointDigits || 2)
    }
    readonly property bool spansDays: known.length > 1 && !known[0].calendar &&
        sceneState.datedLabel(new Date(first).toISOString()).slice(0,5) !==
        sceneState.datedLabel(new Date(last).toISOString()).slice(0,5)
    function tick(p) {
        const iso = new Date(p.time).toISOString()
        if (p.calendar) return iso.slice(0,10)
        return spansDays ? sceneState.datedLabel(iso).slice(0,11) : sceneState.localLabel(iso).split(" ")[0]
    }
    function spaced(values, distance) {
        if (values.length <= 1) return values
        const a = values[0], b = values[values.length-1]
        const midpoint = (xAt(a) + xAt(b)) / 2
        const middle = values.reduce((nearest, p) =>
            Math.abs(xAt(p) - midpoint) < Math.abs(xAt(nearest) - midpoint) ? p : nearest)
        if (xAt(b) - xAt(a) < distance) return [b]
        return xAt(middle) - xAt(a) > distance && xAt(b) - xAt(middle) > distance ? [a, middle, b] : [a, b]
    }
    ObservatoryText {
        t: plot.t; y: -70; width: parent.width * 0.66; size: 29
        text: plot.view.title || "観測履歴"; color: plot.t.muted
    }
    ObservatoryText {
        t: plot.t; y: -67; x: parent.width * 0.68; width: parent.width * 0.32; size: 24
        align: Text.AlignRight; color: plot.t.muted
        text: (plot.view.unit || "") + (plot.view.log ? "  ·  対数軸" : "")
    }
    ObservatoryText {
        t: plot.t; y: -35; width: parent.width; size: 21
        visible: plot.prediction; text: "破線  ·  予測"; color: plot.t.faint; align: Text.AlignRight
    }
    ObservatoryText {
        t: plot.t; y: parent.height / 2; width: parent.width; size: 30
        visible: !plot.known.length; text: "時系列データは未取得"; align: Text.AlignHCenter
        color: plot.t.muted
    }
    Canvas {
        id: surface
        width: (plot.width + 12) * plot.resolution
        height: (plot.height + 12) * plot.resolution
        x: -6; y: -6
        transformOrigin: Item.TopLeft
        scale: 1 / plot.resolution
        onPaint: {
            const c = getContext("2d")
            c.reset()
            if (!plot.known.length) return
            c.scale(plot.resolution, plot.resolution)
            c.translate(6, 6)
            c.lineWidth = 1
            c.strokeStyle = plot.t.rule
            for (let f of [0, 0.5, 1]) {
                c.beginPath()
                c.moveTo(0, f * plot.height)
                c.lineTo(plot.width, f * plot.height)
                c.stroke()
            }
            let prev = null
            c.lineWidth = 3
            c.strokeStyle = plot.lineColor
            for (const row of plot.points) {
                if (!row.valid) { prev = null; continue }
                const x = plot.xAt(row), y = plot.yAt(row)
                if (prev && !row.gap && row.time > prev.time && (!plot.view.gap || row.time - prev.time <= plot.view.gap)) {
                    c.setLineDash(row.forecast ? [3, 2] : [])
                    c.beginPath()
                    c.moveTo(prev.x, prev.y)
                    c.lineTo(x,y)
                    c.stroke()
                }
                c.fillStyle = row.forecast ? plot.t.accent : plot.lineColor
                c.beginPath()
                c.arc(x,y,4,0,Math.PI * 2)
                c.fill()
                prev = {x, y, time: row.time}
            }
        }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
    }
    onPointsChanged: surface.requestPaint()
    onLineColorChanged: surface.requestPaint()
    onTChanged: surface.requestPaint()
    Repeater {
        model: plot.spaced(plot.known, plot.spansDays ? 185 : 170)
        delegate: ObservatoryText {
            required property var modelData
            t: plot.t
            x: Math.max(0, Math.min(plot.width - width, plot.xAt(modelData) - width / 2))
            y: plot.height + 20
            width: plot.spansDays ? 172 : 144; size: 24; numeric: true
            text: plot.tick(modelData)
            align: plot.xAt(modelData) < 72 ? Text.AlignLeft :
                plot.xAt(modelData) > plot.width - 72 ? Text.AlignRight : Text.AlignHCenter
            color: plot.t.muted
        }
    }
    Repeater {
        model: plot.spaced(plot.known, 165)
        delegate: ObservatoryText {
            required property var modelData
            t: plot.t; width: 162; size: 26; numeric: true; minimum: 16
            x: Math.max(-18, Math.min(plot.width - width + 18, plot.xAt(modelData) - width / 2))
            y: plot.yAt(modelData) - 13; pin: "bottom"
            align: plot.xAt(modelData) < 65 ? Text.AlignLeft :
                plot.xAt(modelData) > plot.width - 65 ? Text.AlignRight : Text.AlignHCenter
            text: plot.format(modelData.value)
        }
    }
}
