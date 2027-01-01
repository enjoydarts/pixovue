import QtQuick
import QtQuick.Controls
import "Japan.js" as Japan

Rectangle {
    id: pane
    required property string sceneId
    required property var disasters
    required property bool light
    required property bool fixture
    property var reports: ({})
    signal muteRequested(string eventKey)
    signal nextRequested()
    signal navigate(string target)
    signal closeRequested()
    color: light ? "#f5f2e9" : "#0b1112"
    readonly property color ink: light ? "#162623" : "#f1f0e9"
    readonly property color muted: light ? "#415752" : "#bcc7c1"
    readonly property color rule: light ? "#b3c0b9" : "#344540"
    readonly property color accent: cancelled ? muted : forecast || history ? gold : light ? "#9d2a31" : "#ff9d96"
    readonly property color gold: light ? "#805b28" : "#d4b887"
    readonly property var events: disasters.events || []
    property string selectedEventKey: ""
    property var fixtureMutedKeys: []
    property int page: 0
    onSceneIdChanged: { resetSelection(); beforeMore = -1 }
    onVisibleChanged: { resetSelection(); if (visible) forceActiveFocus() }
    onActiveKeyChanged: resetSelection()
    Keys.onEscapePressed: closeRequested()

    function resetSelection() {
        selectedEventKey = ""
        page = 0
    }

    function nextEvent() {
        if (events.length < 2) return
        const index = events.findIndex(event => event.eventKey === active.eventKey)
        selectedEventKey = String(events[(index + 1) % events.length].eventKey || "")
        page = 0
        nextRequested()
    }

    readonly property var alternateEvent: selectedEventKey ?
        events.find(event => event.eventKey === selectedEventKey) : null
    readonly property var active: {
        if (sceneId === "earthquake-cancel")
            return disasters.notice?.cancelled ? disasters.notice : ({})
        if (alternateEvent) return alternateEvent
        const candidate = disasters.active || ({})
        if (!sceneId || sceneId === candidate.kind) return candidate
        if (sceneId.startsWith("tsunami") && !sceneId.endsWith("history") && candidate.kind === "tsunami")
            return candidate
        if (candidate.kind !== "eew") return ({})
        const isForecast = candidate.category === "eew-forecast" || candidate.forecast === true
        if (sceneId === "eew-forecast" && isForecast) return candidate
        if (sceneId.startsWith("earthquake-") && !isForecast) return candidate
        return ({})
    }
    readonly property bool training: fixture || !!active.training || !!active.synthetic
    readonly property string activeKey: String(disasters.active?.eventKey || "") + "/" +
        String(disasters.active?.reportedAt || "") + "/" + String(disasters.active?.revision ?? "")
    readonly property string key: alternateEvent?.kind || sceneId || String(active.kind || "")
    readonly property bool wave: key.startsWith("tsunami")
    readonly property bool observed: key.startsWith("quake")
    readonly property bool storm: key.startsWith("typhoon")
    readonly property bool weather: key.startsWith("weather-")
    readonly property bool areaMap: key === "weather-map"
    readonly property bool trackMap: key === "typhoon-map"
    readonly property bool forecast: key === "eew-forecast" || active.category === "eew-forecast" || active.forecast === true
    readonly property bool cancelled: key === "earthquake-cancel" || active.cancelled === true
    readonly property bool silent: !!active.muted || (fixture && !!active.eventKey && fixtureMutedKeys.includes(String(active.eventKey)))
    readonly property bool history: key.endsWith("history")
    readonly property bool listMode: history || key === "tsunami-areas"
    readonly property bool partial: key === "tsunami-partial" || (history || storm || weather ?
        source.status !== "ok" || payload.coverage !== "complete" || !!payload.truncated ||
        !!payload.nextCursor || source.paginationStatus === "limit" :
        wave && tsunami.coverage !== "complete")
    readonly property var tsunami: disasters.tsunami || disasters.snapshot || ({})
    readonly property var source: reports[storm ? "typhoon" : weather ? "weather-alert" :
                                          wave ? "tsunami-history" : "quake-history"] || ({})
    readonly property var payload: source.payload || source
    readonly property var rows: {
        if (wave && !history) {
            const current = Array.from(tsunami.current || active.areas || [])
            if (key === "tsunami-areas" || key === "tsunami-partial" || !active.eventKey) return current
            return current.filter(row => "tsunami/" + row.eventId === active.eventKey)
                .sort((a,b) => (b.kind === active.title ? 1 : 0) - (a.kind === active.title ? 1 : 0))
        }
        if (wave) return Array.from(payload.items || []).map(report => {
            const item = (report.areas || [])[0] || ({})
            return {name: String(item.name || "津波情報") + (report.areaCount > 1 ? " ほか" + (report.areaCount-1) + "地域" : ""),
                    kind: report.cancel ? "取消" : item.kind, reportedAt:report.reportedAt, wave:report.cancel ? "" : item.wave, cancelled:!!report.cancel}
        })
        if (weather) return Array.from(payload.alerts || []).map(alert => ({
            code:alert.targetCode, title:alert.name, name:alert.targetName, reportedAt:alert.issuedAt, receivedAt:alert.receivedAt, kind:alert.kind
        }))
        if (storm) return Array.from(payload.storms || []).map(item => {
            const points = Array.from(item.points || [])
            const center = points.find(point => point.label === "実況") || points[0] || ({})
            return {name:item.name || item.number, reportedAt:item.reportedAt, description:item.classification,
                    latitude:center.latitude, longitude:center.longitude, track:points,
                    pressure:typeof center.pressureHpa === "number" ? center.pressureHpa + " hPa" : "",
                    pressureCaption:String(center.label || "").includes("予報") ? "予報の中心気圧" : "中心気圧"}
        })
        if (observed && !history) {
            const live = Array.from(disasters.earthquakes || []).concat(Array.from(tsunami.earthquakes || []))
            if (live.length) return live.sort((a,b) => Date.parse(b.reportedAt) - Date.parse(a.reportedAt))
        }
        return Array.from(payload.items || payload.events || [])
    }
    readonly property var first: rows.length ? rows[listMode ? 0 : page % rows.length] : ({})
    property int beforeMore: -1
    onRowsChanged: {
        if (listMode && page * 5 >= rows.length) page = 0
        if (history && beforeMore >= 0 && rows.length > beforeMore) {
            page = Math.floor(beforeMore / 5)
            beforeMore = -1
        }
    }
    readonly property bool needsConsent: !fixture && (weather || history) && !reports.settings?.disasterLocationConsent
    readonly property string emptyText: needsConsent ? "位置情報設定で防災の地域利用を許可してください" :
        source.reasonCode === "refresh_pending" ? "次の更新を待っています" :
        source.reasonCode === "rate_limited" ? "取得上限のため再試行を待っています" :
        wave && !history ? (partial ? "取得できた予報区はありません。現在の発表は未確認です。" :
                            "表示できる予報区はありません。最新の発表を確認してください。") :
        payload.coverage === "complete" && source.status === "ok" ? "対象の発表はありません" : "情報を取得できていません"
    readonly property string headline: {
        if (cancelled) return "緊急地震速報　取消"
        if (key === "tsunami-areas") return "津波予報区一覧"
        if (history) return wave ? "津波情報履歴" : "地震履歴"
        if (wave) return partial ? "津波情報　復旧中" : String(active.title || first.kind || "津波情報")
        if (observed) return "地震情報（観測）"
        if (storm) return key === "typhoon-map" ? "台風予報地図" : "台風情報"
        if (weather) return key === "weather-map" ? "気象警報　区域地図" : "気象警報"
        return String(active.title || (forecast ? "緊急地震速報（予報）" : "緊急地震速報（警報）"))
    }
    readonly property string value: {
        if (cancelled) return "取消"
        if (wave) return String(first.kind || active.title || (partial ? "一部未確認" : "未確認"))
        if (weather) return String(first.title || first.kind || (partial ? "未確認" : "発表なし"))
        if (storm) return String(first.pressure || (rows.length || partial ? "未確認" : "発表なし"))
        if (observed) return first.cancel ? "取消" : label(first.intensity ?? first.maxIntensity)
        return label(active.intensity ?? active.forecastIntensity)
    }
    function stamp(value) {
        if (!value) return "未確認"
        if (!String(value).includes("T") || String(value).endsWith(" JST")) return String(value)
        const dt = Date.parse(value)
        return isNaN(dt) ? "未確認" : new Date(dt + 32400000).toISOString().slice(11,19) + " JST"
    }
    function label(value) {
        return value === undefined || value === null || value === "" ? "未確認" : String(value)
    }
    readonly property var waveEvent: {
        if (!first.eventId) return active
        const eventKey = "tsunami/" + first.eventId
        return active.eventKey === eventKey ? active : events.find(event => event.eventKey === eventKey) || ({})
    }
    readonly property var issuedAt: wave && !history && rows.length ?
        first.reportedAt || waveEvent.reportedAt : active.reportedAt || first.reportedAt
    readonly property string reported: wave && !history ? areaTime(issuedAt, true) : stamp(issuedAt)
    readonly property string issued: wave && !listMode ? (first.reportedAt ? "選択中の予報区の発表 " : "発表 ") + reported :
        issuedAt ? "発表 " + reported : "確認 " + stamp(source.observedAt)
    function areaTime(value, includeSeconds) {
        if (typeof value !== "string" || !value.includes("T") || isNaN(Date.parse(value)))
            return label(value)
        return new Date(Date.parse(value) + 32400000).toISOString().slice(5, includeSeconds ? 19 : 16).replace("T", " ") + " JST"
    }

    function historyStamp(value) {
        if (!history || !String(value || "").includes("T") || isNaN(Date.parse(value))) return stamp(value)
        return new Date(Date.parse(value) + 32400000).toISOString().slice(5,16).replace("T"," ") + " JST"
    }
    readonly property string reception: fixture ? (partial ? "復旧中" : "訓練受信") :
        disasters.eewGap ? "受信空白あり" : disasters.connection === "receiving" ? "購読中" :
        disasters.connection === "disabled" ? "無効" : "未確認"
    readonly property string targetState: wave ? String(waveEvent.target || "") : String(active.target || "")
    readonly property string target: targetState === "in" ? "該当" :
        targetState === "out" ? "対象外" : targetState === "not_applicable" ? "監視対象なし" : "未確認"
    readonly property string guidance: {
        if (wave && partial) return "取得済みの予報区のみ表示しています。未取得の区域と解除は未確認です。"
        if (active.instruction) return String(active.instruction)
        if (active.message) return String(active.message)
        if (wave) return "予想と観測を区別し、気象庁・自治体の最新の発表を確認してください。"
        if (observed || weather || storm) return "気象庁・自治体の最新の公式情報を確認してください。"
        if (target === "未確認") return "監視地域の該当状況は未確認です。周囲の状況を確認してください。"
        return "予想震度は観測震度とは異なります。"
    }

    function tsunamiTone(row) {
        const kind = String(row.kind || "")
        if (kind.includes("注意報")) return 1
        if (kind.includes("警報")) return 2
        const code = String(row.kindCode || "")
        if (code === "62") return 1
        return ["51", "52", "53"].includes(code) ? 2 : 0
    }

    function magnitude(row) {
        return row.cancel || row.cancelled ? "—" :
            Number.isFinite(row.magnitude) ? "M " + row.magnitude : "未確認"
    }
    readonly property var detail: cancelled ? [
        ["対象", label(active.eventKey)],
        ["取消時刻", reported], ["受信時刻", stamp(active.receivedAt)]] :
        wave ? [["予想到達", areaTime(first.arrival)], ["監視地域", target],
                ["受信日時", areaTime(first.receivedAt || waveEvent.receivedAt, true)],
                ["情報範囲", partial ? "一部未確認" : "取得済み"]] :
        [["発表時刻", reported], [storm ? first.pressureCaption || "中心気圧" : observed ? "規模" : "地域", storm ? label(first.pressure) :
             observed ? magnitude(first) : label(active.area || first.name)],
         ["受信時刻", stamp(active.receivedAt || first.receivedAt)]]

    component Copy: Text {
        font.family: "Noto Sans CJK JP"
        font.pixelSize: 25
        textFormat: Text.PlainText
        color: pane.ink
        maximumLineCount: 1
        elide: Text.ElideRight
        verticalAlignment: Text.AlignVCenter
    }
    component Pair: Item {
        property string caption
        property string reading
        Copy { width: parent.width; font.pixelSize: 18; color: pane.muted; text: parent.caption }
        Copy { width: parent.width - 10; y: 28; height: 60; font.pixelSize: 39; fontSizeMode: Text.HorizontalFit; minimumPixelSize: 21; text: parent.reading }
    }
    Rectangle { width: parent.width; height: 8; color: pane.cancelled ? pane.gold : pane.accent }
    // Capture pointer events so the underlying page cannot accept actions.
    MouseArea { anchors.fill: parent }
    Item {
        anchors.fill: parent
        anchors.leftMargin: 32
        anchors.rightMargin: 32
        Copy { y: 34; height: 58; width: parent.width - 370; text: pane.headline; font.pixelSize: 40 }
        Copy { y: 37; height: 52; anchors.right: parent.right; text: pane.reported; color: pane.muted; font.pixelSize: 24 }
        Copy { y: 96; width: parent.width; text: (history ? "履歴・再通知なし" : issued) +
                    (active.revision ? "　 第" + active.revision + "報" : "") +
                    (silent ? "　 消音中" : "") + (partial ? "　 一部未確認" : ""); font.pixelSize: 19; color: pane.muted }
        Rectangle { y: 132; width: parent.width; height: 1; color: pane.rule }
        Rectangle {
            y: 151; width: parent.width; height: 52
            color: Qt.tint(pane.color, Qt.rgba(accent.r,accent.g,accent.b,0.10))
            Copy {
                x: 17; width: parent.width - 34; height: parent.height; font.pixelSize: 23; color: pane.accent; font.bold: true
                text: training ? "訓練・合成データ　実際の警報ではありません" +
                          (partial ? "　｜　一部未確認" : "") :
                      cancelled ? "当該速報は取り消されました" :
                      history ? "履歴　現在の警報状況は最新の発表で確認してください" :
                      partial ? "一部未確認　受信状況と最新の発表を確認してください" : pane.headline
            }
        }
        Item {
            id: body
            y: 222; height: parent.height - 383; width: parent.width
            visible: !listMode
            readonly property bool mapFirst: areaMap || trackMap
            readonly property real detailX: width * 0.415
            readonly property real summaryWidth: detailX - 34
            // Stage height ranges from 900 to 1000 logical pixels.
            readonly property real compact: Math.min(1, Math.max(0, (617 - height) / 100))
            readonly property real detailHeight: wave ? 174 : 99
            readonly property real summaryPairY: wave ? 258 - 62 * compact : 327 - 28 * compact

            Item {
                width: body.summaryWidth
                height: parent.height
                visible: !body.mapFirst
                Copy {
                    width: parent.width
                    text: cancelled || wave ? "発表状態" : observed ? "観測最大震度" :
                          weather ? "発表種別" : storm ? first.pressureCaption || "中心気圧" : "予想最大震度"
                    font.pixelSize: 25; color: pane.muted
                }
                Copy {
                    y: 38; height: wave ? 142 - 47 * body.compact : 186 - 20 * body.compact
                    width: parent.width; text: pane.value
                    font.pixelSize: weather || wave ? 122 : 192; minimumPixelSize: 40
                    fontSizeMode: Text.Fit
                    color: cancelled || observed || storm ? pane.ink :
                           wave && pane.tsunamiTone(first) === 1 ? pane.gold : pane.accent
                }
                Copy {
                    width: parent.width
                    y: wave ? 184 - 46 * body.compact : 225 - 20 * body.compact
                    height: wave ? 72 - 17 * body.compact : 79 - 6 * body.compact
                    maximumLineCount: 2; wrapMode: Text.Wrap; font.pixelSize: 29
                    text: cancelled ? "当該速報は取り消されました" :
                          wave ? rows.length ? label(first.name) : partial ? "表示できる予報区は未確認です" : "予報区　未確認" :
                          storm ? (rows.length ? [first.name, first.description].filter(Boolean).join("　") || "名称未確認" : emptyText) :
                          weather ? (rows.length ? label(first.name || first.title) : emptyText) :
                          "震源　" + label(active.hypocenter || first.hypocenter || first.name) +
                          (observed ? "　観測値" : "　予想値")
                }
                Pair {
                    visible: !cancelled && (!weather || !!active.target)
                    y: body.summaryPairY
                    width: (parent.width - 24) * 0.5
                    caption: wave ? "予想最大" : "監視地域"
                    reading: wave ? label(first.wave) : pane.target
                }
                Pair {
                    visible: !cancelled
                    y: body.summaryPairY
                    x: (parent.width + 24) * 0.5; width: parent.width - x
                    caption: wave ? "観測" : "受信状態"
                    reading: wave ? label((first.observations || [])[0]?.wave) : pane.reception
                }
                Column {
                    y: 349 - 62 * body.compact; width: parent.width; spacing: 0
                    visible: wave && rows.length > 0
                    Item {
                        width: parent.width; height: 33
                        Copy {
                            width: parent.width * 0.48; height: parent.height
                            text: "取得済みの予報区" + (rows.length > 2 ? "　" + rows.length + "件" : "")
                            color: pane.muted; font.pixelSize: 22
                        }
                        Copy { x: parent.width * 0.49; width: parent.width * 0.19; height: parent.height; text: "予想最大"; color: pane.muted; font.pixelSize: 20 }
                        Copy { x: parent.width * 0.69; width: parent.width - x; height: parent.height; text: "予想到達"; color: pane.muted; font.pixelSize: 20 }
                    }
                    Repeater {
                        model: pane.rows.slice(Math.floor(pane.page / 2) * 2, Math.floor(pane.page / 2) * 2 + 2)
                        delegate: Item {
                            required property var modelData
                            width: body.summaryWidth; height: 67 - 16 * body.compact
                            readonly property int tone: pane.tsunamiTone(modelData)
                            readonly property bool highlighted: modelData === pane.first
                            Rectangle {
                                width: 3; height: parent.height - 6; y: 3
                                color: parent.tone === 1 ? pane.gold : parent.tone === 2 ? pane.accent : pane.rule
                            }
                            Copy {
                                x: 12; width: parent.width * 0.48 - x
                                font.pixelSize: Math.round(23 - 3 * body.compact)
                                font.bold: parent.highlighted; text: label(modelData.name)
                            }
                            Copy {
                                x: 12; width: parent.width * 0.48 - x
                                y: parent.height * 0.75 - height / 2
                                font.pixelSize: Math.round(22 - 2 * body.compact); text: label(modelData.kind)
                                color: parent.tone === 1 ? pane.gold : parent.tone === 2 ? pane.accent : pane.muted
                            }
                            Copy {
                                x: parent.width * 0.49; width: parent.width * 0.19; height: parent.height
                                font.pixelSize: 30; text: label(modelData.wave)
                            }
                            Copy {
                                x: parent.width * 0.69; width: parent.width - x; height: parent.height
                                font.pixelSize: 26; minimumPixelSize: 18; fontSizeMode: Text.HorizontalFit; text: pane.areaTime(modelData.arrival)
                            }
                        }
                    }
                }
                Rectangle {
                    visible: !cancelled
                    width: parent.width; height: wave ? 96 - 8 * body.compact : 122
                    anchors.bottom: parent.bottom
                    color: Qt.tint(pane.color, Qt.rgba(accent.r,accent.g,accent.b,0.08))
                    Rectangle { width: 5; height: parent.height; color: pane.accent }
                    Copy {
                        x: 18; width: parent.width - 36; height: parent.height
                        text: pane.guidance; maximumLineCount: 3; wrapMode: Text.Wrap
                        color: pane.accent; font.pixelSize: 24; font.bold: true
                    }
                }
            }
            Canvas {
                id: map
                visible: !cancelled && (!weather || areaMap) && pane.visible && body.visible
                x: body.mapFirst ? 0 : body.detailX
                width: body.mapFirst ? body.width * 0.66 : body.width - x
                height: body.height - (body.mapFirst ? 48 : body.detailHeight + 86)
                property var areas: pane.rows
                property var selected: pane.active
                property var focusRow: pane.first
                property bool day: pane.light
                property bool hasGeometry: false
                onFocusRowChanged: requestPaint()
                onAreasChanged: requestPaint()
                onSelectedChanged: requestPaint()
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onDayChanged: requestPaint()
                onVisibleChanged: if (visible) requestPaint()

                onPaint: {
                    if (!visible) return
                    const c = getContext("2d")
                    c.reset()
                    const sea = day ? "#dde8e7" : "#242f35"
                    const land = day ? "#94b4b4" : "#52696b"
                    c.fillStyle = sea
                    c.fillRect(0, 0, width, height)

                    const paths = Japan.paths()
                    const coastTones = {}
                    if (pane.wave) {
                        for (const row of areas) {
                            if (row.code)
                                coastTones[Number(row.code)] = Math.max(coastTones[Number(row.code)] || 0, pane.tsunamiTone(row))
                        }
                    }
                    const region = pane.areaMap && focusRow.code ? Number(focusRow.code) : 0
                    const highlighted = paths.filter(path =>
                        (region && path[0] === 0 && path[1] === region) ||
                        (pane.wave && path[0] === 2 && coastTones[path[1]]))
                    const track = pane.storm ? focusRow.track || [] : []
                    hasGeometry = pane.storm ? track.some(point => Number.isFinite(point.latitude) &&
                        Number.isFinite(point.longitude)) : highlighted.length > 0

                    let west = Infinity, east = -Infinity, south = Infinity, north = -Infinity
                    function extend(latitude, longitude) {
                        if (!Number.isFinite(latitude) || !Number.isFinite(longitude)) return
                        west = Math.min(west, longitude); east = Math.max(east, longitude)
                        south = Math.min(south, latitude); north = Math.max(north, latitude)
                    }
                    for (const path of highlighted) {
                        for (let i = 2; i < path.length; i += 2)
                            extend(path[i] / 10000, path[i + 1] / 10000)
                    }
                    for (const point of track) extend(point.latitude, point.longitude)
                    const zoomed = Number.isFinite(west)
                    const minSpan = region ? 1.5 : 5
                    const centerLon = zoomed ? (west + east) / 2 : 136.0
                    const centerLat = zoomed ? (south + north) / 2 : 35.0
                    const lonSpan = zoomed ? Math.max(minSpan, (east - west) * 1.55) : 26
                    const latSpan = zoomed ? Math.max(minSpan, (north - south) * 1.55) : 22
                    const scale = Math.min(width / (lonSpan * 0.81), height / latSpan)
                    const px = lon => width / 2 + (lon - centerLon) * scale * 0.81
                    const py = lat => height / 2 - (lat - centerLat) * scale

                    function drawPath(path) {
                        c.beginPath()
                        c.moveTo(px(path[3] / 10000), py(path[2] / 10000))
                        for (let i = 4; i < path.length; i += 2)
                            c.lineTo(px(path[i + 1] / 10000), py(path[i] / 10000))
                    }
                    for (const path of paths) {
                        if (path[0] !== 0) continue
                        drawPath(path)
                        c.fillStyle = region && path[1] === region ? pane.accent : land
                        c.fill()
                    }
                    c.fillStyle = sea
                    for (const path of paths) {
                        if (path[0] !== 1) continue
                        drawPath(path)
                        c.fill()
                    }
                    if (pane.wave) {
                        c.lineJoin = "round"
                        c.lineCap = "round"
                        for (const path of highlighted) {
                            drawPath(path)
                            c.strokeStyle = coastTones[path[1]] === 1 ? pane.gold : pane.accent
                            c.lineWidth = 3
                            c.stroke()
                        }
                    }
                    if (pane.storm) {
                        let previous = null
                        for (const point of track) {
                            if (!Number.isFinite(point.longitude) || !Number.isFinite(point.latitude)) {
                                previous = null
                                continue
                            }
                            const predicted = String(point.label || "").includes("予報")
                            const color = point.label === "実況" ? pane.accent : pane.gold
                            const x = px(point.longitude), y = py(point.latitude)
                            if (previous) {
                                c.beginPath()
                                c.setLineDash(predicted ? [8, 6] : [])
                                c.moveTo(previous.x, previous.y)
                                c.lineTo(x, y)
                                c.strokeStyle = color
                                c.lineWidth = 2
                                c.stroke()
                                c.setLineDash([])
                            }
                            c.beginPath()
                            c.arc(x, y, 5, 0, Math.PI * 2)
                            c.fillStyle = color
                            c.fill()
                            previous = {x, y}
                        }
                    }
                    const lon = selected.longitude ?? focusRow.longitude
                    const lat = selected.latitude ?? focusRow.latitude
                    if (!pane.wave && !pane.weather && Number.isFinite(lon) && Number.isFinite(lat)) {
                        c.strokeStyle = pane.accent
                        c.lineWidth = 3
                        c.beginPath()
                        c.arc(px(lon), py(lat), 10, 0, Math.PI * 2)
                        c.stroke()
                        c.fillStyle = pane.accent
                        c.beginPath()
                        c.arc(px(lon), py(lat), 5, 0, Math.PI * 2)
                        c.fill()
                    }
                }
            }
            Copy {
                visible: map.visible
                x: map.x; y: map.y + map.height + 7; height: 33; width: map.width; font.pixelSize: 21
                color: pane.muted
                text: "気象庁 GIS　" + (pane.wave && map.hasGeometry ? "警報（赤）・注意報（金）の沿岸" :
                    pane.wave ? "沿岸形状未確認" :
                    pane.areaMap && map.hasGeometry ? "対象区域を着色" :
                    pane.areaMap ? "区域境界未取得" :
                    pane.storm && map.hasGeometry ? "配信された位置" + (first.track?.some(point => String(point.label || "").includes("予報")) ? "　破線は予報" : "") :
                    pane.storm ? "位置情報未確認" : "簡略地図")
            }
            Column {
                visible: body.mapFirst
                x: map.width + 40; width: body.width - x; spacing: 26
                Copy {
                    width: parent.width; height: 105; text: areaMap ? pane.value : label(first.name)
                    font.pixelSize: 46; fontSizeMode: Text.Fit; minimumPixelSize: 26
                    color: areaMap ? pane.accent : pane.ink
                }
                Pair { width: parent.width; height: 88; caption: areaMap ? "対象区域" : first.pressureCaption || "中心気圧"; reading: areaMap ? label(first.name) : pane.value }
                Pair { width: parent.width; height: 88; caption: "発表"; reading: pane.reported }
                Copy {
                    width: parent.width; height: 128; maximumLineCount: 3; wrapMode: Text.Wrap
                    font.pixelSize: 24; color: pane.muted
                    text: areaMap && !map.hasGeometry && rows.length ?
                              "対象区域の境界を地図に表示できません。区域名と公式発表を確認してください。" :
                          rows.length ? pane.guidance : pane.emptyText
                }
            }
            Repeater {
                model: body.mapFirst ? [] : pane.detail
                delegate: Pair {
                    required property int index
                    required property var modelData
                    width: cancelled || weather ? body.width - body.detailX : (body.width - body.detailX) / (wave ? 2 : 3)
                    x: body.detailX + (cancelled || weather ? 0 : width * (wave ? index % 2 : index))
                    y: cancelled || weather ? index * 126 : body.height - body.detailHeight + (wave ? Math.floor(index / 2) * 86 : 0)
                    caption: modelData[0]; reading: modelData[1]
                }
            }
        }
        Item {
            id: evidence
            y: 225; width: parent.width; height: parent.height - 395; visible: listMode
            readonly property real kindX: width * 0.39
            readonly property real heightX: width * 0.6
            readonly property real timeX: width * 0.79
            readonly property real rowHeight: Math.min(127, (height - 59) / Math.min(5, Math.max(1, rows.length - page * 5)))
            Copy { visible: !rows.length; width: parent.width; height: 85; font.pixelSize: 39; text: pane.emptyText }
            Item {
                width: parent.width; height: 55; visible: rows.length > 0
                Copy { width: evidence.kindX; height: parent.height; color: pane.muted; text: wave ? "予報区" : "震源" }
                Copy { x: evidence.kindX; width: evidence.heightX - x; height: parent.height; color: pane.muted; text: wave ? "発表区分" : "最大震度" }
                Copy { x: evidence.heightX; width: evidence.timeX - x; height: parent.height; color: pane.muted; text: wave ? "予想最大" : "規模" }
                Copy { x: evidence.timeX; width: parent.width - x; height: parent.height; color: pane.muted; text: wave && !history ? "予想到達" : "発表" }
            }
            Repeater {
                model: pane.rows.slice(page * 5, page * 5 + 5)
                delegate: Item {
                    required property int index
                    required property var modelData
                    width: evidence.width; height: evidence.rowHeight; y: 56 + index * height
                    readonly property int tone: pane.wave ? pane.tsunamiTone(modelData) : 0
                    readonly property bool wasCancelled: !!modelData.cancel || !!modelData.cancelled
                    Rectangle { width: parent.width; height: 1; color: pane.rule }
                    Rectangle { visible: parent.tone > 0 && !parent.wasCancelled; y: 9; width: 5; height: parent.height - 18; color: parent.tone === 1 ? pane.gold : pane.accent }
                    Copy {
                        x: wave ? 20 : 0; width: evidence.kindX - x - 20; height: parent.height
                        font.pixelSize: 36; minimumPixelSize: 22; fontSizeMode: Text.HorizontalFit
                        text: label(modelData.name || modelData.hypocenter || modelData.title)
                    }
                    Copy {
                        x: evidence.kindX; width: evidence.heightX - x - 14; height: parent.height
                        font.pixelSize: 37; minimumPixelSize: 22; fontSizeMode: Text.HorizontalFit
                        color: parent.tone === 1 ? pane.gold : parent.tone === 2 ? pane.accent : pane.ink
                        text: parent.wasCancelled ? "取消" : label(modelData.kind || modelData.intensity || modelData.maxIntensity)
                    }
                    Copy {
                        x: evidence.heightX; width: evidence.timeX - x - 14; height: parent.height
                        font.pixelSize: wave ? 53 : 38; minimumPixelSize: 22; fontSizeMode: Text.HorizontalFit
                        text: wave ? parent.wasCancelled ? "—" : label(modelData.wave) : pane.magnitude(modelData)
                    }
                    Copy {
                        x: evidence.timeX; width: parent.width - x; height: parent.height
                        font.pixelSize: 34; minimumPixelSize: 21; fontSizeMode: Text.HorizontalFit
                        text: wave && !history ? pane.areaTime(modelData.arrival) : historyStamp(modelData.reportedAt)
                    }
                }
            }
        }
        Flickable {
            id: actionStrip
            y: parent.height - 133; height: 62
            width: parent.width; clip: true
            contentWidth: actionRow.implicitWidth
            contentHeight: height
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            Row {
                id: actionRow
                height: parent.height
                spacing: 12
                Repeater {
                model: {
                    let choices = []
                    if (!cancelled && !history && !weather && !storm && !observed && !listMode) {
                        if (active.eventKey && !active.cancelled) choices.push(["消音", "mute"])
                        if (events.length > 1 && active.eventKey) choices.push(["次の速報", "next"])
                    }
                    if (!listMode && (weather || storm || observed) && rows.length > 1) choices.push(["次の発表", "report"])
                    if (!listMode && wave && rows.length > 1) choices.push(["次の予報区", "report"])
                    if (listMode && rows.length > 5) choices.push(["次のページ", "page"])
                    if (history && payload.nextCursor && !fixture && (page + 1) * 5 >= rows.length)
                        choices.push([source.paginationStatus === "loading" ? "読込中" :
                                      source.paginationStatus === "unavailable" ? "再取得" : "続きの履歴を取得", "more"])
                    if (wave && !listMode) choices.push(["予報区一覧", "tsunami-areas"],["履歴", "tsunami-history"])
                    else if (wave && !history) choices.push(["履歴", "tsunami-history"])
                    else if (wave) choices.push(["予報区一覧", "tsunami-areas"])
                    if (storm) choices.push([key === "typhoon-map" ? "台風一覧" : "予報地図", key === "typhoon-map" ? "typhoon" : "typhoon-map"])
                    if (weather) choices.push([key === "weather-map" ? "警報一覧" : "区域地図", key === "weather-map" ? "weather-alert" : "weather-map"])
                    if (observed && !history) choices.push(["履歴", "quake-history"])
                    return choices.concat([["閉じる","close"],["気象警報","weather-alert"],["地震","quake"],["津波","tsunami-warning"],["台風","typhoon"]])
                }
                delegate: Button {
                    required property var modelData
                    height: 58; width: Math.max(100, implicitContentWidth + 40)
                    onActiveFocusChanged: if (activeFocus) {
                        actionStrip.contentX = Math.max(0, Math.min(x,
                            Math.max(actionStrip.contentX, x + width - actionStrip.width)))
                    }
                    text: modelData[1] === "mute" && silent ? "消音中" : modelData[0]
                    enabled: !(modelData[1] === "mute" && silent) &&
                        !(modelData[1] === "more" && source.paginationStatus === "loading")
                    background: Rectangle {
                        color: parent.activeFocus || parent.down ? Qt.tint(pane.color, "#307f9999") : "transparent"
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: parent.activeFocus ? 3 : 1; color: parent.activeFocus ? pane.gold : pane.rule }
                    }
                    contentItem: Copy { text: parent.text; font.pixelSize: 22; color: parent.activeFocus ? pane.gold : pane.ink; horizontalAlignment: Text.AlignHCenter }
                    onClicked: {
                        const to = modelData[1]
                        if (to === "mute") {
                            if (fixture) fixtureMutedKeys = fixtureMutedKeys.concat(String(active.eventKey))
                            else pane.muteRequested(String(active.eventKey || ""))
                        } else if (to === "close") pane.closeRequested()
                        else if (to === "next") pane.nextEvent()
                        else if (to === "more") { beforeMore = rows.length; sceneState.select(key + "-next") }
                        else if (to === "report") page = (page + 1) % Math.max(1,rows.length)
                        else if (to === "page") page = (page + 1) % Math.max(1,Math.ceil(rows.length / 5))
                        else pane.navigate(to)
                    }
                }
                }
            }
        }
        Rectangle { y: parent.height - 62; width: parent.width; height: 1; color: pane.rule }
        Copy { y: parent.height - 51; height: 38; font.pixelSize: 19; color: pane.muted; width: parent.width
               text: "気象庁 / DMDATA.JP　" + (training ? "合成・訓練表示" : "公式発表を確認") +
                     "　｜　速報受信　" + pane.reception }
    }
}
