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
    palette.window: paletteTokens.background
    palette.windowText: paletteTokens.ink
    palette.base: paletteTokens.surface
    palette.text: paletteTokens.ink
    palette.placeholderText: paletteTokens.muted
    palette.button: paletteTokens.surface
    palette.buttonText: paletteTokens.ink
    palette.highlight: paletteTokens.settings
    palette.highlightedText: paletteTokens.onAccent

    property string currentScene: startScene
    property string returnScene: "clock"
    property bool paused: freezeRotation
    property string dismissedAlert: ""
    readonly property var route: screenRoutes[currentScene] || screenRoutes.clock
    readonly property string family: currentScene === "theme-night-override" ? "night" : route.family || "clock"
    readonly property var rotationDefault: ["clock", "weather", "forecast", "markets", "indoor", "news",
        "journey", "traffic", "astronomy", "cost", "night", "infra", "infra-world", "internet-health",
        "earth", "air-quality", "space-weather", "transit", "fuel-prices", "cost-of-living",
        "outdoor-conditions", "satellite", "day-night", "gallery", "my-infra"]
    readonly property var rotation: (snapshot.settings || {}).rotation || []
    readonly property var runningScenes: rotation.length
        ? rotation.filter(row => row.enabled).map(row => row.sceneId) : rotationDefault
    readonly property var rotationEntry: rotation.find(row => row.sceneId === family) || ({})
    readonly property bool weatherFamily: ["clock", "weather", "forecast", "night"].includes(family)
    readonly property bool settingsFamily: ["settings", "theme", "linux", "startup", "diagnostic", "status"].includes(family)
    readonly property bool cancelling: !sceneState.majorAlert && !!observedNotice.cancelled && !freezeRotation
    readonly property bool majorVisible: (sceneState.majorAlert || cancelling) && activeAlertKey !== dismissedAlert
    readonly property string activeAlertKey: cancelling ? "cancel/" + observedNotice.eventKey + "/" + observedNotice.reportedAt :
        String(activeAlert.eventKey || activeAlert.key || activeAlert.eventId || "") +
        "/" + String(activeAlert.revision || activeAlert.reportedAt || "")
    readonly property var paletteTokens: themeController.colors
    readonly property var snapshot: sceneState.snapshot
    readonly property var weather: snapshot.weather || ({})
    readonly property var conditionsNow: weather.current || ({})
    readonly property var warningFeed: (snapshot["weather-alert"] || {}).payload || ({})
    readonly property var warning: (warningFeed.alerts || warningFeed.warnings || [])[0] || ({})
    readonly property var observedNotice: (snapshot.disasters || {}).notice || ({})
    readonly property string banner: observedNotice.title || observedNotice.message || activeAlert.title ||
                                     warning.name || warning.title || warning.message || ""
    readonly property string bannerTarget: observedNotice.cancelled ? "earthquake-cancel" :
        observedNotice.title || activeAlert.title ? (activeAlert.kind === "tsunami" ? "tsunami-warning" :
        activeAlert.category === "eew-forecast" ? "eew-forecast" : "earthquake-warning") : "weather-alert"
    readonly property var weatherSource: weather.source || ({})
    readonly property var activeAlert: (snapshot.disasters || {}).active || ({})
    readonly property bool freshWeather: weather.status === "ok" || weather.status === "partial" || weather.status === "ready"
    readonly property bool staleWeather: weather.status === "stale"
    readonly property var hours: (freshWeather || staleWeather) ? (weather.forecast || []).slice(0, 8) : []
    readonly property var days: (freshWeather || staleWeather) ? (weather.daily || []).slice(0, 7) : []
    readonly property var dayTemperatures: days.reduce((values, day) => values.concat([day.minTemperatureC, day.maxTemperatureC]), [])
        .filter(value => typeof value === "number" && Number.isFinite(value))
    readonly property real lowForecast: dayTemperatures.length ? Math.min(...dayTemperatures) : 0
    readonly property real highForecast: dayTemperatures.length ? Math.max(...dayTemperatures) : 1
    function positionTemperature(value, width) {
        return width * (value - lowForecast) / Math.max(1, highForecast - lowForecast)
    }
    readonly property bool weatherScene: family === "weather"
    readonly property bool forecastScene: family === "forecast"
    readonly property bool journeyScene: family === "journey"
    readonly property bool galleryScene: family === "gallery"
    readonly property bool settingsScene: settingsFamily
    readonly property color accent: ({sky: paletteTokens.weather, atlas: paletteTokens.atlas, solar: paletteTokens.solar,
        olive: paletteTokens.olive, ink: paletteTokens.accent, alert: paletteTokens.alert})[route.accent]
        || paletteTokens.settings
    readonly property bool quiet: (sceneState.night || family === "night") && !majorVisible && !settingsScene
    readonly property string displayedWeatherStatus: {
        if (staleWeather) return "期限切れ · 最後に確認した予報"
        if (weather.status === "partial") return "一部の予報を取得できません"
        if (!freshWeather) return "天気データを取得できません"
        return ""
    }

    function weatherConditionText(conditionLabel, condition) {
        const label = typeof conditionLabel === "string" ? conditionLabel.trim() : ""
        if (label) return label
        const raw = typeof condition === "string" ? condition.trim() : ""
        if (!raw) return "—"
        if (/[\u3040-\u30ff\u3400-\u9fff]/.test(raw)) return raw
        // Legacy snapshots use a compact English icon category.
        const labels = {clear: "晴れ", cloudy: "くもり", fog: "霧", rain: "雨", snow: "雪",
                        thunderstorm: "雷雨"}
        return labels[raw.toLowerCase()] || "天候不明"
    }

    function valueText(value, unit) {
        return typeof value === "number" && Number.isFinite(value) ? String(value) + unit : "—"
    }
    function labelledTime(value) {
        if (typeof value !== "string" || value.length < 16) return "—"
        return sceneState.localLabel(value)
    }
    function openScene(target) {
        if (screenRoutes[target]) currentScene = target
    }
    function showSettings() {
        if (!settingsScene) {
            returnScene = currentScene
            openScene("settings-1")
        }
    }
    function closeSettings() {
        themeController.discard()
        openScene(returnScene)
    }
    function goBack() {
        if (settingsScene) settingsPane.leave()
        else if (route.back) openScene(route.back)
        else openScene("clock")
    }
    function navigate(direction = 1) {
        if (settingsScene || majorVisible || (quiet && family !== "night")) return
        const scenes = runningScenes.length ? runningScenes : ["clock"]
        const index = scenes.indexOf(family)
        openScene(index < 0 ? scenes[0] : scenes[(index + direction + scenes.length) % scenes.length])
    }
    function selectCoreScene() {
        if (settingsScene) {
            // Leave the previous private feed while the dashboard is hidden.
            sceneState.select("clock")
            return
        }
        if (family === "forecast" || family === "night") sceneState.select(family === "forecast" ? "weather" : "clock")
        else if (family === "gallery") {
            // GalleryPane can also queue a library lookup during this transition.
            // Both paths must select the same artwork, regardless of callback order.
            if (galleryPane && galleryPane.libraryView && galleryPane.selectedLibraryId && !freezeRotation)
                sceneState.select("gallery-detail:" + galleryPane.selectedLibraryId)
            else sceneState.select(currentScene.startsWith("gallery-masterpieces") ? "gallery-masterpieces" : "gallery")
        } else if (family === "disaster") sceneState.select(currentScene)
        else if (currentScene === "journey-altitude-detail") sceneState.select("journey-elevation")
        else if (currentScene.startsWith("infra-aws-detail")) sceneState.select("infra-regions")
        else if (currentScene.startsWith("infra-event-detail") && appliancePane && appliancePane.infraEventId)
            sceneState.select("infra-event:" + appliancePane.infraEventId)
        else sceneState.select(currentScene.includes("space-weather-") ? currentScene : family)
    }
    // currentScene can change before the derived route and family bindings.
    // Read them once Qt has applied every binding for the new scene.
    onCurrentSceneChanged: Qt.callLater(window.selectCoreScene)
    onObservedNoticeChanged: {
        if (!freezeRotation && currentScene === "earthquake-cancel" && !observedNotice.cancelled)
            goBack()
    }
    Component.onCompleted: selectCoreScene()

    Shortcut { sequence: "Left"; enabled: !window.settingsScene && !window.majorVisible; onActivated: window.navigate(-1) }
    Shortcut { sequence: "Right"; enabled: !window.settingsScene && !window.majorVisible; onActivated: window.navigate(1) }
    Shortcut { sequence: "Space"; enabled: !window.settingsScene && !window.majorVisible; onActivated: window.paused = !window.paused }
    Shortcut { sequence: "S"; enabled: !window.settingsScene && !window.majorVisible; autoRepeat: false; onActivated: window.showSettings() }
    Shortcut { sequence: "Escape"; enabled: !window.settingsScene && !window.majorVisible; onActivated: window.goBack() }
    Timer {
        readonly property bool smart: (snapshot.settings || {}).smartRotation === true
        interval: 1000 * Math.max(smart ? 30 : 5, window.rotationEntry.seconds || 30)
        running: !window.paused && (snapshot.settings || {}).rotationEnabled !== false && !window.settingsScene && (!window.quiet || window.family === "night") &&
                 !window.majorVisible && !window.route.back && !(window.galleryScene && galleryPane.detail)
        repeat: true
        onTriggered: {
            if (smart && !window.quiet) window.openScene(smartRotation.next(window.rotation, window.family, window.snapshot))
            else window.navigate()
        }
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
            color: key.down ? paletteTokens.rule : "transparent"
            border.width: key.activeFocus ? 2 : 0
            border.color: paletteTokens.settings
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: paletteTokens.rule }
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
        width: 1600
        height: Math.min(1000, Math.max(900, window.height / scale))
        scale: Math.max(0.1, Math.min(window.width / 1600, window.height / 900))
        clip: true

        Item {
            id: content
            anchors.fill: parent
            anchors.margins: 42
            anchors.topMargin: 28
            anchors.bottomMargin: 20
            enabled: !window.majorVisible
            visible: window.family !== "disaster" && !window.majorVisible

            Item {
                id: panoramaRegion
                anchors.top: parent.top
                anchors.topMargin: -28
                anchors.right: parent.right
                anchors.rightMargin: -42
                width: parent.width * 0.82 + 42
                height: parent.height * 0.63
                visible: window.family === "clock" && !window.quiet && panorama.status === Image.Ready
                readonly property color background: paletteTokens.background
                readonly property color transparentBackground: Qt.rgba(background.r, background.g, background.b, 0)
                Image {
                    id: panorama
                    anchors.fill: parent
                    source: (snapshot.appearance || {}).panorama || ""
                    sourceSize.width: 1600
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    opacity: String(paletteTokens.onAccent) === "#ffffff" ? 0.25 : 0.68
                }
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: panoramaRegion.background }
                        GradientStop { position: 0.50; color: panoramaRegion.transparentBackground }
                    }
                }
                Rectangle {
                    anchors.fill: parent
                    gradient: Gradient {
                        GradientStop { position: 0.60; color: panoramaRegion.transparentBackground }
                        GradientStop { position: 1; color: panoramaRegion.background }
                    }
                }
            }

            RowLayout {
                id: header
                width: parent.width
                height: 76
                visible: !window.quiet && !window.galleryScene
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 20
                    Reading {
                        text: window.family === "clock" ? sceneState.date : window.route.title
                        font.pixelSize: window.family === "clock" ? 29 : 42
                    }
                    Reading {
                        Layout.maximumWidth: 540
                        Layout.fillWidth: true
                        text: weather.location && window.weatherFamily && window.family !== "clock"
                              ? weather.location.label || "" : ""
                        visible: text.length > 0
                        color: paletteTokens.muted
                    }
                }
                Item { Layout.fillWidth: true }
                Reading {
                    Layout.preferredWidth: 220
                    Layout.maximumWidth: 220
                    Layout.fillWidth: false
                    horizontalAlignment: Text.AlignRight
                    text: sceneState.time + "  ·  " + sceneState.zone
                    color: paletteTokens.muted
                    font.pixelSize: 24
                    visible: window.family !== "clock"
                }
                Action { Layout.fillWidth: false; Layout.preferredWidth: 90; Layout.maximumWidth: 90; text: "戻る"; visible: !!window.route.back && !window.settingsScene; onClicked: window.goBack() }
                Action { Layout.fillWidth: false; Layout.preferredWidth: 112; Layout.maximumWidth: 112; text: "設定 (S)"; visible: !window.settingsScene; onClicked: window.showSettings() }
            }
            Rectangle {
                anchors.top: header.bottom
                width: parent.width
                height: 1
                color: paletteTokens.rule
                visible: header.visible && window.family !== "clock"
            }

            SettingsPane {
                id: settingsPane
                visible: window.settingsScene
                anchors.fill: parent
                anchors.topMargin: header.height + 20
                caseId: window.currentScene
                paletteTokens: window.paletteTokens
                snapshot: window.snapshot
                routes: screenRoutes
                sceneIds: window.rotationDefault
                onOpened: target => window.openScene(target)
                onDismissed: window.closeSettings()
            }

            AppliancePane {
                id: appliancePane
                visible: !window.weatherFamily && !window.settingsScene && !window.journeyScene && !window.galleryScene && !window.quiet
                anchors.fill: parent
                anchors.topMargin: header.height + 14
                colors: window.paletteTokens
                accent: window.accent
                family: window.family
                caseId: window.currentScene
                route: window.route
                routes: screenRoutes
                snapshot: window.snapshot
                connected: sceneState.connected
                geography: landFeatures
                onOpened: target => window.openScene(target)
                onSourceSelected: target => sceneState.select(target)
                onNext: window.navigate()
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.topMargin: header.height + 20
                spacing: 10
                visible: !window.quiet && window.weatherFamily
                Rectangle {
                    Layout.fillWidth: true
                    Layout.preferredHeight: window.banner.length ? 74 : 0
                    visible: window.banner.length > 0
                    color: paletteTokens.surface
                    Rectangle { width: 5; height: parent.height; color: paletteTokens.alert }
                    Reading {
                        anchors.fill: parent
                        anchors.margins: 16
                        text: window.banner
                        color: paletteTokens.alert
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                    }
                    TapHandler { onTapped: window.openScene(window.bannerTarget) }
                }
                RowLayout {
                    Layout.preferredHeight: stage.height * (window.forecastScene ? 0.73 : 0.47)
                    Layout.maximumHeight: stage.height * (window.forecastScene ? 0.73 : 0.47)
                    Layout.fillHeight: false
                    Layout.fillWidth: true
                    spacing: 18

                    Item {
                        id: clockCard
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        Layout.preferredWidth: 770
                        visible: !window.weatherScene && !window.forecastScene
                        Reading {
                            x: 26; y: 6
                            width: parent.width - 52
                            height: parent.height * 0.72
                            text: sceneState.time
                            font.family: "Noto Serif CJK JP"
                            font.pixelSize: 345
                            fontSizeMode: Text.Fit
                            minimumPixelSize: 150
                        }
                        Reading {
                            x: 28; anchors.bottom: parent.bottom
                            anchors.bottomMargin: 40
                            width: parent.width - 56
                            text: sceneState.synchronized ?
                                [weather.location ? weather.location.label : "", sceneState.zone].filter(Boolean).join("  ·  ")
                                : "時刻未同期"
                            color: paletteTokens.muted
                            font.pixelSize: 22
                        }
                    }

                    Item {
                        id: conditions
                        Layout.fillHeight: true
                        Layout.fillWidth: !window.weatherScene
                        Layout.preferredWidth: window.weatherScene ? 380 : 410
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
                            text: (freshWeather || staleWeather ?
                                weatherConditionText(conditionsNow.conditionLabel, conditionsNow.condition) : "天候不明") +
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
                        Reading { text: "気温の範囲と降水確率"; color: paletteTokens.muted; font.pixelSize: 21 }
                        Reading { text: "週間予報を取得できません"; visible: !days.length; color: paletteTokens.muted }
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 18
                            Repeater {
                                model: days
                                Item {
                                    id: daily
                                    required property var modelData
                                    required property int index
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    Layout.preferredWidth: 1
                                    readonly property bool validRange: typeof modelData.minTemperatureC === "number" &&
                                        typeof modelData.maxTemperatureC === "number" &&
                                        modelData.minTemperatureC <= modelData.maxTemperatureC
                                    Rectangle { height: parent.height; width: 1; color: paletteTokens.rule; visible: daily.index > 0 }
                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.margins: 12
                                        spacing: 14
                                        Reading {
                                            Layout.alignment: Qt.AlignHCenter
                                            text: daily.modelData.date || "—"
                                            color: paletteTokens.muted
                                            font.pixelSize: 20
                                        }
                                        WeatherIcon {
                                            Layout.alignment: Qt.AlignHCenter
                                            Layout.preferredWidth: 72; Layout.preferredHeight: 72
                                            condition: daily.modelData.condition || ""
                                            muted: paletteTokens.muted; accent: window.accent; sunshine: paletteTokens.gold
                                        }
                                        Reading {
                                            Layout.alignment: Qt.AlignHCenter
                                            Layout.fillWidth: true
                                            text: weatherConditionText(daily.modelData.conditionLabel, daily.modelData.condition)
                                            horizontalAlignment: Text.AlignHCenter
                                            fontSizeMode: Text.Fit
                                            minimumPixelSize: 12
                                            font.pixelSize: 18
                                            maximumLineCount: 1
                                            elide: Text.ElideRight
                                        }
                                        Item {
                                            id: rangeTrack
                                            Layout.fillWidth: true
                                            Layout.fillHeight: true
                                            Layout.minimumHeight: 100
                                            readonly property real span: height - 8
                                            Rectangle {
                                                anchors.horizontalCenter: parent.horizontalCenter
                                                anchors.verticalCenter: parent.verticalCenter
                                                width: 2
                                                height: rangeTrack.span
                                                color: paletteTokens.rule
                                            }
                                            Rectangle {
                                                x: (parent.width - width) / 2
                                                y: 4 + rangeTrack.span - window.positionTemperature(daily.validRange ? daily.modelData.maxTemperatureC : 0, rangeTrack.span)
                                                width: 7
                                                radius: 3
                                                height: daily.validRange ? Math.max(7, window.positionTemperature(daily.modelData.maxTemperatureC, rangeTrack.span)
                                                    - window.positionTemperature(daily.modelData.minTemperatureC, rangeTrack.span)) : 0
                                                color: window.accent
                                                visible: daily.validRange
                                            }
                                        }
                                        Reading {
                                            Layout.alignment: Qt.AlignHCenter
                                            text: valueText(daily.modelData.maxTemperatureC, "°") + " / " + valueText(daily.modelData.minTemperatureC, "°")
                                            font.pixelSize: 24
                                        }
                                        Reading {
                                            Layout.alignment: Qt.AlignHCenter
                                            text: valueText(daily.modelData.rainChancePercent, "%")
                                            color: paletteTokens.muted
                                        }
                                    }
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
                    Action {
                        text: "気象警報"
                        onClicked: window.openScene("weather-alert")
                    }
                    Action {
                        visible: window.family === "clock"
                        text: "地震・津波"
                        onClicked: window.openScene("quake")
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
                elevation: snapshot["journey-elevation"] || ({})
                caseId: window.currentScene
                onOpened: target => window.openScene(target)
            }
            GalleryPane {
                id: galleryPane
                visible: window.galleryScene && !window.quiet
                anchors.fill: parent
                anchors.topMargin: 0
                anchors.bottomMargin: 52
                colors: paletteTokens
                gallery: snapshot.gallery || ({})
                usable: sceneState.galleryUsable
                caseId: window.currentScene
                preferences: snapshot.settings || ({})
                initialDetail: window.currentScene.endsWith("-detail") || (freezeRotation && gallery.previewDetail === true)
                initialMasterpieces: window.currentScene.startsWith("gallery-masterpieces") ||
                    (freezeRotation && gallery.previewMasterpieces === true)
                onRequestedScene: (sceneId) => sceneState.select(sceneId)
                onOpened: target => window.openScene(target)
                onSettings: window.showSettings()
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
                Reading { text: sceneState.time; color: "#C3AC8D"; font.family: "Noto Serif CJK JP"; font.pixelSize: 268 }
                Reading { text: sceneState.date; color: "#A69A85"; font.pixelSize: 25; anchors.horizontalCenter: parent.horizontalCenter }
            }
            Action {
                visible: window.quiet
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                text: "設定 (S)"
                onClicked: window.showSettings()
            }
        }

        Rectangle {
            anchors.fill: parent
            visible: window.quiet
            color: "#080D10"
            z: -1
        }
        AlertPane {
            anchors.fill: parent
            z: 100
            visible: window.majorVisible || window.family === "disaster"
            sceneId: window.majorVisible && window.cancelling ? "earthquake-cancel" :
                     window.majorVisible && !freezeRotation ? String(activeAlert.kind || "") :
                     window.family === "disaster" ? window.currentScene : String(activeAlert.kind || "")
            onActiveKeyChanged: { eventIndex = 0; page = 0 }
            disasters: snapshot.disasters || ({})
            reports: snapshot
            light: String(paletteTokens.onAccent) === "#ffffff"
            fixture: freezeRotation
            onMuteRequested: eventKey => sceneState.muteAlert(eventKey)
            onCloseRequested: {
                if (window.majorVisible) window.dismissedAlert = window.activeAlertKey
                else window.goBack()
            }
            onNavigate: target => {
                if (window.majorVisible) window.dismissedAlert = window.activeAlertKey
                window.openScene(target)
            }
        }
    }
}
