import QtQuick

Item {
    id: pane
    required property var app
    required property var t
    required property var clockState
    required property real resolution
    required property var humidityHistory
    readonly property bool clock: app.family === "clock"
    readonly property bool indoor: app.family === "indoor"
    readonly property var sensor: app.snapshot.indoor || ({})
    readonly property var source: indoor ? sensor : app.weatherSource
    readonly property string location: (app.weather.location || {}).label || ""
    readonly property string status: {
        if (!indoor) return app.displayedWeatherStatus
        if (!clockState.connected) return "Core 未接続  ·  最後に確認した情報"
        if (sensor.status === "stale") return "期限切れ  ·  最後の観測"
        if (sensor.status === "partial") return "一部未取得"
        if (!sensor.payload || sensor.status !== "ok") return app.indoorStatus || "センサーの値を取得できません"
        return ""
    }
    function localTime(value) {
        return clockState.localLabel(value || "").split(" ")[0]
    }
    readonly property string attribution: {
        const name = indoor ? (sensor.source === "vistink" ? "Vistink" : sensor.source || "室内センサー")
                            : source.name || "天気情報"
        return name + (source.observedAt ? "  ·  観測 " + localTime(source.observedAt) : "") +
            (!clock && !indoor && source.fetchedAt ? " / 取得 " + localTime(source.fetchedAt) : "")
    }
    Item {
        visible: !pane.clock
        ObservatoryText {
            t: pane.t; x: 72; y: 54; width: 650; size: 38
            text: pane.indoor ? "室内環境" : "天気"
        }
        ObservatoryText {
            t: pane.t; x: 72; y: 108; width: 900; size: 27
            text: pane.indoor ? "Vistink  ·  室内センサー" :
                (pane.location ? pane.location + "  ·  " : "") + (pane.app.staleWeather ? "期限切れ  ·  最後の観測" :
                !pane.app.freshWeather ? "観測未取得" : pane.clockState.connected ? "現在の観測" : "最終受信時の観測")
            color: !pane.indoor && (pane.app.staleWeather || !pane.clockState.connected) ? pane.t.warn : pane.t.muted
        }
        ObservatoryText {
            t: pane.t; x: 1050; y: 58; width: 478; size: 29
            align: Text.AlignRight
            numeric: pane.clockState.synchronized
            text: numeric ? pane.clockState.time + "  " + pane.clockState.zone : "時刻未同期"
            color: numeric ? pane.t.muted : pane.t.warn
        }
    }
    Loader {
        id: instrument
        anchors.fill: parent
        sourceComponent: pane.indoor ? indoorView : pane.clock ? clockView : weatherView
    }
    Component {
        id: indoorView
        ObservatoryIndoor {
            app: pane.app; t: pane.t; clockState: pane.clockState; resolution: pane.resolution
            humidityHistory: pane.humidityHistory
        }
    }
    Component {
        id: clockView
        ObservatoryClock { app: pane.app; t: pane.t; clockState: pane.clockState; resolution: pane.resolution }
    }
    Component {
        id: weatherView
        ObservatoryWeather { app: pane.app; t: pane.t; clockState: pane.clockState; resolution: pane.resolution }
    }
    Loader {
        active: !pane.indoor && !pane.app.staleWeather
        anchors.fill: parent
        sourceComponent: ObservatoryForecast {
            app: pane.app; t: pane.t; clockState: pane.clockState
            compact: pane.clock
        }
    }
    Column {
        visible: !pane.indoor && pane.app.staleWeather
        x: 72; y: pane.clock ? 637 : 548; width: 1456; spacing: 39
        Rectangle { width: parent.width; height: 1; color: pane.t.rule }
        ObservatoryText {
            t: pane.t; width: parent.width; size: 53; color: pane.t.warn
            text: "予報の有効期限切れ"
        }
        ObservatoryText {
            t: pane.t; width: parent.width; size: 32; color: pane.t.muted
            text: "上段は最後の観測です。新しい予報の受信を待っています。"
        }
    }
    ObservatoryText {
        t: pane.t; x: 72; y: 956; width: 820; size: 23; pin: "bottom"
        text: pane.attribution
        color: pane.t.faint
    }
    ObservatoryText {
        t: pane.t; x: 900; y: 956; width: 628; size: pane.status ? 27 : 23; pin: "bottom"
        align: Text.AlignRight
        text: pane.status || (pane.clock && pane.app.clockHint) || (pane.indoor && instrument.item && instrument.item.comparisonAvailable
             ? "外気  ·  " + (pane.app.weatherSource.name || "天気情報") : pane.clock && !pane.app.noticeVisible ? "降水確率" : "")
        color: pane.status ? pane.t.warn : pane.t.faint
    }
}
