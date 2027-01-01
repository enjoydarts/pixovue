import QtQuick

Item {
    id: page
    width: 1600
    height: 1000
    required property var app
    required property var t
    required property var clockState

    readonly property bool noticeVisible: app.noticeVisible
    readonly property var days: app.days || []
    readonly property var ranges: days.filter(day => typeof day.minTemperatureC === "number" &&
        Number.isFinite(day.minTemperatureC) && typeof day.maxTemperatureC === "number" &&
        Number.isFinite(day.maxTemperatureC) && day.minTemperatureC <= day.maxTemperatureC)
    readonly property real low: ranges.length ? Math.min(...ranges.map(day => day.minTemperatureC)) : 0
    readonly property real high: ranges.length ? Math.max(...ranges.map(day => day.maxTemperatureC)) : 1

    Rectangle { anchors.fill: parent; color: page.t.bg }

    ObservatoryText {
        t: page.t; x: 72; y: 54; width: 720; size: 41
        text: "週間予報"
    }
    ObservatoryText {
        t: page.t; x: 72; y: 112; width: 1040; size: 28
        text: [(page.app.weather.location || {}).label || "", page.days.length ? page.days.length + "日分の予測" : "日別の予測",
               page.days.length && (!page.clockState.connected || page.app.staleWeather) ? page.app.displayedWeatherStatus : ""].filter(Boolean).join("  ·  ")
        color: !page.clockState.connected || page.app.staleWeather ? page.t.warn : page.t.muted
    }
    ObservatoryText {
        t: page.t; x: 1050; y: 58; width: 478; size: 29; align: Text.AlignRight
        numeric: page.clockState.synchronized
        text: numeric ? page.clockState.time + "  " + page.clockState.zone : "時刻未同期"
        color: numeric ? page.t.muted : page.t.warn
    }
    Rectangle { x: 72; y: 164; width: 1456; height: 1; color: page.t.rule }

    ObservatoryText {
        t: page.t; x: 72; y: 222; width: 1456; size: 32; align: Text.AlignHCenter
        visible: !page.days.length
        text: page.app.displayedWeatherStatus || "週間予報を取得できません"
        color: page.t.faint
    }

    Repeater {
        model: page.days
        Item {
            id: dayColumn
            required property int index
            required property var modelData
            readonly property real columnWidth: 1456 / Math.max(1, page.days.length)
            readonly property bool validRange: typeof modelData.minTemperatureC === "number" &&
                Number.isFinite(modelData.minTemperatureC) && typeof modelData.maxTemperatureC === "number" &&
                Number.isFinite(modelData.maxTemperatureC) && modelData.minTemperatureC <= modelData.maxTemperatureC
            readonly property string condition: page.app.weatherConditionText(modelData.conditionLabel, modelData.condition)
            x: 72 + columnWidth * index
            y: 184
            width: columnWidth
            height: page.noticeVisible ? 658 : 720

            Rectangle {
                visible: dayColumn.index > 0
                x: 0; y: 5; width: 1; height: parent.height - 12
                color: page.t.rule
            }
            ObservatoryText {
                t: page.t; x: 8; y: 24; width: parent.width - 16; size: 38
                align: Text.AlignHCenter; numeric: true
                text: dayColumn.modelData.date ? dayColumn.modelData.date.slice(5).replace("-", "/") : "—"
                color: page.t.ink
            }
            ObservatoryText {
                t: page.t; x: 8; y: 74; width: parent.width - 16; size: 28
                align: Text.AlignHCenter
                text: dayColumn.modelData.date
                    ? ["日曜日", "月曜日", "火曜日", "水曜日", "木曜日", "金曜日", "土曜日"]
                        [new Date(dayColumn.modelData.date + "T12:00:00Z").getUTCDay()] : ""
                color: page.t.muted
            }
            ObservatoryIcon {
                t: page.t; width: 90; height: 90
                x: (parent.width - width) / 2; y: 115
                kind: dayColumn.modelData.conditionLabel || dayColumn.modelData.condition || ""
                night: false
            }
            ObservatoryText {
                t: page.t; x: 6; y: 217; width: parent.width - 12; size: 27
                align: Text.AlignHCenter
                text: dayColumn.condition
                color: page.t.muted
            }

            Item {
                id: range
                x: parent.width * 0.34
                y: 327
                width: parent.width * 0.32
                height: page.noticeVisible ? 213 : 275
                readonly property real span: Math.max(1, page.high - page.low)
                function position(value) {
                    if (!dayColumn.validRange || page.high === page.low) return height / 2
                    return height - (value - page.low) / span * height
                }
                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 0; width: 1; height: parent.height
                    color: page.t.rule
                }
                Rectangle {
                    x: (parent.width - 5) / 2
                    y: dayColumn.validRange ? range.position(dayColumn.modelData.maxTemperatureC) : 0
                    width: 5
                    height: dayColumn.validRange
                        ? Math.max(5, range.position(dayColumn.modelData.minTemperatureC) - range.position(dayColumn.modelData.maxTemperatureC)) : 0
                    color: page.t.accent
                    visible: dayColumn.validRange
                }
                Rectangle {
                    visible: dayColumn.validRange
                    x: (parent.width - 15) / 2
                    y: range.position(dayColumn.modelData.maxTemperatureC) - 7.5
                    width: 15; height: 15; radius: 7.5; color: page.t.accent
                }
                Rectangle {
                    visible: dayColumn.validRange
                    x: (parent.width - 15) / 2
                    y: range.position(dayColumn.modelData.minTemperatureC) - 7.5
                    width: 15; height: 15; radius: 7.5; color: page.t.secondary
                }
            }
            ObservatoryText {
                t: page.t; x: 4; y: range.y + range.position(dayColumn.modelData.maxTemperatureC) - 18
                pin: "bottom"; width: parent.width - 8; size: 43; color: page.t.accent
                align: Text.AlignHCenter; numeric: true
                text: dayColumn.validRange ? page.app.valueText(dayColumn.modelData.maxTemperatureC, "°") : "—"
            }
            ObservatoryText {
                t: page.t; x: 4; y: range.y + range.position(dayColumn.modelData.minTemperatureC) + 18
                width: parent.width - 8; size: 36
                align: Text.AlignHCenter; numeric: true
                text: dayColumn.validRange ? page.app.valueText(dayColumn.modelData.minTemperatureC, "°") : "—"
                color: page.t.secondary
            }
            ObservatoryText {
                t: page.t; x: 4; y: page.noticeVisible ? 633 : 701; width: parent.width - 8; size: 28
                align: Text.AlignHCenter; numeric: true
                text: page.app.valueText(dayColumn.modelData.rainChancePercent, "%")
                color: page.t.muted
            }
        }
    }

    ObservatoryText {
        t: page.t; x: 72; y: 956; width: 956; size: 23; pin: "bottom"
        text: (page.app.weatherSource.name || "天気情報") + (page.app.weatherSource.observedAt
            ? "  ·  観測 " + page.clockState.localLabel(page.app.weatherSource.observedAt) : "")
        color: page.t.faint
    }
    ObservatoryText {
        t: page.t; x: 1050; y: 956; width: 478; size: 23; pin: "bottom"; align: Text.AlignRight
        visible: page.days.length > 0
        text: page.clockState.connected && !page.app.staleWeather && page.app.displayedWeatherStatus
            ? page.app.displayedWeatherStatus : "最高 / 最低気温   ·   降水確率"
        color: page.clockState.connected && !page.app.staleWeather && page.app.displayedWeatherStatus ? page.t.warn : page.t.faint
    }
}
