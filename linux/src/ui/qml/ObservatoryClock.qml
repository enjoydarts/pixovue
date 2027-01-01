import QtQuick

Item {
    id: root
    required property var app
    required property var t
    required property var clockState
    required property real resolution

    readonly property int dialX: 350
    readonly property int dialY: 364
    readonly property int dialRadius: 250
    readonly property var current: app.observedWeather
    readonly property var today: app.todayWeather
    readonly property string clockTime: clockState.synchronized ? clockState.time : ""
    readonly property var timeParts: /^(\d{2}):(\d{2})$/.exec(clockTime)
    readonly property bool validTime: !!timeParts && Number(timeParts[1]) < 24 && Number(timeParts[2]) < 60
    readonly property real hourAngle: validTime ? ((Number(timeParts[1]) % 12) * 30 + Number(timeParts[2]) * 0.5) : 0
    readonly property real minuteAngle: validTime ? Number(timeParts[2]) * 6 : 0
    readonly property string place: (app.weather.location || {}).label || ""
    readonly property string zone: clockState.synchronized ? (clockState.zone || "") : ""


    ObservatoryText {
        t: root.t
        x: 72; y: 60; width: 650; size: 37
        text: root.clockState.synchronized ? (root.clockState.date || "日付未確認") : "日付未確認"
        color: root.t.muted
        pin: "top"
    }
    ObservatoryText {
        t: root.t
        x: 900; y: 64; width: 628; size: 29
        text: root.place ? root.place + (root.zone ? "  ·  " + root.zone : "") : root.zone
        color: root.t.muted
        align: Text.AlignRight
        pin: "top"
        numeric: false
    }

    Item {
        x: root.dialX - root.dialRadius
        y: root.dialY - root.dialRadius
        width: root.dialRadius * 2
        height: root.dialRadius * 2

        Repeater {
            model: 60
            Item {
                required property int index
                width: root.dialRadius * 2
                height: root.dialRadius * 2
                rotation: index * 6
                Rectangle {
                    x: parent.width / 2 - width / 2
                    y: 0
                    width: index % 5 === 0 ? 3.5 : 1.75
                    height: index % 5 === 0 ? 23 : 9
                    color: index % 5 === 0 ? root.t.ink : root.t.rule
                }
            }
        }

        Repeater {
            model: [
                {label: "12", angle: 0},
                {label: "3", angle: 90},
                {label: "6", angle: 180},
                {label: "9", angle: 270}
            ]
            ObservatoryText {
                required property var modelData
                t: root.t
                x: root.dialRadius + Math.cos((modelData.angle - 90) * Math.PI / 180) * (root.dialRadius - 61) - 30
                y: root.dialRadius + Math.sin((modelData.angle - 90) * Math.PI / 180) * (root.dialRadius - 61)
                width: 60
                size: 39
                text: modelData.label
                color: root.t.muted
                align: Text.AlignHCenter
                pin: "center"
                numeric: true
            }
        }

        Rectangle {
            id: hourHand
            visible: root.validTime
            x: parent.width / 2 - width / 2
            y: parent.height / 2 - height
            width: 12
            height: root.dialRadius * 0.49
            color: root.t.ink
            transform: Rotation {
                origin.x: hourHand.width / 2
                origin.y: hourHand.height
                angle: root.hourAngle
            }
        }
        Rectangle {
            id: minuteHand
            visible: root.validTime
            x: parent.width / 2 - width / 2
            y: parent.height / 2 - height
            width: 7
            height: root.dialRadius * 0.76
            color: root.t.accent
            transform: Rotation {
                origin.x: minuteHand.width / 2
                origin.y: minuteHand.height
                angle: root.minuteAngle
            }
        }
        Rectangle {
            visible: root.validTime
            width: 19; height: 19; radius: 9.5
            x: parent.width / 2 - width / 2
            y: parent.height / 2 - height / 2
            color: root.t.accent
        }
    }

    ObservatoryText {
        t: root.t
        x: 673; y: 392; width: 855; size: root.validTime ? 274 : 180
        text: root.validTime ? root.clockTime : "—:—"
        color: root.t.ink
        numeric: true
        pin: "baseline"
    }
    ObservatoryText {
        t: root.t
        x: 685; y: 422; width: 450; size: 29
        text: root.clockState.synchronized
            ? (root.clockState.zone === "JST" ? "日本標準時" : (root.clockState.zone || "時刻未同期"))
            : "時刻未同期"
        color: root.validTime ? root.t.muted : root.t.warn
        pin: "top"
    }

    ObservatoryIcon {
        t: root.t
        x: 686; y: 486; width: 93; height: 93
        visible: root.validTime
        kind: root.current.condition || "unknown"
        night: root.app.darkSky(root.clockState.time)
    }
    ObservatoryReading {
        t: root.t
        x: root.validTime ? 805 : 685; y: 577; width: root.validTime ? 306 : 426; size: 100
        number: root.app.valueText(root.current.temperatureC, "")
        unit: "°C"
    }
    ObservatoryText {
        t: root.t
        x: 1128; y: 495; width: 400; size: 37
        text: app.weatherConditionText(current.conditionLabel, current.condition)
        color: root.t.ink
        pin: "top"
    }
    ObservatoryText {
        t: root.t
        x: 1128; y: 552; width: 400; size: 30
        text: "最高 " + app.valueText(today.maxTemperatureC, "°") + " / 最低 " +
            app.valueText(today.minTemperatureC, "°")
        color: root.t.muted
        pin: "top"
    }
}
