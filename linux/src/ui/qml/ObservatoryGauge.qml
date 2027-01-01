import QtQuick

Item {
    id: gauge

    required property var t
    required property real resolution
    property string label: ""
    property string unit: ""
    property var value: null
    property int decimals: 0
    property real minimum: 0
    property real maximum: 100
    property var majorTicks: []
    property string colorName: "accent"

    property bool large: false
    property string caption: unit
    property color gaugeColor: t[colorName]
    readonly property real centerX: width / 2
    readonly property real centerY: large ? 286 : 250
    readonly property real radius: large ? 223 : 190
    readonly property bool hasValue: typeof value === "number" && Number.isFinite(value)
    readonly property real boundedValue: hasValue ? Math.max(minimum, Math.min(maximum, value)) : minimum

    Canvas {
        id: dial
        width: gauge.width * gauge.resolution
        height: gauge.height * gauge.resolution
        transformOrigin: Item.TopLeft
        scale: 1 / gauge.resolution
        canvasSize: Qt.size(Math.max(1, Math.round(width)), Math.max(1, Math.round(height)))
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.scale(gauge.resolution, gauge.resolution)
            const cx = gauge.centerX, cy = gauge.centerY, r = gauge.radius
            const start = 145 * Math.PI / 180
            const end = 395 * Math.PI / 180
            const angle = v => start + (v - gauge.minimum) / (gauge.maximum - gauge.minimum) * (end - start)

            ctx.lineWidth = 5
            ctx.strokeStyle = gauge.t.rule
            ctx.beginPath()
            ctx.arc(cx, cy, r, start, end)
            ctx.stroke()
            if (gauge.hasValue) {
                ctx.strokeStyle = gauge.gaugeColor
                ctx.beginPath()
                ctx.arc(cx, cy, r, start, angle(gauge.boundedValue))
                ctx.stroke()
            }

            const divisions = gauge.large ? Math.max(1, gauge.majorTicks.length - 1) * 5 : 50
            for (let i = 0; i <= divisions; i++) {
                const a = start + (end - start) * i / divisions
                const major = i % 5 === 0
                const outer = r + 12, inner = major ? r - 9 : r + 2
                ctx.strokeStyle = major ? gauge.t.muted : gauge.t.rule
                ctx.lineWidth = major ? 1.5 : 1
                ctx.beginPath()
                ctx.moveTo(cx + Math.cos(a) * outer, cy + Math.sin(a) * outer)
                ctx.lineTo(cx + Math.cos(a) * inner, cy + Math.sin(a) * inner)
                ctx.stroke()
            }

            ctx.font = "19px Manrope"
            ctx.fillStyle = gauge.t.muted
            ctx.textAlign = "center"
            ctx.textBaseline = "middle"
            for (const tick of gauge.majorTicks) {
                const a = angle(tick)
                ctx.fillText(String(tick), cx + Math.cos(a) * (r + 40), cy + Math.sin(a) * (r + 40))
            }
            if (gauge.hasValue) {
                const a = angle(gauge.boundedValue)
                ctx.fillStyle = gauge.gaugeColor
                ctx.beginPath()
                ctx.arc(cx + Math.cos(a) * r, cy + Math.sin(a) * r, 7, 0, Math.PI * 2)
                ctx.fill()
            }
        }
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onCanvasSizeChanged: requestPaint()
    }

    onValueChanged: dial.requestPaint()
    onMinimumChanged: dial.requestPaint()
    onMaximumChanged: dial.requestPaint()
    onMajorTicksChanged: dial.requestPaint()
    onGaugeColorChanged: dial.requestPaint()
    onTChanged: dial.requestPaint()
    onResolutionChanged: dial.requestPaint()

    ObservatoryText {
        t: gauge.t
        x: 0
        y: gauge.large ? 152 : 132
        width: gauge.width
        size: 27
        text: gauge.label
        color: gauge.t.muted
        align: Text.AlignHCenter
        pin: "top"
    }
    ObservatoryText {
        t: gauge.t
        x: 0
        y: gauge.large ? 333 : 280
        width: gauge.width
        size: gauge.large ? 158 : 103
        text: !gauge.hasValue ? "—" : gauge.large ? String(Number(gauge.value.toFixed(gauge.decimals)))
                                                   : gauge.value.toFixed(gauge.decimals)
        color: gauge.t.ink
        numeric: true
        align: Text.AlignHCenter
        pin: "baseline"
    }
    ObservatoryText {
        t: gauge.t
        x: 0
        y: gauge.large ? 381 : 306
        width: gauge.width
        size: gauge.large ? 28 : 34
        text: gauge.caption
        color: gauge.t.muted
        align: Text.AlignHCenter
        pin: "top"
    }
}
