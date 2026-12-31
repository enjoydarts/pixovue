import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: pane
    required property var journey
    required property var colors
    required property var elevation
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
        return typeof value === "number" && Number.isFinite(value) ? value + " m" : "—"
    }
    readonly property bool waiting: currentFeed.reasonCode === "refresh_pending"
    readonly property bool disabled: currentFeed.reasonCode === "not_enabled"
    readonly property bool permitted: journey.locationConsent === "granted"
    readonly property var segments: permitted ? journey.segments || [] : []

    component Label: Text {
        color: pane.colors.ink
        font.family: "Manrope"
        font.pixelSize: 18
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }

    RowLayout {
        anchors.fill: parent
        spacing: 24
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredWidth: 890
            clip: true
            Image {
                id: map
                anchors.fill: parent
                visible: !pane.altitudeView && !pane.historyView && !pane.loggerView
                source: pane.permitted && pane.journey.mapPath ? pane.journey.mapPath : ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true
            }
            Canvas {
                id: route
                anchors.centerIn: parent
                width: map.status === Image.Ready ? map.paintedWidth : Math.max(0, parent.width - 32)
                height: map.status === Image.Ready ? map.paintedHeight : Math.max(0, parent.height - 32)
                visible: map.visible && pane.segments.length > 0
                property var segments: pane.segments
                property color accent: pane.colors.accent
                onSegmentsChanged: requestPaint()
                onAccentChanged: requestPaint()
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onPaint: {
                    const c = getContext("2d")
                    c.reset()
                    c.strokeStyle = accent
                    c.lineWidth = 3
                    c.lineCap = "round"
                    c.lineJoin = "round"
                    for (const segment of segments) {
                        c.beginPath()
                        let started = false
                        for (const point of segment) {
                            if (typeof point.x !== "number" || typeof point.y !== "number" ||
                                point.x < 0 || point.x > 1000 || point.y < 0 || point.y > 1000) {
                                started = false
                                continue
                            }
                            const x = point.x * width / 1000, y = point.y * height / 1000
                            if (started) c.lineTo(x, y)
                            else c.moveTo(x, y)
                            started = true
                        }
                        c.stroke()
                    }
                }
            }
            TimeSeries {
                anchors.fill: parent
                visible: pane.altitudeView && pane.elevations.length > 0
                points: pane.elevationPoints
                unit: "m"
                ink: pane.colors.muted
                rule: pane.colors.rule
                accent: pane.colors.accent
            }
            Label {
                anchors.centerIn: parent
                visible: pane.altitudeView && pane.elevations.length === 0
                text: pane.disabled ? "位置利用または高度表示がオフです" :
                    pane.waiting ? "次の更新を待っています" : "利用可能な高度データはありません"
                color: pane.colors.muted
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
                color: pane.colors.muted
            }
            Label {
                anchors.centerIn: parent
                visible: map.visible && pane.segments.length === 0
                text: pane.disabled ? "移動シーンの位置利用はオフです" :
                    pane.waiting ? "次の更新を待っています" :
                    pane.permitted ? "移動軌跡を取得できません" :
                    pane.journey.locationConsent === "not_granted" ? "位置情報の利用は許可されていません" : "位置情報の利用状態を確認できません"
                color: colors.muted
            }
        }
        ColumnLayout {
            Layout.fillHeight: true
            Layout.preferredWidth: 275
            spacing: 14
            Label { text: pane.altitudeView ? "最高高度" : "今日の移動距離"; color: colors.muted }
            Label {
                text: pane.altitudeView ? pane.metres(Math.max(...pane.elevations)) :
                    pane.permitted && typeof pane.journey.distanceKm === "number" ?
                    pane.journey.distanceKm.toFixed(1) + " km" : "—"
                font.pixelSize: 55
            }
            Label {
                Layout.fillWidth: true
                text: pane.altitudeView ? (pane.elevation.locationConsent === "granted" ?
                    "上昇 " + pane.metres(pane.elevation.ascentM) + "  ·  下降 " + pane.metres(pane.elevation.descentM) : "") :
                    pane.permitted && pane.journey.locality ? pane.journey.locality : ""
                color: colors.muted
            }
            Label {
                Layout.fillWidth: true
                text: pane.disabled ? (pane.altitudeView ? "位置利用または高度表示がオフです" : "位置利用はオフです") :
                    pane.waiting ? "次の更新を待っています" :
                    pane.currentFeed.reasonCode === "rate_limited" ? "取得上限のため再試行を待っています" :
                    pane.currentFeed.status === "stale" ? "期限切れ · 最後に確認した移動情報" :
                    pane.currentFeed.status === "partial" ? "一部の区間を取得できません" :
                    pane.currentFeed.status === "ok" ? "" : "移動情報を確認できません"
                color: colors.gold
            }
            Label {
                Layout.fillWidth: true
                visible: map.visible && pane.segments.length > 0 && map.status !== Image.Ready
                text: "地図未取得 · 軌跡のみ表示"
                color: colors.muted
            }
            Item { Layout.fillHeight: true }
            Button { text: "地図"; onClicked: pane.opened("journey-map-detail") }
            Button { text: "履歴"; onClicked: pane.opened("journey-history-detail") }
            Button { text: "ロガー"; onClicked: pane.opened("journey-logger-detail") }
            Button { text: "高度"; onClicked: pane.opened("journey-altitude-detail") }
            Label { Layout.fillWidth: true; text: pane.currentFeed.source || ""; color: colors.muted }
            Label { Layout.fillWidth: true; text: pane.currentFeed.observedAt || ""; color: colors.muted; font.pixelSize: 14 }
        }
    }
}
