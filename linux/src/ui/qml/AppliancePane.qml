import QtQuick
import QtQuick.Controls
import "ScenePresentation.js" as Presentation

Item {
    id: pane
    required property var colors
    required property color accent
    required property string family
    required property string caseId
    required property var route
    required property var routes
    required property var snapshot
    required property bool connected
    required property var geography
    required property real resolution
    property bool selected: true
    property real noticeWidth: 0
    signal opened(string target)
    signal sourceSelected(string target)
    signal back()

    property string primaryDetail: ""
    property int selection: -1
    property string infraEventId: ""
    function openInfraEvent(id) {
        if (!id) return
        infraEventId = id
        pane.sourceSelected("infra-event:" + id)
        pane.opened("infra-event-detail")
    }
    onCaseIdChanged: {
        if (caseId !== "news-long" && caseId !== "news-long-last") selection = -1
        if (caseId.startsWith("infra-aws-detail")) sourceSelected("infra-regions")
    }
    readonly property var view: Presentation.present(family, caseId, snapshot, selection)
    readonly property var markers: view.map.map((item, index) => ({
        longitude: item.longitude, latitude: item.latitude, category: item.category || "", code: item.code || "", sourceIndex: index
    })).filter(item => typeof item.longitude === "number" && typeof item.latitude === "number"
        && Number.isFinite(item.longitude) && Number.isFinite(item.latitude)
        && item.longitude >= -180 && item.longitude <= 180 && item.latitude >= -85 && item.latitude <= 85)
    readonly property var earthTotal: view.info.length && view.info[0].name === "公開事象" ? view.info[0] : null
    readonly property int earthUnlocatedCount: Math.max(0, view.map.length - markers.length)
    readonly property string earthLocationNote: caseId === "earth" && earthUnlocatedCount > 0
        ? "位置情報未取得 " + earthUnlocatedCount + " 件は地図に表示しません" : ""
    readonly property int marketIndex: selection < 0 ? 0 : Math.min(selection, view.rows.length - 1)
    readonly property var marketComparisons: family !== "markets" ? [] :
        view.rows.filter((item, index) => index !== marketIndex)
    function countParts(value) {
        const match = /^([+-]?[0-9]+(?:\.[0-9]+)?)\s+(.+)$/.exec(String(value || ""))
        return match ? {number: match[1], unit: match[2]} : {number: String(value || "—"), unit: ""}
    }
    function categoryGlyph(category) {
        category = ({"火災": "wildfires", "火山": "volcanoes", "暴風雨": "severeStorms", "洪水": "floods"})[category] || category
        return ({wildfires: "○", volcanoes: "△", severeStorms: "◇", floods: "□"})[category] || "○"
    }
    readonly property string retryLabel: {
        const retry = (snapshot[family] || {}).retryAt
        return retry && Date.parse(retry) > Date.now() ? sceneState.localLabel(retry) : ""
    }
    readonly property string emptyTitle: {
        if (view.emptyTitle) return view.emptyTitle
        if (view.content === "satellite" && !view.image) {
            if (["expired", "stale"].includes(view.status)) return "衛星画像の有効期限切れ"
            return waiting || view.status === "pending" || view.status === "loading" ? "衛星画像の更新待ち" : "衛星画像を取得できません"
        }
        if (!connected && !view.hasPayload) return "Core に接続できません"
        if (view.status === "expired" && !view.hasPayload) return "データの有効期限が切れました"
        if (view.hasPayload && view.status === "ok") {
            if (view.content === "reading" && !view.items.length) return "現在、記事はありません"
            if (caseId === "fuel-prices-detail-2" && !view.rows.length && view.main === "—") return "都道府県別の比較データは未取得です"
            if (caseId === "cost-of-living-detail-2" && !view.rows.length && !view.points.length) return "小売価格の履歴は未取得です"
        }
        if (view.hasPayload || view.content === "astronomy") return ""
        if (view.status !== "unavailable") return ""
        switch (view.reasonCode) {
        case "refresh_pending": return "次の更新を待っています"
        case "rate_limited": return pane.family === "traffic" ? "道路交通の更新待ち" : "次の取得を待っています"
        case "upstream_unavailable": return family === "markets" ? "マーケットの配信元に接続できません" : "配信元に接続できません"
        case "authentication": return "認証を確認してください"
        case "article_expired": return "記事の有効期限が切れました"
        default:
            if (pane.family === "markets") return "マーケットの配信を確認できません"
            if (pane.family === "outdoor-conditions") return "外出環境の予報を取得できません"
            if (pane.family === "news") return "ニュースを取得できません"
            if (pane.family === "infra") return "障害の詳細を取得できません"
            if (pane.family === "air-quality") return "大気質のデータを取得できません"
            return "データを取得できません"
        }
    }
    readonly property string freshness: {
        if (emptyTitle) return ""
        if (!connected) return "Core に接続できません · 最後に確認した情報"
        if (view.reasonCode === "refresh_pending") return "次の更新を待っています"
        if (view.reasonCode === "rate_limited") return "更新待ち · 前回のデータを表示中"
        switch (view.status) {
        case "ok": case "ready": case "fresh": return ""
        case "stale": case "expired": return "期限切れ · 最後に確認した情報"
        case "partial": return "一部の情報を取得できません"
        case "collecting": return "蓄積中"
        case "loading": return "取得中"
        case "disabled": return "このデータソースは無効です"
        default: return "情報を確認できません"
        }
    }

    readonly property var t: colors.observatory
    readonly property bool atlas: ["map", "satellite", "aurora", "astronomy"].includes(view.content)
        || ["infra-world", "internet-health"].includes(family)
    readonly property var article: view.article || ({})
    readonly property string subtitle: {
        if (view.content === "reading")
            return [article.publisher, article.publishedAt ? sceneState.datedLabel(article.publishedAt) : ""].filter(Boolean).join("  ·  ")
        if (view.content === "astronomy") return "月齢と日の出・日の入り"
        if (family === "day-night") return sceneState.synchronized
            ? sceneState.date + "  ·  " + view.note : "時刻未同期  ·  昼夜境界は表示できません"
        if (family === "indoor") return "室内センサー  ·  観測履歴"
        if (caseId === "earth") return view.note || earthLocationNote
        if (atlas && view.content !== "satellite") return view.note
        if (view.content === "monitor" && !view.label) return view.note
        return ""
    }
    readonly property string cursor: caseId.startsWith("infra-event-detail") ?
        ((snapshot["infra-event"] || {}).payload || {}).nextCursor || "" : ""
    readonly property bool waiting: !view.hasPayload && ["loading","collecting"].includes(view.status)

    ObservatoryText {
        t: pane.t; x: 72; y: 58; width: 950; size: 40
        text: pane.route.title || ""
    }
    ObservatoryText {
        t: pane.t; x: 72; y: 111; width: 950; size: 27
        text: pane.subtitle; color: pane.t.muted
    }
    ObservatoryText {
        t: pane.t; x: 1068; y: 62; width: 460; size: 28
        text: sceneState.synchronized ? sceneState.time + "  " + sceneState.zone : "時刻未同期"
        color: sceneState.synchronized ? pane.t.muted : pane.t.warn
        numeric: sceneState.synchronized; align: Text.AlignRight
    }
    ObservatoryText {
        t: pane.t; x: 1034; y: 111; width: 494; size: 27
        text: pane.waiting ? "" : pane.freshness
        color: pane.t.warn; align: Text.AlignRight
    }
    Loader {
        anchors.fill: parent
        // Wait until both the route and its feed have changed before creating a new body.
        function syncInstrument() { sourceComponent = requestedInstrument }
        onRequestedInstrumentChanged: Qt.callLater(syncInstrument)
        Component.onCompleted: syncInstrument()
        readonly property Component requestedInstrument: {
            if (!pane.selected) return null
            if (pane.emptyTitle || pane.waiting) return emptyState
            if (pane.atlas) return atlasBody
            if (pane.view.content === "reading") return articleBody
            if (pane.view.content === "metric" || pane.view.label) return metricBody
            return monitorBody
        }
    }
    Component { id: atlasBody; Item { ObservatoryAtlas { host: pane } } }
    Component { id: metricBody; ObservatoryMetric { host: pane } }
    Component { id: monitorBody; ObservatoryMonitor { host: pane } }
    Component {
        id: emptyState
        Item {
            Rectangle {
                x: 750; y: 238; width: 100; height: 100; radius: 50
                color: "transparent"; border.width: 3; border.color: pane.t.accent
                Rectangle { anchors.centerIn: parent; width: 34; height: 3; color: pane.t.accent }
                Rectangle {
                    visible: pane.waiting; x: 49; y: 24; width: 3; height: 27; color: pane.t.accent
                }
            }
            ObservatoryText {
                t: pane.t; x: 72; y: 405; width: 1456; size: 69; align: Text.AlignHCenter
                text: pane.emptyTitle || (pane.family === "infra" ? "障害の詳細を取得中" : "取得中")
            }
            ObservatoryText {
                t: pane.t; x: 72; y: 535; width: 1456; size: 31
                align: Text.AlignHCenter; color: pane.t.muted
                text: {
                    if (!pane.connected) return "接続の復旧を待っています"
                    if (pane.view.emptyTitle) return "配信元から監視対象の一覧が届いていません"
                    if (pane.view.content === "satellite") return "新しい観測画像を受信するまで表示を保留します"
                    if (pane.family === "news" && pane.view.status === "ok") return "新着記事の配信を待っています"
                    if (pane.family === "fuel-prices") return "同じ調査週の比較値が届くまで、燃料価格の推移をご覧ください"
                    if (pane.family === "cost-of-living") return "品目ごとの価格は「生活物価 品目」で確認できます"
                    if (pane.view.reasonCode === "authentication") return "設定の「稼働診断」で接続状態を確認できます"
                    if (pane.view.reasonCode === "article_expired") return "ニュース一覧に戻ってください"
                    if (pane.family === "markets" && pane.view.reasonCode === "upstream_unavailable")
                        return "配信サーバーのマーケット連携設定を確認してください" + (pane.retryLabel ? "  ·  再試行 " + pane.retryLabel : "")
                    if (pane.retryLabel) return pane.retryLabel + " 以降にこの画面で自動更新します"
                    if (pane.view.reasonCode === "rate_limited" || pane.view.reasonCode === "refresh_pending")
                        return "取得可能な時刻になったら、この画面の表示中に自動で更新します"
                    if (pane.family === "markets") return "配信元の接続状況とマーケット連携の設定を確認してください"
                    if (pane.family === "outdoor-conditions") return "天気と同じ地域の予報を使います。次の更新をお待ちください"
                    return "次の取得までお待ちください"
                }
            }
            ObservatoryText {
                t: pane.t; x: 72; y: 712; width: 1456; size: 30
                align: Text.AlignHCenter; color: pane.t.accent
                text: pane.route.back && (pane.family === "fuel-prices" || pane.family === "cost-of-living")
                    ? "戻る  ·  Esc     /     関連画面  ·  …" : "設定  ·  S    /    稼働診断    /    受信と通信"
            }
        }
    }
    component Link: Button {
        height: 60
        width: implicitContentWidth + 44
        activeFocusOnTab: true
        contentItem: Text {
            text: parent.text; font.pixelSize: 26; textFormat: Text.PlainText
            verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignHCenter
            color: parent.enabled ? pane.t.accent : pane.t.faint
        }
        background: Rectangle {
            color: parent.hovered || parent.activeFocus ? pane.t.soft : "transparent"
            border.width: parent.activeFocus ? 2 : 0; border.color: pane.t.accent
        }
    }
    Component {
        id: articleBody
        Item {
            ObservatoryText {
                t: pane.t; x: 72; y: 161; width: 1456; size: 32; color: pane.t.accent
                visible: scroll.contentY > headline.height + 22
                text: visible ? pane.article.title || "" : ""
            }
            Flickable {
                id: scroll
                x: 72; y: 211; width: 1456; height: 612; clip: true
                // Keep a complete line at the top when returning to the last part.
                readonly property int lineStep: 61
                readonly property real lastOffset: body.y + Math.max(0, body.lineCount - Math.floor(height / lineStep)) * lineStep
                readonly property bool showEnd: pane.caseId === "news-long-last" && body.y + body.height > height
                readonly property string articleKey: [pane.article.id, pane.article.revision, pane.article.part, pane.caseId].join("/")
                contentWidth: width
                contentHeight: Math.max(body.y + body.height + 10, showEnd ? lastOffset + height : 0)
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}
                function resetPosition() {
                    contentY = showEnd ? lastOffset : 0
                }
                Component.onCompleted: Qt.callLater(resetPosition)
                onArticleKeyChanged: Qt.callLater(resetPosition)
                Text {
                    id: headline; width: scroll.width - 30
                    text: pane.article.title || (pane.view.status === "ok" ? "記事はありません" : "記事を取得できません")
                    color: pane.t.ink; font.pixelSize: 72; wrapMode: Text.Wrap; textFormat: Text.PlainText
                }
                Rectangle {
                    id: rule; width: 1456; height: 1; color: pane.t.rule
                    y: Math.max(182, headline.height + 22)
                }
                Text {
                    id: body; x: 5; y: rule.y + 38; width: scroll.width - 45
                    text: pane.article.summary || ""; color: pane.t.muted
                    font.pixelSize: 39; lineHeight: scroll.lineStep; lineHeightMode: Text.FixedHeight
                    wrapMode: Text.Wrap; textFormat: Text.PlainText
                }
            }
            Row {
                anchors.right: parent.right; anchors.rightMargin: 72; y: 847; spacing: 10
                Link { text: "前の記事"; visible: pane.selection > 0; onClicked: --pane.selection }
                Link {
                    text: "次の記事"; visible: (pane.view.items || []).length > Math.max(0, pane.selection) + 1
                    onClicked: pane.selection = Math.max(0, pane.selection) + 1
                }
                ObservatoryText {
                    t: pane.t; y: 30; pin: "center"; size: 27; color: pane.t.muted
                    text: pane.article.parts > 1 ? (pane.article.part + 1) + " / " + pane.article.parts : ""
                }
                Link { text: "前のページ"; visible: !!pane.view.previousPage; onClicked: pane.sourceSelected(pane.view.previousPage) }
                Link { text: "次のページ"; visible: !!pane.view.nextPage; onClicked: pane.sourceSelected(pane.view.nextPage) }
            }
        }
    }
    // Share the footer with the advisory without moving the instrument or
    // allowing source and observation times to paint over the navigation.
    Text {
        x: 72 + pane.noticeWidth; y: 911; height: 58
        width: (pane.cursor ? 990 : pane.route.back ? 1190 : 1368) - pane.noticeWidth
        font.family: "Noto Sans CJK JP"
        textFormat: Text.PlainText
        font.pixelSize: 22; minimumPixelSize: 16; fontSizeMode: Text.Fit
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
        color: pane.t.faint
        text: [pane.view.source, pane.view.observed ? "観測 " + sceneState.localLabel(pane.view.observed) : "",
               pane.view.fetched ? "取得 " + sceneState.localLabel(pane.view.fetched) : ""].filter(Boolean).join("  ·  ")
    }
    Link {
        x: 1080; y: 908; visible: !!pane.cursor; text: "次の履歴"
        onClicked: pane.sourceSelected("infra-event:" + pane.infraEventId + "~" + pane.cursor)
    }
    Link {
        x: 1448 - width; y: 908; visible: !!pane.route.back
        text: "戻る   Esc"; onClicked: pane.back()
    }
}
