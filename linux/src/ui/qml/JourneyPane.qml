import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ScenePresentation.js" as Presentation

Item {
    id: pane
    property bool controlsVisible: false
    DisplayTokens { id: type }
    required property var journey
    required property var colors
    required property var elevation
    readonly property var t: colors.observatory || colors
    property string caseId: "journey"
    signal opened(string target)

    readonly property bool altitudeView: caseId === "journey-altitude-detail"
    readonly property bool historyView: caseId === "journey-history-detail"
    readonly property bool loggerView: caseId === "journey-logger-detail"
    readonly property bool routeView: !altitudeView && !historyView && !loggerView
    readonly property var currentFeed: altitudeView ? elevation : journey
    readonly property bool permitted: currentFeed.locationConsent === "granted"
    readonly property var segments: permitted && !altitudeView ? Array.from(journey.segments || []) : []
    readonly property var history: permitted && historyView ? Presentation.array(journey.history).filter(Boolean) : []
    readonly property int measuredDays: history.filter(day => historyHasDistance(day)).length
    readonly property var logger: permitted && loggerView ? journey.logger : null
    readonly property var elevationPoints: {
        if (!permitted || !altitudeView) return []
        const data = []
        for (const point of elevation.points || []) {
            if (point.breakBefore) data.push({time: null, value: null})
            data.push({time: point.observedAt, value: point.altitudeM})
        }
        return data
    }
    readonly property bool hasElevation: elevationPoints.some(point =>
        Number.isFinite(point.value) && Number.isFinite(Date.parse(point.time)))
    readonly property string distance: permitted && Number.isFinite(journey.distanceKm)
        ? Presentation.formatted(journey.distanceKm, 1) : "—"
    readonly property string consentText: permitted ? "許可済み" :
        currentFeed.locationConsent === "not_granted" ? "未許可" : "未確認"
    readonly property string loggerState: {
        if (!logger) return ""
        switch (logger.chargingState) {
        case "charging": return "充電中"
        case "not_charging": return "充電していません"
        case "discharging": return "放電中"
        case "full":
        case "charged": return "満充電"
        }
        return logger.label || logger.state || logger.status || "ロガー観測記録"
    }
    readonly property string loggerObserved: logger
        ? localTime(logger.healthObservedAt || logger.observedAt || logger.lastSeenAt) : "—"
    readonly property string statusText: {
        if (currentFeed.reasonCode === "not_enabled")
            return altitudeView ? "位置利用または高度表示がオフです" : "位置利用はオフです"
        if (currentFeed.reasonCode === "refresh_pending") return "次の更新を待っています"
        if (currentFeed.reasonCode === "rate_limited") return "取得上限のため再試行を待っています"
        if (!permitted) return currentFeed.locationConsent === "not_granted"
            ? "位置情報の利用は許可されていません" : "位置情報の利用状態を確認できません"
        if (currentFeed.status === "stale") return "期限切れ · 最後に確認した移動情報"
        if (currentFeed.status === "partial") return routeView ? "一部の区間を取得できません" : "一部の移動情報を取得できません"
        return currentFeed.status === "ok" || currentFeed.status === "fresh" ? "" : "移動情報を確認できません"
    }

    function quantity(value, unit) {
        return Number.isFinite(value) ? Presentation.formatted(value, 1) + " " + unit : "—"
    }
    function historyHasDistance(day) {
        return !!day && Number.isFinite(day.distanceKm) && day.distanceKm >= 0 &&
            day.validPoints !== 0 && day.status !== "unavailable"
    }
    function localTime(value) {
        const time = typeof value === "string" ? Date.parse(value) : NaN
        if (!Number.isFinite(time)) return "—"
        const jst = new Date(time + 9 * 60 * 60 * 1000).toISOString()
        return jst.slice(5, 10).replace("-", "/") + " " + jst.slice(11, 16) + " JST"
    }

    Rectangle { anchors.fill: parent; color: pane.t.bg }

    ObservatoryText {
        t: pane.t; x: 26; y: 27; width: parent.width * 0.58; size: 40
        text: pane.altitudeView ? "標高の推移" : pane.historyView ? "移動履歴" :
              pane.loggerView ? "ロガー状態" : pane.caseId === "journey-map-detail" ? "移動軌跡" : "今日の移動"
    }
    ObservatoryText {
        t: pane.t; x: 26; y: 87; width: parent.width * 0.57; size: 26
        text: pane.routeView && pane.permitted && pane.journey.locality ? pane.journey.locality :
              pane.permitted ? "記録された移動" : "位置情報の利用状態"
        color: pane.t.muted
    }
    ObservatoryText {
        t: pane.t; x: parent.width - 386; y: 30; width: 360; size: 28; align: Text.AlignRight
        numeric: sceneState.synchronized
        text: sceneState.synchronized ? sceneState.time + "  " + sceneState.zone : "時刻未同期"
        color: sceneState.synchronized ? pane.t.muted : pane.t.warn
    }
    ObservatoryText {
        t: pane.t; x: parent.width * 0.61; y: 88; width: parent.width - x - 26; size: 24
        align: Text.AlignRight; text: pane.statusText; color: pane.t.warn
    }

    Item {
        id: body
        anchors.fill: parent
        anchors.leftMargin: 26
        anchors.rightMargin: 26
        anchors.topMargin: 155
        anchors.bottomMargin: pane.controlsVisible ? 125 : 88

        Item {
            visible: pane.routeView
            width: parent.width * 0.41
            height: parent.height
            ObservatoryText { t: pane.t; width: parent.width; y: 38; size: 32; text: "今日の移動距離"; color: pane.t.muted }
            HeroReading {
                y: 94; width: parent.width; height: 230
                ink: pane.t.ink; unitInk: pane.t.muted
                number: pane.distance; unit: "km"; size: 174; unitSize: 43
            }
            ObservatoryText {
                t: pane.t; width: parent.width; y: 349; size: 31
                text: pane.segments.length ? "記録区間  " + pane.segments.length : ""
            }
            ObservatoryText {
                t: pane.t; width: parent.width; y: pane.segments.length ? 402 : 349; size: 27
                text: pane.segments.length ? (pane.currentFeed.status === "partial" ? "欠測あり · 区間は接続しません" : "") :
                    !pane.permitted || pane.currentFeed.status === "unavailable" ? "" :
                    pane.journey.routeStatus === "insufficient" ? "軌跡を表示できる記録が不足しています" : "移動軌跡を取得できません"
                color: pane.t.warn
            }
        }
        Item {
            x: parent.width * 0.46
            width: parent.width - x
            height: parent.height - 32
            visible: pane.routeView
            clip: true
            Image {
                id: map
                anchors.fill: parent
                source: pane.visible && pane.routeView && pane.permitted ? pane.journey.mapPath || "" : ""
                fillMode: Image.PreserveAspectFit
                asynchronous: !freezeRotation
                sourceSize.width: 1800
                cache: false
                onStatusChanged: route.requestPaint()
            }
            Canvas {
                id: route
                anchors.centerIn: parent
                width: map.status === Image.Ready ? map.paintedWidth : Math.max(0, parent.width - 32)
                height: map.status === Image.Ready ? map.paintedHeight : Math.max(0, parent.height - 32)
                visible: map.status === Image.Ready || pane.segments.length > 0
                property var segments: pane.segments
                property color accent: pane.t.accent
                property color grid: pane.t.rule
                property color trace: pane.t.secondary
                property bool showGrid: map.status !== Image.Ready
                onSegmentsChanged: requestPaint()
                onAccentChanged: requestPaint()
                onGridChanged: requestPaint()
                onTraceChanged: requestPaint()
                onShowGridChanged: requestPaint()
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onPaint: {
                    const c = getContext("2d")
                    c.reset()
                    if (showGrid) {
                        c.strokeStyle = grid
                        c.lineWidth = 1
                        for (let i = 0; i <= 6; ++i) {
                            const x = width * i / 6
                            c.beginPath(); c.moveTo(x, 0); c.lineTo(x, height); c.stroke()
                        }
                        for (let i = 0; i <= 5; ++i) {
                            const y = height * i / 5
                            c.beginPath(); c.moveTo(0, y); c.lineTo(width, y); c.stroke()
                        }
                    }
                    c.strokeStyle = trace
                    c.lineWidth = 4.5
                    c.lineCap = "round"
                    c.lineJoin = "round"
                    for (const segment of segments) {
                        c.beginPath()
                        let started = false
                        for (const point of segment) {
                            if (!Number.isFinite(point.x) || !Number.isFinite(point.y) ||
                                point.x < 0 || point.x > 1000 || point.y < 0 || point.y > 1000) {
                                started = false
                                continue
                            }
                            const x = point.x * width / 1000, y = point.y * height / 1000
                            if (started && !point.breakBefore) c.lineTo(x, y)
                            else c.moveTo(x, y)
                            started = true
                        }
                        c.stroke()
                        if (segment.length) {
                            c.fillStyle = accent
                            for (const end of [segment[0], segment[segment.length-1]]) {
                                if (!Number.isFinite(end.x) || !Number.isFinite(end.y) ||
                                    end.x < 0 || end.x > 1000 || end.y < 0 || end.y > 1000) continue
                                c.beginPath()
                                c.arc(end.x * width / 1000, end.y * height / 1000, 6, 0, Math.PI * 2)
                                c.fill()
                            }
                        }
                    }
                }
            }

        }
        ObservatoryText {
            t: pane.t; visible: pane.routeView && (pane.segments.length > 0 || map.status === Image.Ready)
            x: parent.width * 0.46; width: parent.width - x - 96; y: parent.height - 19; size: 23; align: Text.AlignRight
            text: map.status === Image.Ready ? "記録軌跡" : "地図未取得 · 記録軌跡の模式図"
            color: pane.t.muted
        }

        Item {
            anchors.fill: parent
            visible: pane.altitudeView
            Repeater {
                model: [
                    ["上昇", pane.permitted ? pane.quantity(pane.elevation.ascentM, "m") : "—"],
                    ["下降", pane.permitted ? pane.quantity(pane.elevation.descentM, "m") : "—"]
                ]
                delegate: Item {
                    required property var modelData
                    required property int index
                    x: index * parent.width * 0.29
                    width: parent.width * 0.26
                    ObservatoryText {
                        t: pane.t; width: parent.width; y: 18; size: 29
                        text: modelData[0]; color: pane.t.muted
                    }
                    ObservatoryText {
                        t: pane.t; width: parent.width; y: 69; size: 60
                        text: modelData[1]; numeric: true
                    }
                }
            }
            ObservatoryText {
                t: pane.t; x: 30; y: 179; width: parent.width - 60; size: 28
                visible: pane.hasElevation
                text: "標高の観測履歴"; color: pane.t.muted
            }
            TimeSeries {
                x: 30; y: 221; width: parent.width - 60; height: parent.height - y
                visible: pane.hasElevation && height > 50
                points: pane.elevationPoints
                unit: "m"
                ink: pane.t.muted
                rule: pane.t.rule
                accent: pane.t.secondary
            }
            ObservatoryText {
                t: pane.t; x: 0; y: 245; width: parent.width; size: 39
                visible: !pane.hasElevation
                text: pane.permitted ? "標高データ未取得" : "標高を表示できません"
            }
        }

        Item {
            anchors.fill: parent
            visible: pane.historyView || pane.loggerView
            ObservatoryText {
                t: pane.t; x: 0; y: 48; width: parent.width; size: 57
                text: pane.historyView ? (pane.measuredDays ? "保存された移動記録" : "移動履歴未取得") :
                    pane.loggerState || "ロガー詳細未取得"
            }
            ObservatoryText {
                t: pane.t; x: 0; y: 132; width: parent.width; size: 29
                color: pane.t.muted
                text: pane.historyView ? (pane.history.length ? "距離あり  " + pane.measuredDays + " / " + pane.history.length + " 日（JST）" :
                    (pane.segments.length ? "記録された軌跡のみ利用できます" : "")) :
                    pane.logger ? "ロガーの観測  " + pane.loggerObserved : ""
            }
            ListView {
                id: facts
                anchors.fill: parent
                anchors.topMargin: 218
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                model: {
                    if (pane.history.length) return pane.history.map(entry => {
                        if (!pane.historyHasDistance(entry)) return [entry.date || entry.label || "記録", "未取得"]
                        const distance = pane.quantity(entry.distanceKm, "km")
                        const quality = entry.status === "stale" ? "期限切れ" : entry.status === "partial" ? "一部取得" : ""
                        return [entry.date || entry.label || "記録", quality ? distance + "  ·  " + quality : distance]
                    })
                    const logger = pane.logger
                    if (logger) return [
                        ["電池残量", pane.quantity(logger.batteryPct, "%")],
                        ["最終測位", pane.localTime(logger.lastLocationAt)],
                        ["測位精度", pane.quantity(logger.accuracyM, "m")],
                        ["測位種別", logger.locationSource || "—"],
                        ["RSRP", pane.quantity(logger.rsrpDbm, "dBm")],
                        ["RSRQ", pane.quantity(logger.rsrqDb, "dB")],
                        ["SNR", pane.quantity(logger.snrDb, "dB")]
                    ]
                    return [
                        ["位置情報の利用", pane.consentText],
                        ["今日の移動距離", pane.distance === "—" ? pane.distance : pane.distance + " km"],
                        ["記録区間", pane.segments.length ? pane.segments.length + " 区間" : "—"]
                    ]
                }
                delegate: Item {
                    required property var modelData
                    width: facts.width - 20
                    height: 88
                    Rectangle { width: parent.width; height: 1; color: pane.t.rule }
                    ObservatoryText { t: pane.t; x: 0; y: 22; width: parent.width * 0.59; size: 35; text: modelData[0] }
                    ObservatoryText {
                        t: pane.t; x: parent.width * 0.61; y: 22; width: parent.width - x; size: 35
                        align: Text.AlignRight; text: modelData[1]
                    }
                }
            }
        }
    }

    Row {
        x: 26
        y: parent.height - 102
        spacing: 28
        visible: pane.controlsVisible
        Repeater {
            model: [["地図", "map"], ["履歴", "history"], ["ロガー", "logger"], ["高度", "altitude"]]
            Button {
                id: nav
                required property var modelData
                readonly property string target: "journey-" + modelData[1] + "-detail"
                width: 174; height: 50
                text: modelData[0]
                font.family: type.textFamily
                font.pixelSize: 29
                Accessible.name: text
                contentItem: Text {
                    text: nav.text; font: nav.font
                    color: nav.target === pane.caseId ? pane.t.accent : pane.t.ink
                    horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
                }
                background: Rectangle {
                    color: nav.activeFocus || nav.hovered ? pane.t.soft : "transparent"
                    border.color: pane.t.accent
                    border.width: nav.activeFocus ? 2 : 0
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: pane.t.rule }
                }
                onClicked: pane.opened(target)
            }
        }
    }

    ObservatoryText {
        t: pane.t; x: 26; y: parent.height - 24; width: parent.width - 176; size: 22; pin: "bottom"
        text: [pane.currentFeed.source, pane.currentFeed.observedAt ? "観測  " + pane.localTime(pane.currentFeed.observedAt) : ""]
            .filter(Boolean).join("  ·  ")
        color: pane.t.faint
    }
}
