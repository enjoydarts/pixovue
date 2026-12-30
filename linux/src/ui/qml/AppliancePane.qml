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
    readonly property string freshness: {
        if (!connected) return "Core に接続できません · 最後に確認した情報"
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
            visible: pane.view.info.length > 0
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
                readonly property var article: pane.view.article || ({})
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
                    enabled: (parent.article.part || 1) > 1 && !!parent.article.revision
                    onClicked: pane.sourceSelected("news-part:" + parent.article.id + ":" + (parent.article.part - 1) + ":" + parent.article.revision)
                }
                Link {
                    text: "次のページ"
                    enabled: (parent.article.part || 1) < (parent.article.parts || 1) && !!parent.article.revision
                    onClicked: pane.sourceSelected("news-part:" + parent.article.id + ":" + ((parent.article.part || 1) + 1) + ":" + parent.article.revision)
                }
            }
        }
    }

    Component {
        id: observatory
        RowLayout {
            Item {
                Layout.fillHeight: true
                Layout.fillWidth: true
                Canvas {
                    anchors.centerIn: parent
                    width: Math.min(parent.width, parent.height) * 0.84
                    height: width
                    property var age: pane.view.moonAge
                    property color moonColor: pane.accent
                    property color shadow: pane.colors.surface
                    onAgeChanged: requestPaint()
                    onMoonColorChanged: requestPaint()
                    onShadowChanged: requestPaint()
                    onWidthChanged: requestPaint()
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.reset()
                        if (typeof age !== "number" || !Number.isFinite(age)) return
                        const radius = width / 2 - 1, phase = age / 29.530588853 * Math.PI * 2
                        const waxing = Math.sin(phase) >= 0
                        ctx.fillStyle = shadow
                        ctx.beginPath(); ctx.arc(width / 2, height / 2, radius, 0, Math.PI * 2); ctx.fill()
                        ctx.fillStyle = moonColor
                        ctx.beginPath()
                        for (let step = 0; step <= 100; ++step) {
                            const latitude = step / 100 * Math.PI
                            const x = width / 2 + (waxing ? 1 : -1) * Math.sin(latitude) * radius
                            const y = height / 2 - Math.cos(latitude) * radius
                            if (step === 0) ctx.moveTo(x, y)
                            else ctx.lineTo(x, y)
                        }
                        for (let step = 100; step >= 0; --step) {
                            const latitude = step / 100 * Math.PI
                            ctx.lineTo(width / 2 + (waxing ? 1 : -1) * Math.cos(phase) * Math.sin(latitude) * radius,
                                       height / 2 - Math.cos(latitude) * radius)
                        }
                        ctx.closePath(); ctx.fill()
                    }
                }
            }
            ColumnLayout {
                Layout.preferredWidth: 440
                Phrase { text: pane.view.label; color: pane.colors.muted; font.pixelSize: 26 }
                Phrase { text: pane.view.main; color: pane.accent; font.pixelSize: 115 }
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
