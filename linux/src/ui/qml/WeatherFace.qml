import QtQuick
import QtQuick.Layouts
import "ScenePresentation.js" as Presentation

Item {
    id: face
    required property var colors
    required property var weather
    required property var hours
    required property var days
    required property bool isClock
    required property bool valid
    required property string sky
    property bool serif: false
    readonly property var now: valid ? weather.current || ({}) : ({})
    readonly property string place: (weather.location || {}).label || ""
    readonly property bool compact: height < 752
    readonly property int band: isClock ? (compact ? 234 : 292) : (compact ? 324 : 400)
    readonly property int upper: Math.max(226, height - band)
    readonly property int mainSize: isClock ? (compact ? 280 : 314) : (compact ? 150 : 192)
    readonly property var today: days[0] || ({})
    DisplayTokens { id: type }
    function num(value, places = 1) {
        return Number.isFinite(value) ? Presentation.formatted(value, places) : "—"
    }
    function deg(value) { return Number.isFinite(value) ? num(value) + "°" : "—" }

    component Caption: Text {
        color: face.colors.muted
        font.family: type.textFamily
        font.pixelSize: type.label
        verticalAlignment: Text.AlignVCenter
        textFormat: Text.PlainText
        elide: Text.ElideRight
    }

    Item {
        visible: face.isClock
        width: 910
        height: face.upper
        ClockFace {
            id: timeDisplay
            objectName: "ambientClock"
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: face.compact ? 4 : 10
            x: -8
            time: sceneState.time
            ink: face.colors.ink
            size: face.mainSize
            serif: face.serif
        }
        Row {
            anchors.bottom: timeDisplay.top
            anchors.bottomMargin: face.compact ? -6 : 0
            spacing: 36
            Caption {
                id: calendar
                text: sceneState.date
                font.pixelSize: type.subtitle
                color: face.colors.ink
            }
            Caption {
                anchors.baseline: calendar.baseline
                text: sceneState.synchronized ? sceneState.zone : "時刻未同期"
                font.family: type.numberFamily
                font.pixelSize: 26
                color: sceneState.synchronized ? face.colors.muted : face.colors.gold
            }
        }
    }

    Item {
        id: reading
        x: face.isClock ? 940 : 0
        width: face.isClock ? parent.width - x : 570
        height: face.upper
        Caption {
            id: location
            anchors.bottom: current.top
            anchors.bottomMargin: face.compact ? 0 : 8
            width: parent.width - 36
            text: face.place
            color: face.colors.ink
            font.pixelSize: face.isClock ? 30 : 28
        }
        HeroReading {
            id: current
            objectName: "primaryTemperature"
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: face.isClock ? -48 : -12
            size: face.isClock ? (face.compact ? 115 : 138) : face.mainSize
            width: parent.width - icon.width - 24
            number: face.num(face.now.temperatureC)
            unit: "°C"
            unitSize: face.isClock ? 47 : 58
            ink: face.colors.ink
            unitInk: face.colors.weather
        }
        WeatherIcon {
            id: icon
            anchors.right: parent.right
            anchors.verticalCenter: current.verticalCenter
            width: face.isClock ? 136 : 166
            height: width
            condition: face.now.condition || ""
            muted: face.colors.muted
            accent: face.colors.weather
            sunshine: face.colors.gold
        }
        Caption {
            id: condition
            anchors.top: current.bottom
            anchors.topMargin: face.compact ? -4 : 0
            width: parent.width
            text: face.sky + "    体感 " + (Number.isFinite(face.now.apparentTemperatureC) ?
                  face.num(face.now.apparentTemperatureC) + "°C" : "—")
            font.pixelSize: face.isClock ? 27 : 32
            color: face.colors.ink
        }
    }

    Row {
        id: secondary
        x: face.isClock ? reading.x : 660
        width: parent.width - x
        y: face.isClock ? reading.y + reading.height / 2 + (face.compact ? 82 : 120)
                        : face.upper / 2 - height / 2
        Repeater {
            model: [
                {label: "湿度", number: face.num(face.now.humidityPercent, 0), unit: "%"},
                {label: "風速", number: face.num(face.now.windMps), unit: "m/s"},
                {label: "最高 / 最低", number: face.deg(face.today.maxTemperatureC) + " / " + face.deg(face.today.minTemperatureC), unit: ""}
            ]
            Column {
                required property var modelData
                required property int index
                width: secondary.width * [0.26, 0.32, 0.42][index]
                spacing: face.isClock ? 0 : 12
                Caption { text: modelData.label; font.pixelSize: face.isClock ? type.axis : 26 }
                HeroReading {
                    width: parent.width - 8
                    ink: face.colors.ink
                    number: modelData.number
                    unit: modelData.unit
                    size: face.isClock ? 40 : 58
                    unitSize: face.isClock ? 22 : 30
                    minimum: 24
                    gap: 5
                }
            }
        }
    }

    Item {
        anchors.bottom: parent.bottom
        width: parent.width
        height: face.band
        Caption {
            id: summary
            text: face.isClock ? "時間別予報" : "気温と降水確率"
            color: face.colors.ink
            font.pixelSize: 25
        }
        Caption {
            anchors.right: parent.right
            anchors.baseline: summary.baseline
            text: face.isClock ? "降水確率" : "破線は予報  ·  °C"
            font.pixelSize: type.axis
        }
        Caption {
            anchors.centerIn: parent
            visible: !face.hours.length
            text: "時間別予報を取得できません"
        }
        Item {
            anchors.top: summary.bottom
            anchors.topMargin: 12
            anchors.bottom: parent.bottom
            width: parent.width
            Repeater {
                model: face.hours
                Item {
                    id: column
                    required property int index
                    required property var modelData
                    width: parent.width / Math.max(1,face.hours.length)
                    height: parent.height
                    x: index * width
                    Caption {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: sceneState.localLabel(column.modelData.time || column.modelData.observedAtUtc || "").split(" ")[0]
                        font.family: type.numberFamily
                        font.pixelSize: face.compact ? 23 : 26
                    }
                    WeatherIcon {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: face.compact ? 32 : 40
                        width: face.compact ? 53 : 68
                        height: width
                        condition: column.modelData.condition || ""
                        muted: face.colors.muted
                        accent: face.colors.weather
                        sunshine: face.colors.gold
                    }
                    Caption {
                        anchors.horizontalCenter: parent.horizontalCenter
                        y: face.compact ? 86 : 110
                        text: face.deg(column.modelData.temperatureC)
                        font.family: type.numberFamily
                        font.pixelSize: face.compact ? 37 : type.value
                        color: face.colors.ink
                    }
                    Caption {
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: face.compact ? 4 : 12
                        text: Number.isFinite(column.modelData.rainChancePercent) ?
                            face.num(column.modelData.rainChancePercent, 0) + "%" : "—"
                        color: column.modelData.rainChancePercent > 0 ? face.colors.weather : face.colors.muted
                        font.family: type.numberFamily
                        font.pixelSize: face.compact ? 23 : 26
                    }
                }
            }
            ForecastChart {
                visible: !face.isClock && face.hours.length > 0
                y: face.compact ? 139 : 176
                width: parent.width
                height: Math.max(24, parent.height - y - 58)
                points: visible ? face.hours : []
                background: face.colors.background
                accent: face.colors.weather
            }
        }
    }
}
