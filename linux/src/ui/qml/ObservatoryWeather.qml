import QtQuick

Item {
    id: root

    required property var app
    required property var t
    required property var clockState
    required property real resolution

    opacity: app.staleWeather ? 0.72 : 1
    readonly property var current: app.observedWeather
    readonly property var today: app.todayWeather
    readonly property bool hasTemperature: typeof current.temperatureC === "number" && Number.isFinite(current.temperatureC)
    readonly property bool hasRange: typeof today.minTemperatureC === "number" && Number.isFinite(today.minTemperatureC) &&
        typeof today.maxTemperatureC === "number" && Number.isFinite(today.maxTemperatureC) &&
        today.minTemperatureC <= today.maxTemperatureC

    function numberText(value, digits = 1) {
        if (typeof value !== "number" || !Number.isFinite(value)) return "—"
        const rounded = Number(value.toFixed(digits))
        return String(rounded === 0 ? 0 : rounded)
    }

    function degree(value) {
        return typeof value === "number" && Number.isFinite(value) ? numberText(value) + "°" : "—"
    }

    readonly property real rangeStart: 866
    readonly property real rangeEnd: 1492
    readonly property real rangeY: 260
    readonly property real rangePosition: {
        if (!hasRange || !hasTemperature) return 0
        const span = today.maxTemperatureC - today.minTemperatureC
        if (span <= 0) return 0.5
        return Math.max(0, Math.min(1,
            (current.temperatureC - today.minTemperatureC) / span))
    }
    readonly property real markerX: rangeStart + (rangeEnd - rangeStart) * rangePosition


    ObservatoryIcon {
        x: 175 - width / 2
        y: 256 - height / 2
        width: 132
        height: 132
        t: root.t
        kind: root.current.condition || root.current.conditionLabel || ""
        night: root.app.darkSky(root.clockState.time)
    }

    ObservatoryReading {
        t: root.t
        x: 280; y: 349; width: 522; size: 207
        number: root.app.valueText(root.current.temperatureC, "")
        unit: "°C"
    }
    ObservatoryText {
        t: root.t
        x: 293
        y: 382
        width: 510
        size: 35
        text: (root.app.weatherConditionText(root.current.conditionLabel, root.current.condition)) +
            "  ·  体感 " + (typeof root.current.apparentTemperatureC === "number" &&
            Number.isFinite(root.current.apparentTemperatureC)
                ? root.numberText(root.current.apparentTemperatureC) + "°C" : "—")
        color: root.t.muted
        align: Text.AlignLeft
        pin: "top"
    }

    ObservatoryText {
        t: root.t
        x: 830
        y: 170
        width: 420
        size: 30
        text: !root.hasRange ? "気温範囲" : root.app.staleWeather || !root.clockState.connected
            ? "最終受信時の気温範囲" : "今日の気温範囲"
        color: root.t.muted
        align: Text.AlignLeft
        pin: "top"
    }

    Rectangle {
        x: root.rangeStart
        y: root.rangeY - 3.5
        width: root.rangeEnd - root.rangeStart
        height: 7
        color: root.t.rule
    }
    Rectangle {
        visible: root.hasRange && root.hasTemperature
        x: root.rangeStart
        y: root.rangeY - 3
        width: Math.max(0, root.markerX - root.rangeStart)
        height: 6
        color: root.t.secondary
    }
    Repeater {
        model: !root.hasRange ? 0 : root.today.minTemperatureC === root.today.maxTemperatureC ? 1 : 8
        Rectangle {
            required property int index
            x: root.rangeStart + (root.rangeEnd - root.rangeStart) *
                (root.today.minTemperatureC === root.today.maxTemperatureC ? 0.5 : index / 7) - width / 2
            y: root.rangeY - 14
            width: 1.5
            height: 28
            color: root.t.muted
        }
    }
    Rectangle {
        visible: root.hasRange && root.hasTemperature
        x: root.markerX - 12
        y: root.rangeY - 12
        width: 24
        height: 24
        radius: 12
        color: root.t.accent
    }

    ObservatoryText {
        t: root.t
        x: root.rangeStart
        y: 295
        width: 220
        size: 54
        text: root.hasRange ? root.degree(root.today.minTemperatureC) : "—"
        color: root.t.ink
        numeric: true
        align: Text.AlignLeft
        pin: "top"
    }
    ObservatoryText {
        t: root.t
        x: root.rangeEnd - 220
        y: 295
        width: 220
        size: 54
        text: root.hasRange ? root.degree(root.today.maxTemperatureC) : "—"
        color: root.t.ink
        numeric: true
        align: Text.AlignRight
        pin: "top"
    }
    ObservatoryText {
        t: root.t
        x: root.rangeStart
        y: 359
        width: 220
        size: 28
        text: "最低"
        color: root.t.muted
        align: Text.AlignLeft
        pin: "top"
    }
    ObservatoryText {
        t: root.t
        x: root.rangeEnd - 220
        y: 359
        width: 220
        size: 28
        text: "最高"
        color: root.t.muted
        align: Text.AlignRight
        pin: "top"
    }

    ObservatoryText {
        t: root.t
        x: 830
        y: 418
        width: 260
        size: 27
        text: "湿度"
        color: root.t.muted
        align: Text.AlignLeft
        pin: "top"
    }
    ObservatoryText {
        t: root.t
        x: 830
        y: 455
        width: 270
        size: 55
        text: typeof root.current.humidityPercent === "number" && Number.isFinite(root.current.humidityPercent)
            ? root.numberText(root.current.humidityPercent, 0) + "%" : "—"
        color: root.t.ink
        numeric: true
        align: Text.AlignLeft
        pin: "top"
    }
    ObservatoryText {
        t: root.t
        x: 1150
        y: 418
        width: 260
        size: 27
        text: "風速"
        color: root.t.muted
        align: Text.AlignLeft
        pin: "top"
    }
    ObservatoryText {
        t: root.t
        x: 1150
        y: 455
        width: 300
        size: 55
        text: typeof root.current.windMps === "number" && Number.isFinite(root.current.windMps)
            ? root.numberText(root.current.windMps) + " m/s" : "—"
        color: root.t.ink
        numeric: true
        align: Text.AlignLeft
        pin: "top"
    }
}
