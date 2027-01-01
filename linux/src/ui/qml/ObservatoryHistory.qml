import QtQuick
import "ScenePresentation.js" as Presentation

Item {
    id: history
    required property var t
    required property var clockState
    required property real resolution
    required property var points
    required property string valueKey
    required property string title
    required property string unit
    required property string colorName
    required property real minimum
    required property real maximum
    required property string observedAt

    readonly property color seriesColor: t[colorName]
    readonly property int plotX: 53
    readonly property int plotY: 102
    readonly property int plotWidth: 580
    readonly property int plotHeight: 105
    readonly property int hour: 3600000
    readonly property real endTime: Date.parse(observedAt)
    readonly property real startTime: endTime - 6 * hour
    readonly property var samples: Presentation.array(points).map(row => {
        const v = row[valueKey]
        return { time: Date.parse(row.at), gap: row.breakBefore === true,
                 value: Number.isFinite(v) && v >= minimum && v <= maximum ? v : null }
    }).filter(row => row.time >= startTime && row.time <= endTime)
    readonly property var readings: samples.filter(row => row.value !== null)
    readonly property real step: valueKey === "humidityPct" ? 5 : 1
    readonly property real low: readings.length ? Math.max(minimum, step * Math.floor(
        Math.min(...readings.map(row => row.value)) / step - 0.2)) : minimum
    readonly property real high: readings.length ? Math.min(maximum, step * Math.ceil(
        Math.max(...readings.map(row => row.value)) / step + 0.4)) : maximum

    function xAt(time) {
        return plotX + plotWidth * (time - startTime) / (6 * hour)
    }
    function yAt(value) {
        return plotY + plotHeight * (1 - (value - low) / Math.max(0.1, high - low))
    }

    Canvas {
        id: plot
        width: history.width * history.resolution
        height: history.height * history.resolution
        transformOrigin: Item.TopLeft
        scale: 1 / history.resolution
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.scale(history.resolution, history.resolution)
            ctx.lineWidth = 3.5
            ctx.strokeStyle = history.seriesColor
            ctx.fillStyle = history.seriesColor
            let previous = null
            for (const row of history.samples) {
                if (row.value === null) {
                    previous = null
                    continue
                }
                const x = history.xAt(row.time), y = history.yAt(row.value)
                if (previous && !row.gap && row.time > previous.time && row.time - previous.time <= history.hour) {
                    ctx.beginPath()
                    ctx.moveTo(previous.x, previous.y)
                    ctx.lineTo(x, y)
                    ctx.stroke()
                }
                ctx.beginPath()
                ctx.arc(x, y, 4, 0, Math.PI * 2)
                ctx.fill()
                previous = {x, y, time: row.time}
            }
        }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
    }
    onSamplesChanged: plot.requestPaint()
    onSeriesColorChanged: plot.requestPaint()
    onResolutionChanged: plot.requestPaint()

    ObservatoryText {
        t: history.t
        y: 10; width: 700; size: 25
        text: history.title
        color: history.t.muted
    }
    Repeater {
        // Keep the most recent label when two observations are close together.
        model: {
            const rows = history.readings
            if (!rows.length) return []
            const first = rows[0], last = rows[rows.length - 1]
            return history.xAt(last.time) - history.xAt(first.time) > 104 ? [first, last] : [last]
        }
        ObservatoryText {
            required property var modelData
            t: history.t
            x: history.xAt(modelData.time) - width / 2
            y: history.yAt(modelData.value) - 16
            pin: "bottom"
            width: 104; size: 23
            align: Text.AlignHCenter
            numeric: true
            text: Presentation.formatted(modelData.value, history.unit === "%" ? 0 : 1) + history.unit
        }
    }
    Repeater {
        model: history.readings.length ? 4 : 0
        ObservatoryText {
            required property int index
            readonly property real tick: index === 3 ? history.endTime :
                (Math.ceil(history.startTime / history.hour) + index * 2) * history.hour
            t: history.t
            x: history.xAt(tick) - width / 2
            y: history.plotY + history.plotHeight + 16
            width: 82; size: 19
            text: history.clockState.localLabel(new Date(tick).toISOString()).split(" ")[0]
            color: history.t.muted
            align: Text.AlignHCenter
            numeric: true
        }
    }
    ObservatoryText {
        t: history.t
        x: history.plotX
        y: history.plotY + history.plotHeight / 2
        width: history.plotWidth
        size: 24
        text: "蓄積中"
        color: history.t.muted
        align: Text.AlignHCenter
        pin: "center"
        visible: history.readings.length < 2
    }
}
