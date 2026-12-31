import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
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
    signal opened(string target)
    signal sourceSelected(string target)
    signal next()

    property int selection: -1
    property string infraEventId: ""
    function openInfraEvent(id) {
        if (!id) return
        infraEventId = id
        pane.sourceSelected("infra-event:" + id)
        pane.opened("infra-event-detail")
    }
    onCaseIdChanged: {
        selection = -1
        if (caseId.startsWith("infra-aws-detail")) sourceSelected("infra-regions")
    }
    readonly property var view: Presentation.present(family, caseId, snapshot, selection)
    readonly property var markers: view.map.map((item, index) => ({
        longitude: item.longitude, latitude: item.latitude, sourceIndex: index
    })).filter(item => typeof item.longitude === "number" && typeof item.latitude === "number"
        && Number.isFinite(item.longitude) && Number.isFinite(item.latitude)
        && item.longitude >= -180 && item.longitude <= 180 && item.latitude >= -85 && item.latitude <= 85)
    readonly property string emptyTitle: {
        if (view.emptyTitle) return view.emptyTitle
        if (view.hasPayload || view.content === "astronomy" || view.content === "satellite") return ""
        if (!connected) return "Core に接続できません"
        if (view.status === "expired") return "データの有効期限が切れました"
        if (view.status !== "unavailable") return ""
        switch (view.reasonCode) {
        case "refresh_pending": return "次の更新を待っています"
        case "rate_limited": return "取得回数の上限に達しました"
        case "authentication": return "認証を確認してください"
        case "article_expired": return "記事の有効期限が切れました"
        default: return "データを取得できません"
        }
    }
    readonly property string freshness: {
        if (emptyTitle) return ""
        if (!connected) return "Core に接続できません · 最後に確認した情報"
        if (view.reasonCode === "refresh_pending") return "次の更新を待っています"
        if (view.reasonCode === "rate_limited") return "取得回数の上限に達しました · 再試行を待っています"
        switch (view.status) {
        case "ok": case "ready": case "fresh": return ""
        case "stale": case "expired": return "期限切れ · 最後に確認した情報"
        case "partial": return "一部の情報を取得できません"
        case "collecting": case "loading": return "取得中"
        case "disabled": return "このデータソースは無効です"
        default: return "情報を確認できません"
        }
    }

    component Phrase: Text {
        font.family: "Manrope"
        font.pixelSize: 20
        color: pane.colors.ink
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }
    component Hairline: Rectangle {
        Layout.fillWidth: true
        height: 1
        color: pane.colors.rule
    }
    component Link: Button {
        id: link
        padding: 9
        activeFocusOnTab: true
        contentItem: Phrase {
            text: link.text
            color: link.enabled ? pane.colors.ink : pane.colors.muted
            font.pixelSize: 18
            horizontalAlignment: Text.AlignHCenter
        }
        background: Rectangle {
            color: link.down ? pane.colors.surface : "transparent"
            border.width: link.activeFocus ? 2 : 0
            border.color: pane.accent
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: pane.colors.rule }
        }
    }
    component EvidenceLine: ItemDelegate {
        id: row
        required property var rowData
        width: ListView.view.width
        height: 62
        contentItem: RowLayout {
            spacing: 22
            Phrase { Layout.preferredWidth: 425; text: row.rowData.name; maximumLineCount: 1; elide: Text.ElideRight }
            Phrase { Layout.fillWidth: true; text: row.rowData.detail; color: pane.colors.muted; maximumLineCount: 1; elide: Text.ElideRight }
            Phrase {
                Layout.preferredWidth: 220
                text: row.rowData.value
                color: row.rowData.tone === "alert" ? pane.colors.alert :
                       row.rowData.tone === "warning" ? pane.colors.gold : pane.colors.ink
                horizontalAlignment: Text.AlignRight
                maximumLineCount: 1
                elide: Text.ElideRight
            }
        }
        background: Rectangle {
            color: row.hovered || row.activeFocus ? pane.colors.surface : "transparent"
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: pane.colors.rule }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 18

        Loader {
            Layout.fillWidth: true
            Layout.fillHeight: true
            sourceComponent: {
                if (pane.emptyTitle) return emptyState
                switch (pane.view.content) {
                case "map": return atlas
                case "satellite": return satellite
                case "aurora": return auroraAtlas
                case "metric": return instrument
                case "reading": return reading
                case "astronomy": return observatory
                default: return monitor
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: !pane.emptyTitle && pane.view.info.length > 0
            spacing: 14
            Repeater {
                model: pane.view.info
                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Hairline {}
                    Phrase { Layout.fillWidth: true; text: modelData.name; color: pane.colors.muted; font.pixelSize: 17 }
                    Phrase {
                        Layout.fillWidth: true
                        text: modelData.value
                        font.pixelSize: 32
                        maximumLineCount: 1
                        elide: Text.ElideRight
                    }
                    Phrase {
                        Layout.fillWidth: true
                        text: modelData.detail
                        visible: text.length > 0
                        color: pane.colors.muted
                        font.pixelSize: 16
                        maximumLineCount: 1
                        elide: Text.ElideRight
                    }
                }
            }
        }

        Phrase { Layout.fillWidth: true; visible: pane.freshness.length > 0; text: pane.freshness; color: pane.colors.gold }
        Hairline {}
        RowLayout {
            Layout.fillWidth: true
            Phrase {
                Layout.fillWidth: true
                color: pane.colors.muted
                font.pixelSize: 16
                text: [pane.view.source, pane.view.observed ? "観測 " + sceneState.localLabel(pane.view.observed) : "",
                       pane.view.fetched ? "取得 " + sceneState.localLabel(pane.view.fetched) : ""].filter(Boolean).join("  ·  ")
            }
            Link {
                text: "次のページ"
                visible: pane.caseId.startsWith("infra-event-detail") && !!((pane.snapshot["infra-event"] || {}).payload || {}).nextCursor
                onClicked: pane.sourceSelected("infra-event:" + pane.infraEventId + "~" + (pane.snapshot["infra-event"].payload.nextCursor))
            }
            Flickable {
                Layout.preferredWidth: Math.min(1020, actions.width)
                Layout.preferredHeight: actions.height
                contentWidth: actions.width
                contentHeight: actions.height
                flickableDirection: Flickable.HorizontalFlick
                clip: true
                Row {
                    id: actions
                    spacing: 8
                    Repeater {
                        model: (pane.route.targets || []).filter((target, i, targets) =>
                            target !== pane.caseId && pane.routes[target] && targets.indexOf(target) === i)
                        Link {
                            required property string modelData
                            text: Presentation.linkTitle(modelData, pane.routes[modelData].title)
                            onClicked: pane.opened(modelData)
                        }
                    }
                    Link { text: "次のシーン"; onClicked: pane.next() }
                }
            }
        }
    }

    Component {
        id: atlas
        Item {
            LandMap {
                anchors.fill: parent
                visible: !pane.view.image
                geography: pane.geography
                markers: pane.markers
                colors: pane.colors
                accent: pane.accent
                selectedIndex: pane.selection
                utc: pane.family === "day-night" ? sceneState.utc : ""
                onPointSelected: point => pane.selection = point
            }
            Image {
                anchors.fill: parent
                source: pane.view.image || ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true
                visible: !!pane.view.image
            }
            Phrase {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 12
                text: pane.view.note
                color: pane.colors.muted
            }
        }
    }

    Component {
        id: satellite
        Item {
            Image {
                id: satelliteImage
                anchors.fill: parent
                source: pane.view.image || ""
                fillMode: Image.PreserveAspectFit
                asynchronous: true
            }
            Phrase {
                anchors.centerIn: parent
                visible: satelliteImage.status !== Image.Ready
                text: ({
                    expired:"衛星画像の有効期限が切れました", loading:"衛星画像を取得中",
                    stale:"最後の衛星画像を取得できません"
                })[pane.view.status] || "衛星画像を取得できません"
                color: pane.colors.muted
            }
        }
    }

    Component {
        id: auroraAtlas
        Item {
            Canvas {
                id: polar
                anchors.centerIn: parent
                width: Math.min(parent.width, parent.height)
                height: width
                property var grid: pane.view.grid
                property bool south: pane.view.south
                property color accent: pane.accent
                property color rule: pane.colors.rule
                onGridChanged: requestPaint()
                onSouthChanged: requestPaint()
                onAccentChanged: requestPaint()
                onRuleChanged: requestPaint()
                onWidthChanged: requestPaint()
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.reset()
                    const center = width / 2
                    ctx.strokeStyle = rule
                    for (let band = 1; band <= 4; ++band) {
                        ctx.beginPath(); ctx.arc(center, center, center * band / 4, 0, Math.PI * 2); ctx.stroke()
                    }
                    if (!grid || !grid.rows || !grid.columns || !grid.values) return
                    const latStep = (grid.north - grid.south) / grid.rows
                    const lonStep = (grid.east - grid.west) / grid.columns
                    for (let row = 0; row < grid.rows; ++row) {
                        const latitude = grid.north - row * latStep
                        if ((!south && latitude <= 0) || (south && latitude >= 0)) continue
                        const outer = center * (90 - Math.max(0, Math.abs(latitude) - latStep)) / 90
                        const inner = center * (90 - Math.min(90, Math.abs(latitude) + latStep)) / 90
                        for (let column = 0; column < grid.columns; ++column) {
                            const probability = grid.values[row * grid.columns + column]
                            if (typeof probability !== "number" || probability <= 0) continue
                            const begin = (grid.west + column * lonStep) * Math.PI / 180
                            const end = begin + lonStep * Math.PI / 180
                            ctx.fillStyle = Qt.rgba(accent.r, accent.g, accent.b, probability / 100)
                            ctx.beginPath()
                            ctx.arc(center, center, outer, begin, end, false)
                            ctx.arc(center, center, inner, end, begin, true)
                            ctx.closePath()
                            ctx.fill()
                        }
                    }
                }
            }
            Phrase {
                anchors.left: parent.left
                anchors.top: parent.top
                text: (pane.view.south ? "南半球" : "北半球") + " · オーロラ予測"
                color: pane.colors.muted
            }
        }
    }

    Component {
        id: emptyState
        ColumnLayout {
            spacing: 20
            Item { Layout.fillHeight: true }
            Phrase {
                Layout.fillWidth: true
                text: pane.emptyTitle
                font.pixelSize: 52
                color: pane.colors.ink
            }
            Phrase {
                Layout.fillWidth: true
                font.pixelSize: 25
                color: pane.colors.muted
                text: {
                    if (!pane.connected) return "接続の復旧を待っています"
                    if (pane.view.emptyTitle) return "配信元から監視対象の一覧が届いていません"
                    if (pane.view.reasonCode === "authentication") return "設定の「稼働診断」で接続状態を確認できます"
                    if (pane.view.reasonCode === "article_expired") return "ニュース一覧に戻ってください"
                    if (pane.view.reasonCode === "rate_limited" || pane.view.reasonCode === "refresh_pending")
                        return "取得可能な時刻になったら、この画面の表示中に自動で更新します"
                    return "次の取得までお待ちください"
                }
            }
            Item { Layout.fillHeight: true }
        }
    }

    Component {
        id: instrument
        ColumnLayout {
            spacing: 16
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 36
                ColumnLayout {
                    Layout.fillHeight: true
                    Layout.preferredWidth: 450
                    Layout.maximumWidth: 470
                    Layout.alignment: Qt.AlignTop
                    spacing: 18
                    Phrase { Layout.fillWidth: true; text: pane.view.label; color: pane.colors.muted; font.pixelSize: 24 }
                    Phrase {
                        Layout.fillWidth: true
                        text: pane.view.main
                        font.pixelSize: 118
                        minimumPixelSize: 50
                        fontSizeMode: Text.HorizontalFit
                        wrapMode: Text.NoWrap
                        color: pane.accent
                    }
                    Phrase { Layout.fillWidth: true; text: pane.view.note; color: pane.colors.muted }
                    Item { Layout.fillHeight: true }
                }
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Phrase { Layout.fillWidth: true; text: pane.view.title; visible: text.length > 0; font.bold: true; font.pixelSize: 23 }
                    TimeSeries {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: pane.view.points.length > 0
                        points: pane.view.points
                        ink: pane.colors.muted
                        rule: pane.colors.rule
                        accent: pane.accent
                        logarithmic: pane.view.log
                        gapMs: pane.view.gap
                        unit: pane.view.unit
                    }
                }
            }
            ListView {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(250, pane.view.rows.length * 62)
                visible: pane.view.rows.length > 0
                clip: true
                model: pane.view.rows
                delegate: EvidenceLine {
                    required property var modelData
                    required property int index
                    rowData: modelData
                    onClicked: {
                        pane.selection = index
                        if (pane.family === "markets" && modelData.ticker) pane.sourceSelected("market-favorite:" + modelData.ticker)
                    }
                }
            }
        }
    }

    Component {
        id: reading
        ColumnLayout {
            spacing: 15
            readonly property var article: pane.view.article || ({})
            Phrase {
                Layout.fillWidth: true
                text: parent.article.title || (pane.view.status === "ok" ? "記事はありません" : "記事を取得できません")
                font.family: "Noto Serif CJK JP"
                font.pixelSize: 62
                maximumLineCount: 3
                elide: Text.ElideRight
            }
            Phrase {
                Layout.fillWidth: true
                text: [parent.article.publisher, parent.article.publishedAt ?
                    sceneState.localLabel(parent.article.publishedAt) : ""].filter(Boolean).join(" · ")
                color: pane.colors.muted
            }
            Hairline {}
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: availableWidth
                Phrase {
                    width: Math.min(parent.width, 1280)
                    text: (pane.view.article || {}).summary || ""
                    font.pixelSize: 31
                }
            }
            RowLayout {
                Link {
                    text: "前の記事"
                    enabled: pane.selection > 0
                    onClicked: --pane.selection
                }
                Link {
                    text: "次の記事"
                    enabled: pane.view.items.length > Math.max(0, pane.selection) + 1
                    onClicked: pane.selection = Math.max(0, pane.selection) + 1
                }
                Link {
                    text: "前のページ"
                    enabled: !!pane.view.previousPage
                    onClicked: pane.sourceSelected(pane.view.previousPage)
                }
                Link {
                    text: "次のページ"
                    enabled: !!pane.view.nextPage
                    onClicked: pane.sourceSelected(pane.view.nextPage)
                }
            }
        }
    }

    Component {
        id: observatory
        RowLayout {
            id: astronomy
            spacing: Math.min(54, width * 0.045)

            readonly property real lunation: 29.530588853
            readonly property var age: pane.view.moonAge
            readonly property bool ageAvailable: typeof age === "number" && Number.isFinite(age)
                                                 && age >= 0 && age <= lunation
            readonly property string phaseName: {
                if (!ageAvailable) return ""
                if (age < 0.5 || age >= lunation - 0.5) return "新月"
                if (age < 2) return "満ち始め"
                if (age < 4) return "三日月"
                if (age < lunation / 4 - 0.5) return "上弦前"
                if (age < lunation / 4 + 0.5) return "上弦"
                if (age < lunation / 2 - 0.5) return "上弦過ぎ"
                if (age < lunation / 2 + 0.5) return "満月"
                if (age < lunation * 3 / 4 - 0.5) return "下弦前"
                if (age < lunation * 3 / 4 + 0.5) return "下弦"
                return "下弦過ぎ"
            }
            readonly property string sunrise: timeLabel(pane.view.sunrise)
            readonly property string sunset: timeLabel(pane.view.sunset)
            readonly property int daylightMinutes: {
                if (sunrise === "—" || sunset === "—") return -1
                const duration = Date.parse(pane.view.sunset) - Date.parse(pane.view.sunrise)
                return duration > 0 && duration <= 86400000 ? Math.round(duration / 60000) : -1
            }
            readonly property real scale: Math.min(1, Math.max(0.58, width / 1300), Math.max(0.5, height / 545))

            function timeLabel(timestamp) {
                return typeof timestamp === "string" ? sceneState.localLabel(timestamp) : "—"
            }

            Item {
                id: moonArea
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 1

                ColumnLayout {
                    width: parent.width
                    anchors.centerIn: parent
                    spacing: 12
                    Image {
                        id: moon
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredWidth: Math.max(0, Math.min(moonArea.width,
                            moonArea.height - illustration.implicitHeight - 12) * 0.95)
                        Layout.preferredHeight: Layout.preferredWidth
                        sourceSize.width: 640
                        sourceSize.height: 640
                        fillMode: Image.PreserveAspectFit
                        asynchronous: !freezeRotation
                        source: astronomy.ageAvailable ? "image://lunar/" + astronomy.age : ""
                        visible: astronomy.ageAvailable && status !== Image.Error
                    }
                    Phrase {
                        id: illustration
                        Layout.fillWidth: true
                        font.pixelSize: 17
                        color: pane.colors.muted
                        horizontalAlignment: Text.AlignHCenter
                        text: !astronomy.ageAvailable ? "月齢を取得できません" :
                              moon.status === Image.Error ? "月相を描画できません" :
                              "月相の計算イメージ · 地形は模式図"
                    }
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.preferredWidth: 1
                Layout.alignment: Qt.AlignVCenter
                spacing: 9 * astronomy.scale

                Phrase {
                    Layout.fillWidth: true
                    text: "月齢"
                    color: pane.colors.muted
                    font.pixelSize: Math.round(26 * astronomy.scale)
                }
                RowLayout {
                    spacing: 12
                    Phrase {
                        Layout.alignment: Qt.AlignBaseline
                        text: astronomy.ageAvailable ? astronomy.age.toFixed(1) : "—"
                        font.pixelSize: Math.round(132 * astronomy.scale)
                        font.bold: true
                    }
                    Phrase {
                        Layout.alignment: Qt.AlignBaseline
                        text: "日"
                        visible: astronomy.ageAvailable
                        color: pane.colors.muted
                        font.pixelSize: Math.round(36 * astronomy.scale)
                    }
                }
                Phrase {
                    Layout.fillWidth: true
                    visible: astronomy.ageAvailable
                    text: astronomy.phaseName
                    font.pixelSize: Math.round(34 * astronomy.scale)
                    font.bold: true
                }

                RowLayout {
                    Layout.topMargin: 25 * astronomy.scale
                    Layout.fillWidth: true
                    spacing: 18
                    Repeater {
                        model: [
                            { title: "日の出", time: astronomy.sunrise },
                            { title: "日の入り", time: astronomy.sunset }
                        ]
                        delegate: ColumnLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            Phrase {
                                Layout.fillWidth: true
                                text: modelData.title
                                color: pane.colors.muted
                                font.pixelSize: Math.round(23 * astronomy.scale)
                            }
                            Phrase {
                                Layout.fillWidth: true
                                text: modelData.time
                                font.pixelSize: Math.round(48 * astronomy.scale)
                                minimumPixelSize: 14
                                fontSizeMode: Text.HorizontalFit
                                wrapMode: Text.NoWrap
                            }
                        }
                    }
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.topMargin: 12 * astronomy.scale
                    Layout.preferredHeight: Math.max(6, 14 * astronomy.scale)
                    color: pane.colors.rule
                    radius: height / 2
                    visible: astronomy.daylightMinutes >= 0
                    Rectangle {
                        width: parent.width * Math.max(0, astronomy.daylightMinutes) / 1440
                        height: parent.height
                        radius: height / 2
                        color: pane.colors.gold
                    }
                }
                Phrase {
                    Layout.fillWidth: true
                    text: astronomy.daylightMinutes < 0 ? "昼の長さ  —" :
                        "昼の長さ  " + Math.floor(astronomy.daylightMinutes / 60) + "時間"
                        + astronomy.daylightMinutes % 60 + "分"
                    color: pane.colors.muted
                    font.pixelSize: Math.round(25 * astronomy.scale)
                }
            }
        }
    }

    Component {
        id: monitor
        ColumnLayout {
            spacing: 22
            RowLayout {
                id: overviewBand
                readonly property var facts: pane.view.overview || ({})
                Layout.fillWidth: true
                Layout.topMargin: 15
                Layout.bottomMargin: 26
                visible: !!pane.view.overview
                spacing: 34
                ColumnLayout {
                    Layout.preferredWidth: 450
                    Layout.maximumWidth: 510
                    spacing: 3
                    Phrase {
                        Layout.fillWidth: true
                        text: overviewBand.facts.label || ""
                        font.pixelSize: 25
                    }
                    RowLayout {
                        Layout.alignment: Qt.AlignLeft
                        spacing: 10
                        Phrase {
                            text: overviewBand.facts.count || ""
                            color: pane.accent
                            font.pixelSize: 116
                        }
                        Phrase {
                            Layout.alignment: Qt.AlignBottom
                            Layout.bottomMargin: 19
                            text: overviewBand.facts.unit || ""
                            color: pane.colors.muted
                            font.pixelSize: 28
                        }
                    }
                    Phrase {
                        Layout.fillWidth: true
                        text: overviewBand.facts.scope || ""
                        color: pane.colors.muted
                        font.pixelSize: 18
                        visible: text.length > 0
                    }
                }
                Repeater {
                    model: overviewBand.facts.metrics || []
                    delegate: ColumnLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1
                        Layout.alignment: Qt.AlignVCenter
                        spacing: 8
                        Hairline {}
                        Phrase {
                            Layout.fillWidth: true
                            text: modelData.name
                            color: pane.colors.muted
                            font.pixelSize: 23
                        }
                        Phrase {
                            Layout.fillWidth: true
                            text: modelData.value
                            font.pixelSize: 42
                        }
                    }
                }
            }
            Hairline { visible: !!pane.view.overview }
            Phrase { Layout.fillWidth: true; text: pane.view.note; visible: text.length > 0; color: pane.colors.muted }
            Phrase {
                Layout.fillWidth: true
                visible: !!pane.view.selectedRow
                text: pane.view.selectedRow ? pane.view.selectedRow.name : ""
                font.pixelSize: 58
            }
            Phrase {
                Layout.fillWidth: true
                visible: !!pane.view.selectedRow
                text: pane.view.selectedRow ? pane.view.selectedRow.detail : ""
                color: pane.colors.muted
            }
            ListView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                model: pane.view.rows
                delegate: EvidenceLine {
                    required property var modelData
                    required property int index
                    rowData: modelData
                    onClicked: {
                        pane.selection = index
                        if (modelData.eventId && pane.family === "infra") pane.openInfraEvent(modelData.eventId)
                    }
                }
            }
        }
    }
}
