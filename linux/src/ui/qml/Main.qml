import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ScenePresentation.js" as Presentation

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

    DisplayTokens { id: type }
    property bool browsing: false
    readonly property bool variation: /^(clock|weather|forecast)-(dark|banner.*|freezing|expired|unsynced)$/.test(currentScene)
        || ["gallery-square", "gallery-vertical", "gallery-immersive", "gallery-loading", "gallery-unavailable"].includes(currentScene)
    readonly property bool detailPage: (!!route.back && !variation) || (galleryScene && galleryPane.detail)
    readonly property bool controls: dashboardKeys && (browsing || (detailPage && !quiet))
    readonly property var reception: snapshot.disasters || ({})
    readonly property string receptionIssue: {
        if (!sceneState.connected) return "Core 未接続"
        if (reception.ledgerHealthy === false) return "防災通知の記録異常"
        if (reception.eewGap) return "地震情報に受信空白"
        if (reception.connection === "disabled") return "地震情報の受信停止中"
        if (reception.connection === "receiving" || (freezeRotation && reception.connection === "fixture")) return ""
        return "地震情報の受信未確認"
    }
    function revealControls(forward) {
        browsing = true
        if (forward) {
            if (detailAction.visible) detailAction.forceActiveFocus(Qt.TabFocusReason)
            else settingsAction.forceActiveFocus(Qt.TabFocusReason)
        } else controlToggle.forceActiveFocus(Qt.BacktabFocusReason)
    }
    function hideControls() {
        browsing = false
        content.forceActiveFocus()
    }
    property string currentScene: startScene
    property string returnScene: "clock"
    property bool paused: freezeRotation
    property string dismissedAlert: ""
    readonly property var route: screenRoutes[currentScene] || screenRoutes.clock
    readonly property string family: currentScene === "theme-night-override" ? "night" : route.family || "clock"
    readonly property var rotationDefault: ["clock", "weather", "forecast", "markets", "indoor", "news",
        "journey", "traffic", "astronomy", "cost", "infra", "infra-world", "internet-health",
        "earth", "air-quality", "space-weather", "transit", "fuel-prices", "cost-of-living",
        "outdoor-conditions", "satellite", "day-night", "gallery", "my-infra"]
    readonly property var rotation: (snapshot.settings || {}).rotation || []
    readonly property var runningScenes: rotation.length
        ? rotation.filter(row => row.enabled && row.sceneId !== "night").map(row => row.sceneId) : rotationDefault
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
        return typeof value === "number" && Number.isFinite(value) ? Presentation.formatted(value, unit === "%" ? 0 : 1) + unit : "—"
    }
    function labelledTime(value) {
        if (typeof value !== "string" || value.length < 16) return "—"
        return sceneState.localLabel(value)
    }
    function openScene(target) {
        if (screenRoutes[target]) currentScene = target
    }
    readonly property bool dashboardKeys: !settingsScene && !majorVisible && family !== "disaster"
    readonly property string primaryDetail: {
        if (!dashboardKeys || quiet || route.back || galleryScene) return ""
        if (family === "clock") return "weather"
        if (family === "weather") return "forecast"
        return (route.targets || []).find(target => screenRoutes[target]?.back === currentScene) || ""
    }
    readonly property bool buttonFocused: !!activeFocusItem && typeof activeFocusItem.clicked === "function"
        && activeFocusItem.visible && activeFocusItem.enabled
    function activateSelection() {
        const item = activeFocusItem
        if (buttonFocused) {
            item.clicked()
        } else if (dashboardKeys && galleryScene && !quiet && !galleryPane.exhibition) {
            galleryPane.toggleDetail()
        } else if (primaryDetail) {
            openScene(primaryDetail)
        }
    }
    function moveFocus(forward) {
        if (dashboardKeys && !controls) {
            revealControls(forward)
            return
        }
        const next = (activeFocusItem || content).nextItemInFocusChain(forward)
        if (next) next.forceActiveFocus(forward ? Qt.TabFocusReason : Qt.BacktabFocusReason)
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
        else if (galleryScene && galleryPane.detail) galleryPane.toggleDetail()
        else if (route.back) openScene(route.back)
        else if (forecastScene) openScene("weather")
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
    onCurrentSceneChanged: {
        browsing = false
        // Do not carry focus on a header button into the next dashboard.
        if (!majorVisible && screenRoutes[currentScene]?.family !== "disaster"
                && rotationDefault.includes(screenRoutes[currentScene]?.family))
            content.forceActiveFocus()
        Qt.callLater(window.selectCoreScene)
    }
    onObservedNoticeChanged: {
        if (!freezeRotation && currentScene === "earthquake-cancel" && !observedNotice.cancelled)
            goBack()
    }
    Component.onCompleted: selectCoreScene()

    // Alerts only accept activation of an explicitly focused action.
    readonly property bool alertKeys: majorVisible || family === "disaster"
    Shortcut { sequences: ["Return", "Enter"]; enabled: window.dashboardKeys || (window.alertKeys && window.buttonFocused); autoRepeat: false; onActivated: window.activateSelection() }
    Shortcut { sequences: ["Tab", "Backtab"]; enabled: window.dashboardKeys && !window.controls
        onActivated: window.revealControls(true) }
    Shortcut { sequence: "Down"; enabled: window.dashboardKeys || window.alertKeys; onActivated: window.moveFocus(true) }
    Shortcut { sequence: "Up"; enabled: window.dashboardKeys || window.alertKeys; onActivated: window.moveFocus(false) }
    Shortcut { sequence: "Left"; enabled: !window.settingsScene && !window.majorVisible; onActivated: window.navigate(-1) }
    Shortcut { sequence: "Right"; enabled: !window.settingsScene && !window.majorVisible; onActivated: window.navigate(1) }
    Shortcut { sequence: "Space"; enabled: window.dashboardKeys && !window.buttonFocused; onActivated: window.paused = !window.paused }
    Shortcut { sequence: "S"; enabled: !window.settingsScene && !window.majorVisible; autoRepeat: false; onActivated: window.showSettings() }
    Shortcut { sequence: "Escape"; enabled: !window.settingsScene && !window.majorVisible; onActivated: window.browsing && !window.detailPage ? window.hideControls() : window.goBack() }
    Timer {
        readonly property bool smart: (snapshot.settings || {}).smartRotation === true
        interval: 1000 * Math.max(smart ? 30 : 5, window.rotationEntry.seconds || 30)
        running: !window.paused && !window.browsing && (snapshot.settings || {}).rotationEnabled !== false && !window.settingsScene && (!window.quiet || window.family === "night") &&
                 !window.majorVisible && !window.route.back && !(window.galleryScene && galleryPane.detail)
        repeat: true
        onTriggered: {
            if (smart && !window.quiet) window.openScene(smartRotation.next(window.rotation, window.family, window.snapshot))
            else window.navigate()
        }
    }

    component Reading: Text {
        color: paletteTokens.ink
        font.family: type.textFamily
        font.pixelSize: type.label
        textFormat: Text.PlainText
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }
    component Action: Button {
        id: key
        activeFocusOnTab: true
        implicitHeight: type.target
        implicitWidth: Math.max(70, contentItem.implicitWidth + 32)
        background: Rectangle {
            radius: 5
            color: key.down || key.hovered ? paletteTokens.surface : "transparent"
            border.width: key.activeFocus ? 2 : 0
            border.color: paletteTokens.settings
        }
        contentItem: Reading {
            id: label
            text: key.text
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: type.axis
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
            id: skyPhoto
            width: parent.width
            height: parent.height * 0.65
            visible: window.family === "clock" && !window.quiet && !window.majorVisible
            readonly property color bg: paletteTokens.background
            readonly property color clearBg: Qt.rgba(bg.r,bg.g,bg.b,0)
            Image {
                id: panorama
                anchors.fill: parent
                source: skyPhoto.visible ? (snapshot.appearance || {}).panorama || "" : ""
                sourceSize.width: Math.min(3200, Math.round(stage.width * stage.scale * window.screen.devicePixelRatio))
                fillMode: Image.PreserveAspectCrop
                asynchronous: !freezeRotation
                opacity: String(paletteTokens.onAccent) === "#ffffff" ? 0.12 : 0.40
            }
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: skyPhoto.bg }
                    GradientStop { position: 0.70; color: skyPhoto.clearBg }
                }
            }
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0.45; color: skyPhoto.clearBg }
                    GradientStop { position: 1; color: skyPhoto.bg }
                }
            }
        }

        Item {
            id: content
            anchors.fill: parent
            anchors.leftMargin: window.galleryScene ? 0 : 56
            anchors.rightMargin: anchors.leftMargin
            anchors.topMargin: window.galleryScene ? 0 : 32
            anchors.bottomMargin: window.galleryScene ? 0 : 36
            enabled: !window.majorVisible
            visible: window.family !== "disaster" && !window.majorVisible
            readonly property int contextHeight: window.quiet || window.settingsScene || window.galleryScene ||
                (window.family === "clock" && !window.controls) ? 0 : 80
            readonly property int messageHeight: messages.visible ? messages.height + 8 : 0
            readonly property int start: contextHeight + messageHeight

            MouseArea {
                objectName: "dashboardDetail"
                anchors.fill: parent
                anchors.topMargin: content.start
                anchors.bottomMargin: 60
                enabled: !!window.primaryDetail
                cursorShape: Qt.PointingHandCursor
                onClicked: window.openScene(window.primaryDetail)
            }

            RowLayout {
                id: header
                z: 8
                x: window.galleryScene ? 32 : 0
                y: window.galleryScene ? 12 : 0
                width: parent.width - (window.galleryScene ? 136 : 80)
                height: 64
                spacing: 12
                visible: !window.settingsScene && (window.controls || content.contextHeight > 0)
                Reading {
                    Layout.fillWidth: true
                    font.pixelSize: 34
                    text: window.galleryScene ? galleryPane.label :
                          window.family === "clock" || window.quiet ? "" : window.route.title
                    font.bold: true
                }
                Reading {
                    visible: !window.controls && !window.quiet && !window.galleryScene
                    font.family: type.numberFamily
                    color: paletteTokens.muted
                    text: sceneState.synchronized ? sceneState.time + "  " + sceneState.zone : "時刻未同期"
                    font.pixelSize: 27
                }
                Action {
                    id: detailAction
                    objectName: "detailAction"
                    visible: window.controls && !!window.primaryDetail
                    text: "詳細  (Enter)"
                    onClicked: window.openScene(window.primaryDetail)
                }
                Action {
                    id: settingsAction
                    objectName: "settingsAction"
                    text: "設定  (S)"
                    visible: window.controls
                    onClicked: window.showSettings()
                }
                Action {
                    text: "戻る"
                    visible: window.controls && (!!window.route.back || window.forecastScene || window.detailPage)
                    onClicked: window.goBack()
                }
                Action {
                    text: window.paused && !freezeRotation ? "巡回再開" : "一時停止"
                    visible: window.controls && !window.quiet && !window.detailPage
                    enabled: !freezeRotation
                    onClicked: { window.paused = !window.paused; window.hideControls() }
                }
                Action {
                    text: "次のシーン"
                    visible: window.controls && !window.detailPage && (window.weatherFamily || window.galleryScene || window.journeyScene)
                    onClicked: window.navigate()
                }
            }
            Rectangle {
                z: 7
                anchors.top: parent.top
                width: parent.width
                height: 88
                visible: window.galleryScene && window.controls
                color: paletteTokens.background
            }
            Action {
                id: controlToggle
                objectName: "sceneControls"
                z: 10
                visible: !window.settingsScene && (!window.detailPage || window.quiet)
                anchors.right: parent.right
                anchors.rightMargin: window.galleryScene ? 16 : 0
                y: window.galleryScene && !window.controls && galleryPane.work.id ? parent.height - 134 : (window.galleryScene ? 16 : 0)
                width: 68
                height: 64
                text: window.controls ? "閉じる" : "操作"
                Accessible.name: text
                ToolTip.visible: hovered
                ToolTip.text: window.controls ? "操作を閉じる" : "操作を表示   ·   設定  S"
                contentItem: Item {
                    Row {
                        anchors.centerIn: parent
                        spacing: 6
                        visible: !window.controls
                        Repeater {
                            model: 3
                            Rectangle {
                                width: 7; height: 7; radius: 4
                                color: window.quiet ? "#A69A85" : paletteTokens.muted
                            }
                        }
                    }
                    Reading { anchors.centerIn: parent; visible: window.controls; text: "×"; font.pixelSize: 38 }
                }
                background: Rectangle {
                    color: controlToggle.hovered ? paletteTokens.surface : "transparent"
                    radius: window.galleryScene ? 32 : 4
                    border.color: paletteTokens.settings
                    border.width: controlToggle.activeFocus ? 2 : 0
                }
                onClicked: window.controls ? window.hideControls() : window.revealControls(true)
            }

            RowLayout {
                id: messages
                y: content.contextHeight + (window.galleryScene && window.controls ? 90 : 0)
                width: parent.width - 88
                height: window.banner ? 74 : 44
                z: 6
                spacing: 24
                visible: !window.settingsScene && !!(window.banner || window.receptionIssue ||
                    (window.paused && !freezeRotation && !window.controls))
                Reading {
                    visible: !!window.receptionIssue
                    text: window.receptionIssue
                    color: window.quiet ? "#A69A85" : paletteTokens.gold
                    font.pixelSize: type.axis
                }
                Action {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 72
                    visible: !!window.banner
                    text: window.banner
                    contentItem: Reading {
                        text: window.banner
                        color: paletteTokens.alert
                        wrapMode: Text.Wrap
                        maximumLineCount: 2
                    }
                    onClicked: window.openScene(window.bannerTarget)
                }
                Reading {
                    visible: window.paused && !freezeRotation && !window.controls
                    text: "巡回停止中"
                    color: paletteTokens.muted
                    font.pixelSize: type.axis
                }
                Item { Layout.fillWidth: true; visible: !window.banner }
            }

            SettingsPane {
                id: settingsPane
                visible: window.settingsScene
                anchors.fill: parent
                anchors.topMargin: 0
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
                selected: !window.weatherFamily && !window.settingsScene && !window.journeyScene && !window.galleryScene
                visible: selected && !window.quiet
                anchors.fill: parent
                anchors.topMargin: content.start
                controlsVisible: window.controls
                colors: window.paletteTokens
                accent: window.accent
                family: window.family
                caseId: window.currentScene
                route: window.route
                routes: screenRoutes
                snapshot: window.snapshot
                connected: sceneState.connected
                geography: landFeatures
                primaryDetail: window.primaryDetail
                onOpened: target => window.openScene(target)
                onSourceSelected: target => sceneState.select(target)
                onNext: window.navigate()
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.topMargin: content.start
                spacing: 16
                visible: !window.quiet && window.weatherFamily
                WeatherFace {
                    Layout.fillHeight: true
                    Layout.fillWidth: true
                    visible: !window.forecastScene
                    colors: window.paletteTokens
                    weather: window.weather
                    days: window.days
                    hours: window.hours
                    valid: window.freshWeather || window.staleWeather
                    isClock: window.family === "clock"
                    serif: typeof serifClockPreview !== "undefined" && serifClockPreview
                    sky: valid ? window.weatherConditionText(conditionsNow.conditionLabel, conditionsNow.condition) : "天候不明"
                }
                ColumnLayout {
                        Layout.fillHeight: true
                        Layout.fillWidth: true
                        visible: window.forecastScene
                        Reading { text: [(weather.location || {}).label, "気温の範囲と降水確率"].filter(Boolean).join("   ·   "); color: paletteTokens.muted; font.pixelSize: 21 }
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

                                    ColumnLayout {
                                        anchors.fill: parent
                                        anchors.margins: 12
                                        spacing: 14
                                        Reading {
                                            Layout.alignment: Qt.AlignHCenter
                                            text: daily.modelData.date || "—"
                                            color: paletteTokens.muted
                                            font.pixelSize: 24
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
                                            minimumPixelSize: 18
                                            font.pixelSize: 24
                                            maximumLineCount: 1
                                            elide: Text.ElideRight
                                        }
                                        Item {
                                            id: rangeTrack
                                            Layout.fillWidth: true
                                            Layout.fillHeight: true
                                            Layout.minimumHeight: 64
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
                                                width: 12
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
                                            font.pixelSize: 32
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
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 24
                    Reading {
                        id: statusText
                        text: !sceneState.connected ? "最後に確認した情報" : displayedWeatherStatus
                        visible: text.length > 0
                        color: paletteTokens.gold
                        font.pixelSize: type.axis
                    }
                    Reading {
                        Layout.fillWidth: true
                        text: (weatherSource.name || "天気情報") + (weatherSource.observedAt ?
                            "   ·   観測 " + labelledTime(weatherSource.observedAt) : "")
                        color: paletteTokens.muted
                        font.pixelSize: type.note
                    }
                    Action {
                        visible: window.controls
                        text: window.forecastScene ? "天気に戻る" : "週間予報"
                        onClicked: window.openScene(window.forecastScene ? "weather" : "forecast")
                    }
                    Action {
                        visible: window.controls
                        text: "気象警報"
                        onClicked: window.openScene("weather-alert")
                    }
                    Action {
                        visible: window.controls && window.family === "clock"
                        text: "地震・津波"
                        onClicked: window.openScene("quake")
                    }
                }
            }

            JourneyPane {
                visible: window.journeyScene && !window.quiet
                anchors.fill: parent
                anchors.topMargin: content.start
                controlsVisible: window.controls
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
                anchors.topMargin: content.messageHeight + (window.controls ? 88 : 0)
                controlsVisible: window.controls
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
            Column {
                anchors.centerIn: parent
                visible: window.quiet
                spacing: 12
                ClockFace { time: sceneState.time; ink: "#C3AC8D"; size: 300 }
                Reading {
                    text: sceneState.synchronized ? sceneState.date : "時刻未同期"
                    color: "#A69A85"
                    font.pixelSize: 30
                    anchors.horizontalCenter: parent.horizontalCenter
                }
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
