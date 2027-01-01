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
    readonly property color accent: cancelled ? muted : light ? "#9d2a31" : "#ff9d96"
    readonly property color gold: light ? "#805b28" : "#d4b887"
    readonly property var events: disasters.events || []
    property int eventIndex: 0
    property int page: 0
    property bool demoMuted: false
    onSceneIdChanged: { page = 0; beforeMore = -1; demoMuted = false; eventIndex = 0 }
    onVisibleChanged: { eventIndex = 0; page = 0; if (visible) forceActiveFocus() }
    Keys.onEscapePressed: closeRequested()
    readonly property var active: {
        if (eventIndex > 0 && events.length > eventIndex) return events[eventIndex]
        if (sceneId === "earthquake-cancel" && disasters.notice?.cancelled) return disasters.notice
        const candidate = disasters.active || ({})
        if (fixture || !sceneId || sceneId === candidate.kind) return candidate
        if (sceneId.startsWith("tsunami") && candidate.kind === "tsunami") return candidate
        if ((sceneId.startsWith("earthquake") || sceneId.startsWith("eew")) && candidate.kind === "eew") return candidate
        return ({})
    }
    readonly property bool training: fixture || !!active.training || !!active.synthetic
    readonly property string activeKey: String(disasters.active?.eventKey || "") + "/" + String(disasters.active?.reportedAt || "")
    readonly property string key: eventIndex > 0 && active.kind ? active.kind : sceneId || String(active.kind || "")
    readonly property bool wave: key.startsWith("tsunami")
    readonly property bool observed: key.startsWith("quake")
    readonly property bool storm: key.startsWith("typhoon")
    readonly property bool weather: key.startsWith("weather-")
    readonly property bool forecast: key === "eew-forecast" || active.category === "eew-forecast" || !!active.forecast
    readonly property bool cancelled: key === "earthquake-cancel" || active.cancelled === true
    readonly property bool silent: !!active.muted || demoMuted || key === "earthquake-muted"
    readonly property bool history: key.endsWith("history")
    readonly property bool listMode: history || key === "tsunami-areas"
    readonly property bool partial: key === "tsunami-partial" || (history || storm || weather ?
        payload.coverage !== "complete" || !!payload.truncated || !!payload.nextCursor || source.paginationStatus === "limit" :
        wave && tsunami.coverage !== "complete")
    readonly property var tsunami: disasters.tsunami || disasters.snapshot || ({})
    readonly property var source: reports[storm ? "typhoon" : weather ? "weather-alert" :
                                          wave ? "tsunami-history" : "quake-history"] || ({})
    readonly property var payload: source.payload || source
    readonly property var rows: {
        if (wave && !history) {
            const current = Array.from(tsunami.current || active.areas || [])
            if (key === "tsunami-areas" || !active.eventKey) return current
            return current.filter(row => "tsunami/" + row.eventId === active.eventKey)
                .sort((a,b) => (b.kind === active.title ? 1 : 0) - (a.kind === active.title ? 1 : 0))
        }
        if (wave) return Array.from(payload.items || []).map(report => {
            const item = (report.areas || [])[0] || ({})
            return {name: String(item.name || "津波情報") + (report.areaCount > 1 ? " ほか" + (report.areaCount-1) + "地域" : ""),
                    kind: report.cancel ? "取消" : item.kind, reportedAt:report.reportedAt, wave:report.cancel ? "" : item.wave}
        })
        if (weather) return Array.from(payload.alerts || []).map(alert => ({
            code:alert.targetCode, title:alert.name, name:alert.targetName, reportedAt:alert.issuedAt, kind:alert.kind
        }))
        if (storm) return Array.from(payload.storms || []).map(item => {
            const points = Array.from(item.points || [])
            const center = points.find(point => point.label === "実況") || points[0] || ({})
            return {name:item.name || item.number, reportedAt:item.reportedAt, description:item.classification,
                    latitude:center.latitude, longitude:center.longitude, track:points,
                    pressure:typeof center.pressureHpa === "number" ? center.pressureHpa + " hPa" : ""}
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
        payload.coverage === "complete" && source.status === "ok" ? "対象の発表はありません" : "情報を取得できていません"
    readonly property string headline: {
        if (cancelled) return "緊急地震速報　取消"
        if (key === "tsunami-areas") return "津波予報区一覧"
        if (history) return wave ? "津波情報履歴" : "地震履歴"
        if (wave) return String(active.title || first.kind || (partial ? "津波情報　復旧中" : "津波情報"))
        if (observed) return "地震情報（観測）"
        if (storm) return key === "typhoon-map" ? "台風予報地図" : "台風情報"
        if (weather) return key === "weather-map" ? "気象警報　区域地図" : "気象警報"
        return String(active.title || (forecast ? "緊急地震速報（予報）" : "緊急地震速報（警報）"))
    }
    readonly property string value: {
        if (cancelled) return "取消"
        if (wave) return String(first.kind || active.title || "未確認")
        if (weather) return String(first.title || first.kind || (partial ? "未確認" : "発表なし"))
        if (storm) return String(first.name || first.title || (partial ? "未確認" : "発表なし"))
        if (observed) return first.cancel ? "取消" : label(first.intensity ?? first.maxIntensity)
        return label(active.intensity ?? active.forecastIntensity ?? (fixture ? (forecast ? "4" : "5弱") : ""))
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
    readonly property string reported: stamp(active.reportedAt || first.reportedAt || (fixture ? "21:58:08 JST" : ""))
    readonly property string issued: active.reportedAt || first.reportedAt ? "発表 " + reported : "確認 " + stamp(source.observedAt)
    function historyStamp(value) {
        if (!history || !String(value || "").includes("T") || isNaN(Date.parse(value))) return stamp(value)
        return new Date(Date.parse(value) + 32400000).toISOString().slice(5,16).replace("T"," ") + " JST"
    }
    readonly property string reception: fixture ? (partial ? "復旧中" : "訓練受信") :
        disasters.eewGap ? "受信空白あり" : disasters.connection === "receiving" ? "購読中" :
        disasters.connection === "disabled" ? "無効" : "未確認"
    readonly property string target: fixture ? "該当" : active.target === "in" ? "該当" :
        active.target === "out" ? "対象外" : "未確認"
    readonly property var detail: cancelled ? [
        ["対象", label(active.eventKey)],
        ["取消時刻", reported], ["受信", stamp(active.receivedAt || (fixture ? "21:58:25" : ""))],
        ["音声", fixture ? "停止" : label(reports.audio?.lastDelivery)]] :
        wave ? [["予報区", label(first.name)],["予想到達", stamp(first.arrival)],
                ["情報範囲", partial ? "一部未確認" : "取得済み"]] :
        [["発表",reported], [storm ? "中心気圧" : observed ? "規模" : "地域", label(storm ? first.pressure :
             observed ? first.magnitude : active.area || first.targetName || first.name)],
         ["受信", stamp(active.receivedAt || (fixture ? "21:58:09" : ""))]]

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
                text: training ? "訓練・合成データ　実際の警報ではありません" :
                      cancelled ? "当該速報は取り消されました" :
                      history ? "履歴　現在の警報状況は最新の発表で確認してください" :
                      partial ? "一部未確認　受信状況と最新の発表を確認してください" : pane.headline
            }
        }
        Item {
            id: body
            y: 222; height: parent.height - 383; width: parent.width
            visible: !listMode
            Copy { width: 596; text: cancelled || wave ? "発表状態" : observed ? "観測最大震度" : weather ? "発表種別" : storm ? "対象" : "予想最大震度"; font.pixelSize: 23; color: pane.muted }
            Copy {
                y: 38; height: 184; width: 585; text: pane.value
                font.pixelSize: 144; minimumPixelSize: 42; fontSizeMode: Text.Fit; color: pane.accent
            }
            Copy {
                width: 580; y: 225; height: 80; maximumLineCount: 2; wrapMode: Text.Wrap; font.pixelSize: 24; color: pane.muted
                text: cancelled ? "当該速報は取り消されました" : wave ? label(first.name) + "　予想到達 " + stamp(first.arrival) :
                    storm || weather ? (rows.length ? label(first.description || first.name || first.title) : emptyText) :
                    "震源　" + label(active.hypocenter || first.hypocenter || first.name) +
                    (observed ? "　観測値" : "　予想値")
            }
            Pair { visible: !cancelled; y: body.height * 0.57; width: 298; caption: wave ? "予想最大" : "監視地域"; reading: wave ? label(first.wave) : pane.target }
            Pair { visible: !cancelled; y: body.height * 0.57; x: 300; width: 290; caption: wave ? "観測" : "受信"; reading: wave ? label((first.observations || [])[0]?.wave) : pane.reception }
            Rectangle {
                visible: !cancelled
                width: 602; height: body.height * 0.21; anchors.bottom: parent.bottom
                color: Qt.tint(pane.color, Qt.rgba(accent.r,accent.g,accent.b,0.08))
                Rectangle { width: 5; height: parent.height; color: pane.accent }
                Copy {
                    x: 18; width: parent.width - 36; height: parent.height; text: active.instruction ||
                        (training && !observed && !weather && !storm ? (wave ? "訓練用の津波情報です。予想と観測を区別してください。" :
                         "訓練用の速報です。予想震度は観測震度とは異なります。") : "気象庁・自治体の最新の公式情報を確認してください。")
                    maximumLineCount: 3; wrapMode: Text.Wrap; color: pane.accent; font.pixelSize: 23; font.bold: true
                }
            }
            Canvas {
                id: map
                visible: !cancelled && pane.visible && body.visible
                x: 638; width: body.width - x; height: body.height - 117
                property var areas: pane.rows
                property var selected: pane.active
                property var focusRow: pane.first
                onFocusRowChanged: requestPaint()
                property bool day: pane.light
                onAreasChanged: requestPaint()
                onSelectedChanged: requestPaint()
                onVisibleChanged: if (visible) requestPaint()
                onPaint: {
                    if (!visible) return
                    const c = getContext("2d")
                    c.reset()
                    c.fillStyle = day ? "#dde8e7" : "#242f35"
                    c.fillRect(0,0,width,height)
                    const s = Math.min(width / 26, height / 22)
                    const px = lon => width / 2 + (lon - 136.0) * s * 0.81
                    const py = lat => height / 2 - (lat - 35) * s
                    const severity = {}
                    for (const row of areas) if (row.code && (weather || wave)) severity[Number(row.code)] = row.kindCode || "warning"
                    for (const a of Japan.paths()) {
                        if (a[0] === 2 && (!wave || !severity[a[1]])) continue
                        c.beginPath()
                        c.moveTo(px(a[3]/10000), py(a[2]/10000))
                        for (let i=4;i<a.length;i+=2) c.lineTo(px(a[i+1]/10000),py(a[i]/10000))
                        if (a[0] === 2) {
                            c.strokeStyle = ["51","62"].includes(severity[a[1]]) ? "#ecc344" : "#f76352"
                            c.lineWidth = 5; c.stroke()
                        } else {
                            c.fillStyle = a[0] === 1 ? (day ? "#dde8e7" : "#242f35") :
                                (weather && severity[a[1]] ? pane.accent : (day ? "#94b4b4" : "#52696b"))
                            c.fill()
                        }
                    }
                    if (storm && first.track) {
                        c.beginPath()
                        let started = false
                        for (const point of first.track) {
                            if (!Number.isFinite(point.longitude) || !Number.isFinite(point.latitude)) { started=false; continue }
                            if (started) c.lineTo(px(point.longitude), py(point.latitude))
                            else c.moveTo(px(point.longitude), py(point.latitude))
                            started = true
                        }
                        c.strokeStyle = pane.accent; c.lineWidth = 2; c.stroke()
                    }
                    const lon = selected.longitude ?? first.longitude
                    const lat = selected.latitude ?? first.latitude
                    if (typeof lon === "number" && typeof lat === "number") {
                        c.strokeStyle = pane.accent; c.lineWidth = 3
                        c.beginPath(); c.arc(px(lon),py(lat),10,0,Math.PI*2); c.stroke()
                        c.fillStyle = pane.accent; c.beginPath(); c.arc(px(lon),py(lat),5,0,Math.PI*2); c.fill()
                    }
                }
                Copy { anchors.left: parent.left; anchors.bottom: parent.bottom; anchors.margins: 12; font.pixelSize: 19; text: "気象庁 GIS　簡略地図" }
            }
            Repeater {
                model: pane.detail
                delegate: Pair {
                    required property int index
                    required property var modelData
                    width: cancelled ? 760 : (body.width - 638) / 3
                    x: 638 + (cancelled ? 0 : width * index)
                    y: cancelled ? index * 126 : body.height - 100
                    caption: modelData[0]; reading: modelData[1]
                }
            }
        }
        Item {
            y: 225; width: parent.width; height: parent.height - 395; visible: listMode
            Copy { visible: !rows.length; width: parent.width; text: pane.emptyText }
            Repeater {
                model: pane.rows.slice(page*5, page*5 + 5)
                delegate: Item {
                    required property int index
                    required property var modelData
                    width: parent.width; height: parent.height / 5; y: index * height
                    Rectangle { width: parent.width; height: 1; color: pane.rule }
                    Copy { width: 510; height: parent.height; text: label(modelData.name || modelData.hypocenter || modelData.title) }
                    Copy { x: 535; width: 390; height: parent.height; text: modelData.cancel ? "取消" : label(modelData.kind || modelData.intensity || modelData.maxIntensity); color: pane.accent }
                    Copy { x: 947; width: parent.width - x; height: parent.height; text: historyStamp(modelData.arrival || modelData.reportedAt) + (wave ? "　" + label(modelData.wave) : "") }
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
                        if (active.eventKey && !active.cancelled) choices.push([silent ? "消音中" : "消音", "mute"])
                        if (events.length > 1 && active.eventKey) choices.push(["次の速報", "next"])
                    }
                    if (!listMode && (weather || storm || observed) && rows.length > 1) choices.push(["次の発表", "report"])
                    if (!listMode && wave && rows.length > 1) choices.push(["次の予報区", "report"])
                    if (listMode && rows.length > 5) choices.push(["次のページ", "page"])
                    if (history && payload.nextCursor && !fixture && (page + 1) * 5 >= rows.length)
                        choices.push([source.paginationStatus === "loading" ? "読込中" :
                                      source.paginationStatus === "unavailable" ? "再取得" : "続きの履歴を取得", "more"])
                    if (wave && !listMode) choices.push(["予報区", "tsunami-areas"],["履歴", "tsunami-history"])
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
                    text: modelData[0]; enabled: !(modelData[1] === "mute" && silent) &&
                        !(modelData[1] === "more" && source.paginationStatus === "loading")
                    background: Rectangle {
                        color: parent.activeFocus || parent.down ? Qt.tint(pane.color, "#307f9999") : "transparent"
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: parent.activeFocus ? 3 : 1; color: parent.activeFocus ? pane.gold : pane.rule }
                    }
                    contentItem: Copy { text: parent.text; font.pixelSize: 22; color: parent.activeFocus ? pane.gold : pane.ink; horizontalAlignment: Text.AlignHCenter }
                    onClicked: {
                        const to = modelData[1]
                        if (to === "mute") {
                            if (fixture) demoMuted = true
                            else pane.muteRequested(String(active.eventKey || ""))
                        } else if (to === "close") pane.closeRequested()
                        else if (to === "next") { eventIndex = (eventIndex + 1) % Math.max(1, events.length); pane.nextRequested() }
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
               text: "気象庁 / DMDATA.JP　" + (training ? "合成・訓練表示" : "公式発表を確認") + "　" + pane.reception }
    }
}
