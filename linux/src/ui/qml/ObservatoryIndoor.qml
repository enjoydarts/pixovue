import QtQuick

Item {
    id: indoor

    required property var app
    required property var t
    required property var clockState
    required property real resolution
    required property var humidityHistory

    readonly property var scene: app.snapshot.indoor || ({})
    readonly property bool usable: ["ok", "partial", "stale"].includes(scene.status)
    readonly property var payload: usable ? scene.payload || ({}) : ({})
    readonly property var comparison: payload.comparison || ({})
    readonly property var temperature: payload.temperatureC
    readonly property var humidity: payload.humidityPct
    readonly property var temperatureHistory: payload.history || []
    readonly property bool temperatureAvailable: typeof temperature === "number" && Number.isFinite(temperature) && temperature >= -45 && temperature <= 80
    readonly property bool humidityAvailable: typeof humidity === "number" && Number.isFinite(humidity) && humidity >= 0 && humidity <= 100
    readonly property bool comparisonAvailable: clockState.connected && scene.status !== "stale" &&
        temperatureAvailable && comparison.status === "ok" &&
        typeof comparison.outsideC === "number" && Number.isFinite(comparison.outsideC) &&
        typeof comparison.deltaC === "number" && Number.isFinite(comparison.deltaC)
    readonly property string comparisonText: comparisonAvailable
        ? "外気 " + Number(comparison.outsideC).toFixed(1) + "°C  ·  " +
          (comparison.deltaC > 0 ? "+" : "") + Number(comparison.deltaC).toFixed(1) + "°C"
        : comparison.status === "site_changed" ? "外気差  ·  同一地点を再確認" : "外気差  ·  未確認"

    ObservatoryGauge {
        t: indoor.t
        resolution: indoor.resolution
        x: 72
        y: 140
        width: 728
        height: 440
        label: "室温"
        unit: "°C"
        value: indoor.temperatureAvailable ? indoor.temperature : null
        decimals: 1
        minimum: 10
        maximum: 35
        majorTicks: [10, 15, 20, 25, 30, 35]
        colorName: "accent"
    }
    ObservatoryGauge {
        t: indoor.t
        resolution: indoor.resolution
        x: 800
        y: 140
        width: 728
        height: 440
        label: "湿度"
        unit: "%"
        value: indoor.humidityAvailable ? indoor.humidity : null
        decimals: 0
        minimum: 0
        maximum: 100
        majorTicks: [0, 20, 40, 60, 80, 100]
        colorName: "secondary"
    }

    ObservatoryText {
        t: indoor.t
        x: 72
        y: 568
        width: 728
        size: 30
        text: indoor.comparisonText
        color: indoor.t.muted
        align: Text.AlignHCenter
        pin: "top"
    }
    ObservatoryText {
        t: indoor.t
        x: 800
        y: 568
        width: 728
        size: 30
        text: "相対湿度"
        color: indoor.t.muted
        align: Text.AlignHCenter
        pin: "top"
    }

    ObservatoryHistory {
        t: indoor.t
        clockState: indoor.clockState
        resolution: indoor.resolution
        x: 72
        y: 626
        width: 710
        height: 280
        compact: indoor.app.noticeVisible
        title: "室温  ·  過去6時間"
        points: indoor.temperatureHistory
        valueKey: "temperatureC"
        unit: "°"
        colorName: "accent"
        minimum: -45
        maximum: 80
        observedAt: scene.observedAt || ""
    }
    ObservatoryHistory {
        t: indoor.t
        clockState: indoor.clockState
        resolution: indoor.resolution
        x: 818
        y: 626
        width: 710
        height: 280
        compact: indoor.app.noticeVisible
        title: "湿度  ·  過去6時間"
        points: indoor.usable ? indoor.humidityHistory : []
        valueKey: "humidityPct"
        unit: "%"
        colorName: "secondary"
        minimum: 0
        maximum: 100
        observedAt: scene.observedAt || ""
    }
}
