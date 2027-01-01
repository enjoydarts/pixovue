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
    color: quiet ? "#080C0D" : paletteTokens.observatory.bg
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
        || ["indoor-dark", "indoor-collecting"].includes(currentScene)
        || ["gallery-square", "gallery-vertical", "gallery-immersive", "gallery-loading", "gallery-unavailable"].includes(currentScene)
    readonly property bool detailPage: (!!route.back && !variation) || (galleryScene && galleryPane.detail)
    readonly property bool mediaControls: galleryScene || journeyScene
    readonly property bool controls: dashboardKeys && browsing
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
        if (!mediaControls || quiet) dock.focusFirst(forward)
        else if (forward) {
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
    // Theme and endpoint previews show the effect on the running clock.
    // Normal settings navigation keeps its editor and unsaved draft.
    readonly property bool clockPreview: freezeRotation && ["status", "theme"].includes(route.family)
    readonly property string family: currentScene === "theme-night-override" ? "night" :
                                     clockPreview ? "clock" : route.family || "clock"
    readonly property string clockHint: {
        if (!clockPreview) return ""
        if (route.family === "theme") return (themeController.mode === "auto" ?
            "自動  ·  " + themeController.reason + "  ·  " : "固定  ·  ") + themeController.effective
        return (snapshot.core || {}).power || "通信環境  ·  Ubuntu で確認"
    }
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
    readonly property bool noticeVisible: !settingsScene && !alertKeys &&
        !!(banner || receptionIssue || (paused && !freezeRotation && !controls))
    readonly property string bannerTarget: observedNotice.cancelled ? "earthquake-cancel" :
        observedNotice.title || observedNotice.message || activeAlert.title ?
            ((observedNotice.kind || activeAlert.kind) === "tsunami" ? "tsunami-warning" :
             (observedNotice.category || activeAlert.category) === "eew-forecast" ? "eew-forecast" : "earthquake-warning") :
            "weather-alert"
    readonly property var weatherSource: weather.source || ({})
    readonly property var activeAlert: (snapshot.disasters || {}).active || ({})
    readonly property bool freshWeather: weather.status === "ok" || weather.status === "partial" || weather.status === "ready"
    readonly property bool staleWeather: weather.status === "stale" || weather.status === "expired"
    readonly property var hours: (freshWeather || staleWeather) ? (weather.forecast || []).slice(0, 8) : []
    readonly property var days: (freshWeather || staleWeather) ? (weather.daily || []).slice(0, 7) : []
    readonly property bool weatherScene: family === "weather"
    readonly property bool forecastScene: family === "forecast"
    readonly property bool journeyScene: family === "journey"
    readonly property bool galleryScene: family === "gallery"
    readonly property bool settingsScene: settingsFamily
    readonly property color accent: ({sky: paletteTokens.weather, atlas: paletteTokens.atlas, solar: paletteTokens.solar,
        olive: paletteTokens.olive, ink: paletteTokens.accent, alert: paletteTokens.alert})[route.accent]
        || paletteTokens.settings
    readonly property bool quiet: (sceneState.night || family === "night") && !majorVisible && !settingsScene
    readonly property bool observatory: !quiet && !majorVisible &&
        (family === "clock" || family === "weather" || (family === "indoor" && !detailPage)) &&
        !(typeof serifClockPreview !== "undefined" && serifClockPreview && family === "clock")
    readonly property string indoorStatus: appliancePane.emptyTitle || appliancePane.freshness
    readonly property var observedWeather: (freshWeather || staleWeather) ? conditionsNow : ({})
    readonly property var todayWeather: sceneState.synchronized
        ? days.find(day => day.date === sceneState.localDay) || ({}) : ({})
    function darkSky(localTime) {
        if (!/^[0-9]{2}:[0-9]{2}$/.test(localTime)) return false
        const sky = snapshot.astronomy || {}
        const ephemeris = sky.payload || sky
        const start = sceneState.localLabel(ephemeris.sunrise || "").split(" ")[0]
        const end = sceneState.localLabel(ephemeris.sunset || "").split(" ")[0]
        return start < end && end <= "23:59" ? localTime < start || localTime >= end
                                            : localTime < "06:00" || localTime >= "18:00"
    }
    HumidityHistory {
        id: humidity
        objectName: "observedHumidity"
        snapshot: window.snapshot
        connected: sceneState.connected
    }
    readonly property string displayedWeatherStatus: {
        if (staleWeather) return sceneState.connected ? "期限切れ · 最後に確認した予報" : "Core 未接続 · 予報の有効期限切れ"
        if (!sceneState.connected) {
            const cached = forecastScene ? days.length : hours.length
            return cached ? "Core 未接続 · 最後に確認した予報" : "Core 未接続 · 予報未取得"
        }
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
        else if (galleryScene && galleryPane.detail && !galleryPane.rightsView) galleryPane.toggleDetail()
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
            if (currentScene === "gallery-rights" && galleryPane && galleryPane.rightsArtworkId && !freezeRotation)
                sceneState.select("gallery-detail:" + galleryPane.rightsArtworkId)
            else if (galleryPane && galleryPane.libraryView && galleryPane.selectedLibraryId && !freezeRotation)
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
    Shortcut { sequence: "Escape"; enabled: !window.settingsScene && !window.majorVisible; onActivated: window.browsing ? dock.dismiss() : window.goBack() }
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
            readonly property color bg: window.color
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

        Loader {
            id: observatoryHost
            objectName: "observatoryHost"
            active: window.observatory
            // Fit the useful part of the design grid. Leave a small safe edge
            // around the ink (x 72..1528, y 54..956) and the footer controls.
            readonly property rect viewport: Qt.rect(48, 36, 1504, 940)
            width: 1600
            height: 1000
            scale: Math.min(stage.width / viewport.width, stage.height / viewport.height)
            y: (stage.height - height) / 2 + (height / 2 - viewport.y - viewport.height / 2) * scale
            sourceComponent: ObservatoryPane {
                app: window
                t: window.paletteTokens.observatory
                clockState: sceneState
                resolution: Math.max(1, stage.scale * observatoryHost.scale * window.screen.devicePixelRatio)
                humidityHistory: freezeRotation && window.snapshot.fixtureHumidityHistory !== undefined
                    ? Presentation.array(window.snapshot.fixtureHumidityHistory) : humidity.samples
            }
        }

        Item {
            id: content
            anchors.fill: parent
            anchors.leftMargin: window.mediaControls ? 0 : 26
            anchors.rightMargin: anchors.leftMargin
            anchors.topMargin: window.mediaControls ? 0 : 20
            anchors.bottomMargin: window.mediaControls ? 0 : 20
            enabled: !window.majorVisible
            visible: window.family !== "disaster" && !window.majorVisible
            readonly property int contextHeight: window.mediaControls && window.controls && !window.quiet ? 88 : 0
            readonly property int start: contextHeight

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
                visible: content.contextHeight > 0
                Reading {
                    Layout.fillWidth: true
                    font.pixelSize: 34
                    text: window.galleryScene ? galleryPane.label :
                          window.family === "clock" || window.quiet ? "" : window.route.title
                    font.bold: true
                }
                Action {
                    id: detailAction
                    objectName: "mediaDetailAction"
                    visible: window.controls && !!window.primaryDetail
                    text: "詳細  (Enter)"
                    onClicked: window.openScene(window.primaryDetail)
                }
                Action {
                    text: "前のシーン"
                    visible: !window.detailPage
                    onClicked: window.navigate(-1)
                }
                Action {
                    id: settingsAction
                    objectName: "mediaSettingsAction"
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
                    visible: window.controls && !window.detailPage && (window.observatory || window.weatherFamily || window.galleryScene || window.journeyScene)
                    onClicked: window.navigate()
                }
            }
            Rectangle {
                z: 7
                anchors.top: parent.top
                width: parent.width
                height: 88
                visible: content.contextHeight > 0
                color: window.color
            }
            Action {
                id: controlToggle
                objectName: "sceneControls"
                z: 10
                visible: window.dashboardKeys && !window.clockPreview
                anchors.right: parent.right
                anchors.rightMargin: window.mediaControls ? 16 : 0
                y: window.galleryScene && !window.quiet ? (!window.controls ? parent.height - 134 : 16) :
                    window.journeyScene && !window.quiet ? (window.controls ? 16 : parent.height - 130) : parent.height - 52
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
                        visible: !window.controls && ((!window.observatory && !window.quiet) || controlToggle.hovered || controlToggle.activeFocus)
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
                noticeWidth: window.noticeVisible && selected && visible ? notice.width + 20 : 0
                selected: !window.observatory && !window.weatherFamily && !window.settingsScene && !window.journeyScene && !window.galleryScene
                visible: selected && !window.quiet
                anchors.horizontalCenter: parent.horizontalCenter
                width: 1600; height: 1000
                scale: observatoryHost.scale
                y: observatoryHost.y - content.y
                resolution: Math.max(1, stage.scale * scale * window.screen.devicePixelRatio)
                onBack: window.goBack()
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
            }

            // Keep the optional serif clock preview isolated from the live face.
            Loader {
                anchors.fill: parent
                anchors.topMargin: content.start
                anchors.bottomMargin: noticeLayer.reservedHeight
                active: !window.observatory && !window.quiet && !window.majorVisible && window.family === "clock"
                sourceComponent: WeatherFace {
                    colors: window.paletteTokens
                    weather: window.weather
                    days: window.days
                    hours: window.hours
                    valid: window.freshWeather || window.staleWeather
                    isClock: true
                    serif: true
                    sky: valid ? window.weatherConditionText(conditionsNow.conditionLabel, conditionsNow.condition) : "天候不明"
                }
            }
            JourneyPane {
                visible: window.journeyScene && !window.quiet
                anchors.fill: parent
                anchors.topMargin: content.start
                anchors.bottomMargin: noticeLayer.reservedHeight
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
                anchors.topMargin: content.start
                anchors.bottomMargin: noticeLayer.reservedHeight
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
        }

        Loader {
            active: (window.quiet || window.forecastScene) && !window.majorVisible
            width: 1600; height: 1000
            scale: observatoryHost.scale
            y: observatoryHost.y
            sourceComponent: window.quiet ? nightFace : weekly
        }
        Component {
            id: weekly
            ObservatoryWeek { app: window; t: window.paletteTokens.observatory; clockState: sceneState }
        }
        Component {
            id: nightFace
            Item {
                id: dim
                readonly property var t: window.paletteTokens.observatory
                ObservatoryText {
                    t: dim.t; x: 72; y: 60; width: 700; size: 31
                    text: sceneState.synchronized ? sceneState.date : "時刻未同期"
                    color: "#A39884"
                }
                ObservatoryText {
                    t: dim.t; x: 808; y: 64; width: 720; size: 24
                    text: [(sceneState.zone === "JST" ? "日本標準時" : sceneState.zone),
                        (window.weather.location || {}).label || ""].filter(Boolean).join("  ·  ")
                    color: "#A39884"; align: Text.AlignRight
                }
                ObservatoryText {
                    t: dim.t; x: 100; y: 390; width: 1400; size: 340
                    text: sceneState.time; color: "#BCA483"
                    numeric: true; pin: "center"; align: Text.AlignHCenter
                }
                ObservatoryText {
                    t: dim.t; x: 72; y: 616; width: 1456; size: 30
                    text: "夜間時計"; color: "#A39884"; align: Text.AlignHCenter
                }
                ObservatoryText {
                    t: dim.t; x: 72; y: 956; size: 19
                    text: sceneState.synchronized ? "Pixovue Linux" : "時刻未同期"
                    color: "#A39884"; pin: "bottom"
                }
            }
        }

        // The notice occupies a reserved strip below the readings. A weather
        // advisory must never change the size of a clock, map or instrument.
        Item {
            id: noticeLayer
            visible: window.noticeVisible
            z: 21
            width: observatoryHost.width; height: observatoryHost.height
            scale: observatoryHost.scale
            y: observatoryHost.y
            readonly property bool instrument: window.observatory || window.forecastScene || window.quiet
            readonly property bool media: window.mediaControls && !window.quiet
            readonly property real reservedHeight: visible ?
                (stage.height - (y + height / 2 + (notice.y - height / 2) * scale) + 8) : 0
            Action {
                id: notice
                objectName: "observatoryNotice"
                x: 72; y: noticeLayer.instrument ? 861 : 908
                width: noticeLayer.instrument ? 1456 : noticeLayer.media ? 1352 :
                    Math.min(710, Math.max(340, noticeMetrics.advanceWidth + 52))
                height: 64
                enabled: !!window.banner
                readonly property color tint: window.banner ? (window.bannerTarget === "eew-forecast" ?
                        paletteTokens.observatory.warn : paletteTokens.observatory.alert) :
                    window.receptionIssue ? paletteTokens.observatory.warn : paletteTokens.observatory.muted
                text: [window.receptionIssue, window.banner,
                       window.paused && !freezeRotation && !window.controls ? "巡回停止中" : ""]
                    .filter(Boolean).join("  ·  ") + (window.banner ? "　詳細を開く" : "")
                TextMetrics {
                    id: noticeMetrics
                    font.family: type.textFamily
                    font.pixelSize: 25
                    text: notice.text
                }
                background: Rectangle {
                    color: Qt.tint(window.color, Qt.rgba(notice.tint.r, notice.tint.g, notice.tint.b,
                            notice.hovered || notice.activeFocus ? 0.19 : 0.09))
                    border.width: notice.activeFocus ? 2 : 0
                    border.color: notice.tint
                    Rectangle { width: 7; height: parent.height; color: notice.tint }
                }
                leftPadding: 24; rightPadding: 14; verticalPadding: 0
                contentItem: Reading {
                    text: notice.text
                    color: notice.tint
                    font.pixelSize: 25
                    fontSizeMode: Text.Fit
                    minimumPixelSize: 17
                    wrapMode: Text.Wrap
                    maximumLineCount: 2
                }
                onClicked: window.openScene(window.bannerTarget)
            }
        }

        ObservatoryDock {
            id: dock
            app: window; t: window.paletteTokens.observatory
            anchors.fill: parent
            anchors.bottomMargin: noticeLayer.reservedHeight
            visible: window.controls && (!window.mediaControls || window.quiet)
            z: 20
        }
        AlertPane {
            objectName: "alertPane"
            anchors.fill: parent
            z: 100
            visible: window.majorVisible || window.family === "disaster"
            sceneId: window.majorVisible && window.cancelling ? "earthquake-cancel" :
                     window.majorVisible && !freezeRotation ? String(activeAlert.kind || "") :
                     window.family === "disaster" ? window.currentScene : String(activeAlert.kind || "")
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
