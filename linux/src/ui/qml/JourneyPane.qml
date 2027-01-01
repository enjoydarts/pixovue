import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ScenePresentation.js" as Presentation

Item {
    id: pane
    property bool controlsVisible: true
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
    readonly property var elevationPoints: {
        const data = []
        if (elevation.locationConsent !== "granted") return data
        for (const point of elevation.points || []) {
            if (point.breakBefore) data.push({time: null, value: null})
            data.push({time: point.observedAt, value: point.altitudeM})
        }
        return data
    }

    readonly property var elevations: elevationPoints.map(point => point.value).filter(Number.isFinite)
    readonly property var currentFeed: altitudeView ? elevation : journey
    function metres(value) {
        return typeof value === "number" && Number.isFinite(value) ? Presentation.formatted(value, 1) + " m" : "—"
    }
    readonly property bool waiting: currentFeed.reasonCode === "refresh_pending"
    readonly property bool disabled: currentFeed.reasonCode === "not_enabled"
    readonly property bool permitted: journey.locationConsent === "granted"
    readonly property var segments: permitted ? journey.segments || [] : []

    component Label: Text {
        color: pane.t.ink
        font.family: type.textFamily
        font.pixelSize: type.label
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }

    Rectangle { anchors.fill: parent; color: pane.t.bg }

    ObservatoryText {
        t: pane.t; x: 72; y: 38; width: 720; size: 34
        text: pane.altitudeView ? "移動高度" : pane.historyView ? "移動履歴" :
              pane.loggerView ? "移動ロガー" : "今日の移動"
    }
    ObservatoryText {
        t: pane.t; x: 72; y: 94; width: 900; size: 22
        text: pane.permitted && pane.journey.locality ? pane.journey.locality :
              pane.permitted ? "記録された移動" : "位置情報の利用状態"
        color: pane.t.muted
    }
    ObservatoryText {
        t: pane.t; x: 1050; y: 42; width: 478; size: 24; align: Text.AlignRight
        numeric: sceneState.synchronized
        text: sceneState.synchronized ? sceneState.time + "  " + sceneState.zone : "時刻未同期"
        color: sceneState.synchronized ? pane.t.muted : pane.t.warn
    }

    Item {
        anchors.fill: parent
        anchors.leftMargin: 72
        anchors.rightMargin: 72
        anchors.topMargin: 142
        anchors.bottomMargin: 90
        Item {
            x: 600
            y: 0
            width: parent.width - x
            height: parent.height
            clip: true
            Image {
                id: map
                anchors.fill: parent
                visible: !pane.altitudeView && !pane.historyView && !pane.loggerView
                source: pane.permitted && pane.journey.mapPath ? pane.journey.mapPath : ""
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
                visible: map.visible && (pane.segments.length > 0 || map.status !== Image.Ready)
                property var segments: pane.segments
                property color accent: pane.t.accent
                property color grid: pane.t.rule
                property bool showGrid: map.status !== Image.Ready
                onSegmentsChanged: requestPaint()
                onAccentChanged: requestPaint()
                onGridChanged: requestPaint()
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
                    c.strokeStyle = accent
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
                            c.fillStyle = pane.t.secondary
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
            TimeSeries {
                anchors.fill: parent
                visible: pane.altitudeView && pane.elevations.length > 0
                points: pane.elevationPoints
                unit: "m"
                ink: pane.t.muted
                rule: pane.t.rule
                accent: pane.t.accent
            }
            Label {
                anchors.centerIn: parent
                visible: pane.altitudeView && pane.elevations.length === 0
                text: pane.disabled ? "位置利用または高度表示がオフです" :
                    pane.waiting ? "次の更新を待っています" : "利用可能な高度データはありません"
                color: pane.t.muted
            }
            ListView {
                anchors.fill: parent
                visible: pane.historyView || pane.loggerView
                clip: true
                model: !pane.permitted ? [] : pane.historyView ? (pane.journey.history || []) :
                    pane.journey.logger ? [pane.journey.logger] : []
                delegate: Label {
                    required property var modelData
                    width: parent.width
                    topPadding: 15; bottomPadding: 15
                    text: [modelData.label || modelData.date || modelData.state || modelData.status,
                           typeof modelData.distanceKm === "number" ? modelData.distanceKm.toFixed(1) + " km" : "",
                           modelData.observedAt || modelData.lastSeenAt].filter(Boolean).join("  ·  ")
                }
            }
            Label {
                anchors.centerIn: parent
                visible: pane.historyView ? !(pane.journey.history || []).length : pane.loggerView && !pane.journey.logger
                text: pane.historyView ? "表示できる移動履歴はありません" : "ロガー状態を確認できません"
                color: pane.t.muted
            }
            Label {
                anchors.centerIn: parent
                width: parent.width - 80
                horizontalAlignment: Text.AlignHCenter
                visible: map.visible && pane.segments.length === 0
                text: pane.disabled ? "移動シーンの位置利用はオフです" :
                    pane.waiting ? "次の更新を待っています" :
                    pane.permitted ? "移動軌跡を取得できません" :
                    pane.journey.locationConsent === "not_granted" ? "位置情報の利用は許可されていません" : "位置情報の利用状態を確認できません"
                color: pane.t.muted
            }
        }
        ColumnLayout {
            x: 0
            y: 0
            width: 520
            height: parent.height
            spacing: 20
            Item { Layout.fillHeight: true; visible: !pane.controlsVisible }
            Label { text: pane.altitudeView ? "最高高度" : "今日の移動距離"; color: pane.t.muted }
            HeroReading {
                Layout.fillWidth: true
                ink: pane.t.ink
                unitInk: pane.t.muted
                number: pane.altitudeView
                    ? (pane.elevations.length ? Presentation.formatted(Math.max(...pane.elevations), 1) : "—")
                    : (pane.permitted && Number.isFinite(pane.journey.distanceKm) ? pane.journey.distanceKm.toFixed(1) : "—")
                unit: pane.altitudeView ? "m" : "km"
                size: pane.controlsVisible ? 110 : 134
                unitSize: 42
            }
            Label {
                Layout.fillWidth: true
                text: pane.altitudeView ? (pane.elevation.locationConsent === "granted" ?
                    "上昇 " + pane.metres(pane.elevation.ascentM) + "  ·  下降 " + pane.metres(pane.elevation.descentM) : "") :
                    pane.permitted && pane.journey.locality ? pane.journey.locality : ""
                font.pixelSize: type.subtitle
                visible: !!text
            }
            Label {
                Layout.fillWidth: true
                visible: !!text
                text: pane.disabled ? (pane.altitudeView ? "位置利用または高度表示がオフです" : "位置利用はオフです") :
                    pane.waiting ? "次の更新を待っています" :
                    pane.currentFeed.reasonCode === "rate_limited" ? "取得上限のため再試行を待っています" :
                    pane.currentFeed.status === "stale" ? "期限切れ · 最後に確認した移動情報" :
                    pane.currentFeed.status === "partial" ? "一部の区間を取得できません" :
                    pane.currentFeed.status === "ok" ? "" : "移動情報を確認できません"
                color: pane.t.warn
            }
            Label {
                Layout.fillWidth: true
                visible: map.visible && pane.segments.length > 0 && map.status !== Image.Ready
                text: "地図未取得 · 軌跡のみ表示"
                color: pane.t.muted
            }
            Item { Layout.fillHeight: true }
            GridLayout {
                visible: pane.controlsVisible
                columns: 2
                columnSpacing: 12
                rowSpacing: 12
                Repeater {
                    model: [["地図","map"],["履歴","history"],["ロガー","logger"],["高度","altitude"]]
                    Button {
                        required property var modelData
                        text: modelData[0]
                        font.family: type.textFamily
                        font.pixelSize: type.label
                        Layout.preferredWidth: 176
                        Layout.preferredHeight: type.target
                        onClicked: pane.opened("journey-" + modelData[1] + "-detail")
                    }
                }
            }
            Label { Layout.fillWidth: true; text: pane.currentFeed.source || ""; color: pane.t.muted }
            Label { Layout.fillWidth: true; text: pane.currentFeed.observedAt ? "観測  " + sceneState.localLabel(pane.currentFeed.observedAt) : ""; visible: !!text; color: pane.t.muted; font.pixelSize: type.note }
        }
    }

    ObservatoryText {
        t: pane.t; x: 72; y: pane.height - 54; width: 980; size: 19; pin: "bottom"
        text: pane.altitudeView ? "移動記録  ·  高度" : pane.historyView ? "保存された移動記録" :
              pane.loggerView ? "ロガー状態" : "記録軌跡  ·  欠測区間は接続しません"
        color: pane.t.faint
    }
    ObservatoryText {
        t: pane.t; x: 1050; y: pane.height - 54; width: 478; size: 19; pin: "bottom"; align: Text.AlignRight
        text: pane.currentFeed.status === "stale" ? "期限切れ  ·  最後に確認した移動情報" :
              pane.currentFeed.status === "partial" ? "一部の区間を取得できません" :
              pane.disabled ? "位置利用はオフです" : pane.waiting ? "次の更新を待っています" : ""
        color: text ? pane.t.warn : pane.t.faint
    }
}
