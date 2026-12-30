import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    id: window
    width: previewWidth
    height: previewHeight
    visible: true
    visibility: isWindowed ? Window.Windowed : Window.FullScreen
    title: "Pixovue"
    color: paletteTokens.background

    property string currentScene: startScene
    property string returnScene: "clock"
    property bool paused: freezeRotation
    readonly property var paletteTokens: themeController.colors
    readonly property var snapshot: sceneState.snapshot
    readonly property var weather: snapshot.weather || ({})
    readonly property var conditionsNow: weather.current || ({})
    readonly property var weatherSource: weather.source || ({})
    readonly property var activeAlert: (snapshot.disasters || {}).active || ({})
    readonly property bool freshWeather: weather.status === "ok" || weather.status === "partial" || weather.status === "ready"
    readonly property bool staleWeather: weather.status === "stale"
    readonly property var hours: (freshWeather || staleWeather) ? (weather.forecast || []).slice(0, 8) : []
    readonly property var days: (freshWeather || staleWeather) ? (weather.daily || []).slice(0, 7) : []
    readonly property bool weatherScene: currentScene === "weather"
    readonly property bool forecastScene: currentScene === "forecast"
    readonly property bool journeyScene: currentScene === "journey"
    readonly property bool galleryScene: currentScene === "gallery"
    readonly property bool settingsScene: currentScene === "settings"
    readonly property color accent: weatherScene || forecastScene ? paletteTokens.weather : paletteTokens.accent
    readonly property bool quiet: sceneState.night && !sceneState.majorAlert && !settingsScene
    readonly property string displayedWeatherStatus: {
        if (staleWeather) return "期限切れ · 最後に確認した予報"
        if (weather.status === "partial") return "一部の予報を取得できません"
        if (!freshWeather) return "天気データを取得できません"
        return ""
    }

    function valueText(value, unit) {
        return typeof value === "number" && Number.isFinite(value) ? String(value) + unit : "—"
    }
    function labelledTime(value) {
        if (typeof value !== "string" || value.length < 16) return "—"
        return sceneState.localLabel(value)
    }
    function showSettings() {
        if (!settingsScene) {
            returnScene = currentScene
            currentScene = "settings"
        }
    }
    function closeSettings() {
        themeController.discard()
        currentScene = returnScene
    }
    function navigate() {
        if (!settingsScene && !sceneState.majorAlert && !quiet) {
            const scenes = ["clock", "weather", "journey", "gallery"]
            currentScene = scenes[(scenes.indexOf(currentScene) + 1) % scenes.length]
        }
    }
    onCurrentSceneChanged: {
        if (currentScene === "gallery") sceneState.select(galleryPane && galleryPane.masterpieces ? "gallery-masterpieces" : "gallery")
        else sceneState.select(currentScene === "forecast" ? "weather" : currentScene)
    }
    Component.onCompleted: sceneState.select(startScene === "forecast" ? "weather" : startScene)

    Shortcut { sequence: "Left"; enabled: !window.settingsScene; onActivated: window.navigate() }
    Shortcut { sequence: "Right"; enabled: !window.settingsScene; onActivated: window.navigate() }
    Shortcut { sequence: "Space"; enabled: !window.settingsScene && !sceneState.majorAlert; onActivated: window.paused = !window.paused }
    Shortcut { sequence: "Escape"; enabled: !sceneState.majorAlert; onActivated: if (window.settingsScene) window.closeSettings() }
    Timer {
        interval: 30000
        running: !window.paused && !window.settingsScene && !window.forecastScene && !window.quiet &&
                 !sceneState.majorAlert && !(window.galleryScene && galleryPane.detail)
        repeat: true
        onTriggered: window.navigate()
    }

    component Reading: Text {
        color: paletteTokens.ink
        font.family: "Manrope"
        font.pixelSize: 18
        textFormat: Text.PlainText
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }

    component Action: Button {
        id: key
        activeFocusOnTab: true
        background: Rectangle {
            radius: 6
            color: key.down ? paletteTokens.rule : paletteTokens.surface
            border.width: key.activeFocus ? 2 : 1
            border.color: key.activeFocus ? paletteTokens.settings : paletteTokens.control
        }
        contentItem: Reading {
            text: key.text
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: 15
            color: key.enabled ? paletteTokens.ink : paletteTokens.muted
        }
    }

    Item {
        id: stage
        anchors.centerIn: parent
        width: 1280
        height: Math.min(800, Math.max(720, window.height / scale))
        scale: Math.max(0.1, Math.min(window.width / 1280, window.height / 720))
        clip: true

        Item {
            id: content
            anchors.fill: parent
            anchors.margins: 42
            anchors.topMargin: 28
            anchors.bottomMargin: 20
            enabled: !sceneState.majorAlert

            RowLayout {
                id: header
                width: parent.width
                height: 48
                visible: !window.quiet
                Reading {
                    text: window.settingsScene ? "設定 / 外観・自動テーマ"
                        : window.forecastScene ? "週間予報"
                        : window.journeyScene ? "今日の移動"
                        : window.galleryScene ? "Gallery"
                        : window.weatherScene ? "天気" : sceneState.date
                    font.pixelSize: window.currentScene === "clock" ? 23 : 30
                    font.bold: true
                    Layout.fillWidth: true
                }
                Reading {
                    text: (weather.location && weather.location.label ? weather.location.label + "  ·  " : "") + sceneState.zone
                    color: paletteTokens.muted
                    font.pixelSize: 16
                    visible: !window.settingsScene
                }
                Action { text: "設定"; visible: !window.settingsScene; onClicked: window.showSettings() }
            }

            ThemePanel {
                visible: window.settingsScene
                anchors.fill: parent
                anchors.topMargin: header.height + 22
                paletteTokens: window.paletteTokens
                onDismissed: window.closeSettings()
                onSaved: window.currentScene = window.returnScene
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.topMargin: header.height + 20
                spacing: 10
                visible: !window.quiet && !window.settingsScene && !window.journeyScene && !window.galleryScene
                RowLayout {
                    Layout.preferredHeight: stage.height * 0.47
                    Layout.maximumHeight: stage.height * 0.47
                    Layout.fillHeight: false
                    Layout.fillWidth: true
                    spacing: 18

                    Rectangle {
                        id: clockCard
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 770
                        radius: 22
                        color: paletteTokens.surface
                        visible: !window.weatherScene && !window.forecastScene
                        Reading {
                            x: 26; y: 6
                            width: parent.width - 52
                            height: parent.height * 0.72
                            text: sceneState.time
                            font.pixelSize: 228
                            fontSizeMode: Text.Fit
                            minimumPixelSize: 150
                        }
                        Reading {
                            x: 28; anchors.bottom: parent.bottom
                            anchors.bottomMargin: 40
                            width: parent.width - 56
                            text: sceneState.synchronized ? sceneState.zone : "時刻未同期"
                            color: paletteTokens.muted
                            font.pixelSize: 22
                        }
                    }

                    Rectangle {
                        id: conditions
                        Layout.fillHeight: true
                        Layout.fillWidth: !window.weatherScene
                        Layout.preferredWidth: window.weatherScene ? 380 : 410
                        radius: 22
                        color: paletteTokens.surface
                        visible: !window.forecastScene
                        WeatherIcon {
                            anchors.right: parent.right
                            anchors.rightMargin: 18
                            y: 24
                            width: 104; height: width
                            condition: window.freshWeather || window.staleWeather ? conditionsNow.condition || "" : ""
                            muted: paletteTokens.muted; accent: window.accent; sunshine: paletteTokens.gold
                        }
                        Reading {
                            x: 24; y: 22
                            text: "現在の天気"
                            font.bold: true
                        }
                        Reading {
                            x: 24; y: 70
                            width: conditions.width - 132
                            height: 110
                            text: valueText(freshWeather || staleWeather ? conditionsNow.temperatureC : undefined, "°C")
                            color: window.accent
                            font.pixelSize: 88
                            fontSizeMode: Text.Fit
                            minimumPixelSize: 43
                        }
                        Reading {
                            x: 24; y: 200
                            width: conditions.width - 48
                            text: (freshWeather || staleWeather ? conditionsNow.condition || "天候不明" : "天候不明") +
                                "  ·  体感 " + valueText(freshWeather || staleWeather ? conditionsNow.apparentTemperatureC : undefined, "°C")
                            font.pixelSize: 17
                        }
                        RowLayout {
                            x: 24
                            width: conditions.width - 48
                            anchors.bottom: conditions.bottom
                            anchors.bottomMargin: 22
                            spacing: 8
                            Repeater {
                                model: [
                                    {name: "湿度", value: valueText(freshWeather || staleWeather ? conditionsNow.humidityPercent : undefined, "%")},
                                    {name: "風速", value: valueText(freshWeather || staleWeather ? conditionsNow.windMps : undefined, "m/s")},
                                    {name: "最高 / 最低", value: valueText(days.length ? days[0].maxTemperatureC : undefined, "°") +
                                        " / " + valueText(days.length ? days[0].minTemperatureC : undefined, "°")}
                                ]
                                ColumnLayout {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    Reading { text: modelData.name; color: paletteTokens.muted; font.pixelSize: 15 }
                                    Reading { text: modelData.value; font.pixelSize: 23 }
                                }
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: window.weatherScene
                        spacing: 4
                        Reading { text: "時間別気温"; font.bold: true }
                        Reading { text: "°C · 破線は予報"; color: paletteTokens.muted; font.pixelSize: 13 }
                        ForecastChart {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            points: hours; ink: paletteTokens.muted; rule: paletteTokens.rule; accent: window.accent
                        }
                    }
                    ColumnLayout {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        visible: window.forecastScene
                        Reading { text: "7日間の予報"; font.bold: true; font.pixelSize: 28 }
                        Reading { text: days.length === 0 ? "週間予報を取得できません" : ""; color: paletteTokens.muted }
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Repeater {
                                model: days
                                ColumnLayout {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    Layout.alignment: Qt.AlignTop
                                    Reading { text: modelData.date || "—"; color: paletteTokens.muted }
                                    WeatherIcon {
                                        Layout.preferredWidth: 54; Layout.preferredHeight: 54
                                        condition: modelData.condition || ""
                                        muted: paletteTokens.muted; accent: window.accent; sunshine: paletteTokens.gold
                                    }
                                    Reading { text: valueText(modelData.maxTemperatureC, "°") + " / " + valueText(modelData.minTemperatureC, "°") }
                                    Reading { text: valueText(modelData.rainChancePercent, "%"); color: paletteTokens.muted }
                                }
                            }
                        }
                    }
                }

                Reading {
                    text: "今後8時間"
                    font.bold: true
                    color: paletteTokens.muted
                    visible: !window.forecastScene
                }
                RowLayout {
                    id: hourly
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: hours.length > 0 ? 158 : 36
                    visible: !window.forecastScene
                    spacing: 8
                    Repeater {
                        model: hours
                        Item {
                            required property int index
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Rectangle {
                                width: 1
                                height: parent.height
                                color: paletteTokens.rule
                                visible: index > 0
                            }
                            ColumnLayout {
                                anchors.top: parent.top
                                anchors.horizontalCenter: parent.horizontalCenter
                                spacing: 5
                                Reading {
                                    text: labelledTime(modelData.time || modelData.observedAtUtc)
                                    color: paletteTokens.muted
                                    Layout.alignment: Qt.AlignHCenter
                                    font.pixelSize: 14
                                }
                                WeatherIcon {
                                    Layout.preferredWidth: 50; Layout.preferredHeight: 50
                                    Layout.alignment: Qt.AlignHCenter
                                    condition: modelData.condition || ""
                                    muted: paletteTokens.muted; accent: window.accent; sunshine: paletteTokens.gold
                                }
                                Reading {
                                    text: valueText(modelData.temperatureC, "°")
                                    Layout.alignment: Qt.AlignHCenter
                                    font.pixelSize: 28
                                }
                                Reading {
                                    text: valueText(modelData.rainChancePercent, "%")
                                    color: paletteTokens.muted
                                    Layout.alignment: Qt.AlignHCenter
                                    font.pixelSize: 15
                                }
                            }
                        }
                    }
                    Reading { visible: hours.length === 0; text: "時間別予報を取得できません"; color: paletteTokens.muted }
                }
                Item { Layout.fillHeight: true; visible: window.forecastScene }
                Reading {
                    Layout.fillWidth: true
                    text: !sceneState.connected ? "Core に接続できません · 最後に確認した情報" : displayedWeatherStatus
                    visible: text.length > 0
                    color: paletteTokens.gold
                    font.pixelSize: 15
                }
                Rectangle { Layout.fillWidth: true; height: 1; color: paletteTokens.rule }
                RowLayout {
                    Layout.fillWidth: true
                    Reading {
                        Layout.fillWidth: true
                        text: (weatherSource.name || "天気情報") + (weatherSource.observedAt ?
                            "  ·  観測 " + labelledTime(weatherSource.observedAt) : "")
                        color: paletteTokens.muted
                        font.pixelSize: 14
                    }
                    Action {
                        text: window.forecastScene ? "天気に戻る" : "週間予報"
                        onClicked: window.currentScene = window.forecastScene ? "weather" : "forecast"
                    }
                    Action { text: window.paused ? "巡回再開" : "一時停止"; enabled: !freezeRotation; onClicked: window.paused = !window.paused }
                    Action { text: "次のシーン"; enabled: !window.forecastScene; onClicked: window.navigate() }
                }
            }

            JourneyPane {
                visible: window.journeyScene && !window.quiet
                anchors.fill: parent
                anchors.topMargin: header.height + 16
                anchors.bottomMargin: 52
                colors: paletteTokens
                journey: snapshot.journey || ({})
            }
            GalleryPane {
                id: galleryPane
                visible: window.galleryScene && !window.quiet
                anchors.fill: parent
                anchors.topMargin: header.height + 16
                anchors.bottomMargin: 52
                colors: paletteTokens
                gallery: snapshot.gallery || ({})
                usable: sceneState.galleryUsable
                initialDetail: freezeRotation && gallery.previewDetail === true
                initialMasterpieces: freezeRotation && gallery.previewMasterpieces === true
                onRequestedScene: (sceneId) => sceneState.select(sceneId)
            }
            Action {
                visible: (window.journeyScene || window.galleryScene) && !window.quiet
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                text: "次のシーン"
                onClicked: window.navigate()
            }

            Column {
                anchors.centerIn: parent
                visible: window.quiet
                spacing: 10
                Reading { text: sceneState.time; color: paletteTokens.ink; font.pixelSize: 206 }
                Reading { text: sceneState.date; color: paletteTokens.muted; font.pixelSize: 25; anchors.horizontalCenter: parent.horizontalCenter }
            }
            Action {
                visible: window.quiet
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                text: "設定"
                onClicked: window.showSettings()
            }
        }

        Rectangle {
            anchors.fill: parent
            z: 100
            visible: sceneState.majorAlert
            color: paletteTokens.background
            MouseArea { anchors.fill: parent; preventStealing: true }
            Column {
                anchors.fill: parent
                anchors.margins: 48
                spacing: 24
                Rectangle { width: parent.width; height: 10; color: paletteTokens.alert }
                Reading {
                    width: parent.width
                    text: activeAlert.training === true ? "訓練・合成データ  実際の警報ではありません" : "防災情報"
                    color: paletteTokens.alert
                    font.bold: true
                    font.pixelSize: 24
                }
                Reading {
                    width: parent.width
                    text: activeAlert.title || "重大警報"
                    color: paletteTokens.alert
                    font.bold: true
                    font.pixelSize: 52
                }
                Reading {
                    width: parent.width
                    text: activeAlert.message || "公式の最新情報を確認してください"
                    wrapMode: Text.Wrap
                    elide: Text.ElideNone
                    font.pixelSize: 30
                }
            }
        }
    }
}
