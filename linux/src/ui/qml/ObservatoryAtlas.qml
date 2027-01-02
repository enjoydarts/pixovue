import QtQuick
import "ScenePresentation.js" as Presentation

Item {
    id: root
    x: 72
    y: 160
    width: 1456
    height: 735
    required property var host
    readonly property var t: host.colors.observatory
    readonly property real dpr: Math.max(1, host.resolution)
    readonly property var mapColors: ({
        background: t.bg, onAccent: host.colors.onAccent, rule: t.rule, muted: t.muted, surface: t.bg
    })
    readonly property bool earthHome: host.family === "earth" && host.caseId === "earth"
    readonly property bool listDetail: host.caseId.endsWith("-detail") &&
        (host.family === "earth" || host.family === "infra-world" || host.family === "internet-health")
    readonly property bool satellite: host.view.content === "satellite"
    readonly property bool aurora: host.view.content === "aurora"
    readonly property bool astronomy: host.view.content === "astronomy"

    function localTime(value) {
        return typeof value === "string" && value.length ? sceneState.localLabel(value) : "—"
    }

    // A polar canvas and a country map each allocate full raster buffers at
    // physical panel resolution. Only the selected instrument needs a surface.
    Loader {
        anchors.fill: parent
        sourceComponent: root.astronomy ? lunar : root.satellite ? imagery :
                         root.aurora ? polarChart : world
    }

    Component {
        id: world
        Item {
            id: worldLayout
            readonly property int statsHeight: 128
            readonly property int mapStatsGap: 24

            LandMap {
                id: map
                objectName: "observatoryWorldMap"
                visible: root.host.view.content === "map" || root.listDetail
                width: root.listDetail ? Math.min(root.width * 0.64, root.height * 2.08) :
                       Math.min(root.width, Math.max(0, root.height - worldLayout.statsHeight - worldLayout.mapStatsGap) * 2.08)
                height: width / 2.08
                x: root.listDetail ? 0 : (root.width - width) / 2
                y: 0
                geography: root.host.geography
                markers: root.host.markers
                colors: root.mapColors
                accent: root.t.accent
                selectedIndex: root.host.selection
                utc: root.host.family === "day-night" ? sceneState.utc : ""
                onPointSelected: point => root.host.selection = point
            }

            Item {
                visible: root.earthHome
                y: root.height - height; width: root.width; height: worldLayout.statsHeight
                Row {
                    id: categories
                    anchors.fill: parent
                    spacing: 32
                    Repeater {
                        model: root.host.view.info
                        delegate: Item {
                            required property var modelData
                            required property int index
                            width: (categories.width - categories.spacing * (root.host.view.info.length - 1)) /
                                   Math.max(1, root.host.view.info.length)
                            height: parent.height
                            ObservatoryText {
                                t: root.t; width: parent.width - 12; y: 0; size: index === 0 ? 26 : 24
                                text: (index > 0 && root.host.earthTotal ? root.host.categoryGlyph(modelData.name) + "  " : "") + modelData.name
                                color: root.t.muted
                            }
                            ObservatoryText {
                                t: root.t; width: parent.width - 12; y: 42; size: index === 0 ? 66 : 51
                                text: modelData.value; numeric: true; color: index === 0 ? root.t.ink : root.t.secondary
                            }
                            // With a pin selected, the full title takes the subtitle slot.
                            // Keep the coverage note under its observation time.
                            ObservatoryText {
                                t: root.t; width: parent.width - 12; y: 105; size: 21
                                text: index === 1 && root.host.view.note ? root.host.earthLocationNote : ""
                                color: root.t.muted
                            }
                        }
                    }
                }
            }

            Item {
                id: mapMetrics
                visible: map.visible && !root.earthHome && !root.listDetail && root.host.view.info.length > 0
                y: root.height - height; width: root.width; height: worldLayout.statsHeight
                ObservatoryMetrics {
                    anchors.fill: parent; t: root.t
                    metrics: root.host.family === "day-night" && sceneState.synchronized
                        ? root.host.view.info.concat([{name: "太陽の位置  ·  昼夜境界", value: "昼  /  夜（暗部）"}])
                        : root.host.view.info
                }
            }

            Item {
                id: detailList
                visible: root.listDetail
                x: map.width + 66; y: 0; width: Math.max(0, root.width - x); height: root.height
                ObservatoryText {
                    t: root.t; width: parent.width; size: 31
                    text: root.host.family === "earth" ? "公開事象" : root.host.family === "internet-health" ? "DNS 観測" : "公表情報"
                }
                ObservatoryRows {
                    x: 0; y: 62; width: parent.width; height: parent.height - 62
                    t: root.t; rowHeight: 135; stacked: true
                    model: root.host.family !== "earth" ? root.host.view.rows :
                        root.host.view.rows.map((row, i) => {
                            const event = root.host.view.map[i]
                            const located = root.host.markers.some(item => item.sourceIndex === i)
                            return Object.assign({}, row, {value: (located ? root.host.categoryGlyph(event.category) + "  " : "")
                                + row.value + (located ? "" : "  ·  位置未取得")})
                        })
                    onActivated: (row, entry) => root.host.selection = row
                }
            }
        }
    }

    Component {
        id: imagery
        Item {
            anchors.fill: parent
            Image {
                id: satelliteImage
                anchors.fill: parent
                source: root.satellite ? root.host.view.image || "" : ""
                fillMode: Image.PreserveAspectFit
                asynchronous: !freezeRotation
            }
            Column {
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 720)
                spacing: 12
                visible: satelliteImage.status !== Image.Ready
                ObservatoryText {
                    t: root.t; width: parent.width; size: 35; align: Text.AlignHCenter
                    text: ({ expired: "衛星画像の有効期限が切れています", loading: "衛星画像を取得中",
                             stale: "最後に確認した衛星画像を表示できません" })[root.host.view.status] || "衛星画像を取得できません"
                    color: root.t.muted
                }
            }
        }
    }

    Component {
        id: polarChart
        Item {
            id: auroraView
            anchors.fill: parent
            readonly property real diameter: Math.min(height - 14, width * 0.53)
            Item {
                id: polarFrame
                x: 0; y: (parent.height - height) / 2
                width: auroraView.diameter; height: width
                Canvas {
                    id: polar
                    width: polarFrame.width * root.dpr
                    height: polarFrame.height * root.dpr
                    scale: 1 / root.dpr
                    transformOrigin: Item.TopLeft
                    property var grid: root.host.view.grid
                    property bool south: !!root.host.view.south
                    property color accent: root.t.secondary
                    property color rule: root.t.rule
                    property real pixelRatio: root.dpr
                    onGridChanged: requestPaint()
                    onSouthChanged: requestPaint()
                    onAccentChanged: requestPaint()
                    onRuleChanged: requestPaint()
                    onPixelRatioChanged: requestPaint()
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.reset()
                        ctx.scale(pixelRatio, pixelRatio)
                        const size = width / pixelRatio
                        const center = size / 2
                        ctx.strokeStyle = rule
                        ctx.lineWidth = 1
                        for (let band = 1; band <= 4; ++band) {
                            ctx.beginPath(); ctx.arc(center, center, center * band / 4, 0, Math.PI * 2); ctx.stroke()
                        }
                        if (!grid || !grid.rows || !grid.columns || !grid.values) return
                        if (!Number.isFinite(grid.west) || !Number.isFinite(grid.east)) return
                        const lonStep = (grid.east - grid.west) / grid.columns
                        for (let row = 0; row < grid.rows; ++row) {
                            const band = Presentation.polarBand(grid, row, south)
                            if (!band) continue
                            const outer = center * band.outer
                            const inner = center * band.inner
                            for (let column = 0; column < grid.columns; ++column) {
                                const probability = grid.values[row * grid.columns + column]
                                if (typeof probability !== "number" || !Number.isFinite(probability) || probability <= 0) continue
                                const lon = grid.west + column * lonStep
                                const begin = (90 + (south ? lon : -lon - lonStep)) * Math.PI / 180
                                const end = begin + lonStep * Math.PI / 180
                                ctx.fillStyle = Qt.rgba(accent.r, accent.g, accent.b, Math.max(0, Math.min(1, probability / 100)))
                                ctx.beginPath()
                                ctx.arc(center, center, outer, begin, end, false)
                                if (inner > 0) ctx.arc(center, center, inner, end, begin, true)
                                else ctx.lineTo(center, center)
                                ctx.closePath(); ctx.fill()
                            }
                        }
                    }
                }
                ObservatoryText {
                    t: root.t; x: polarFrame.width / 2 - 24; y: polarFrame.height / 2 - 18
                    width: 48; size: 29; align: Text.AlignHCenter; numeric: true
                    text: root.host.view.south ? "S" : "N"
                }
            }
            Column {
                x: polarFrame.width + 64; y: 70
                width: Math.max(0, parent.width - x); spacing: 28
                ObservatoryText {
                    t: root.t; width: parent.width; size: 44
                    text: "オーロラ予報"
                }
                ObservatoryText {
                    t: root.t; width: parent.width; size: 28
                    text: "モデル格子の予測値を極座標へ投影"
                    color: root.t.muted
                }
                ObservatoryText {
                    t: root.t; width: parent.width; size: 24
                    text: root.host.view.grid && root.host.view.grid.values
                        ? "現地での目視可能性とは異なります" : "予測格子を取得できません"
                    color: root.t.muted
                }
                Item { width: 1; height: 28 }
                Repeater {
                    model: root.host.view.info
                    delegate: Column {
                        required property var modelData
                        width: parent.width; spacing: 6
                        ObservatoryText { t: root.t; width: parent.width; size: 23; text: modelData.name; color: root.t.muted }
                        ObservatoryText { t: root.t; width: parent.width; size: 35; text: root.localTime(modelData.value); numeric: true }
                    }
                }
                Item { width: 1; height: 12 }
                ObservatoryText { t: root.t; width: parent.width; size: 24; text: "格子値 0 → 100%"; color: root.t.muted }
                Rectangle {
                    width: parent.width; height: 22
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0; color: root.t.bg }
                        GradientStop { position: 1; color: root.t.secondary }
                    }
                }
            }
        }
    }

    Component {
        id: lunar
        Item {
            id: moonView
            anchors.fill: parent
            readonly property real lunation: 29.530588853
            readonly property var age: root.host.view.moonAge
            readonly property bool ageAvailable: typeof age === "number" && Number.isFinite(age) && age >= 0 && age <= lunation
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
            readonly property string sunrise: root.localTime(root.host.view.sunrise)
            readonly property string sunset: root.localTime(root.host.view.sunset)
            readonly property int daylightMinutes: {
                if (sunrise === "—" || sunset === "—") return -1
                const duration = Date.parse(root.host.view.sunset) - Date.parse(root.host.view.sunrise)
                return duration > 0 && duration <= 86400000 ? Math.round(duration / 60000) : -1
            }
            Image {
                id: moonImage
                x: 36; y: 72; width: 540; height: width
                sourceSize.width: Math.round(width * root.dpr)
                sourceSize.height: Math.round(height * root.dpr)
                fillMode: Image.PreserveAspectFit
                asynchronous: !freezeRotation
                source: moonView.ageAvailable ? "image://lunar/" + moonView.age : ""
            }
            ObservatoryText {
                t: root.t; x: 36; y: 656; width: 540; size: 22
                align: Text.AlignHCenter; color: root.t.faint
                text: !moonView.ageAvailable ? "月齢を取得できません" :
                    moonImage.status === Image.Error ? "月相画像を取得できません" : "NASA SVS · LROC WAC / LOLA"
            }
            ObservatoryText {
                t: root.t; x: 763; y: 52; width: 660; size: 31; text: "月齢"; color: root.t.muted
            }
            ObservatoryText {
                t: root.t; x: 763; y: 277; width: 660; size: 218; pin: "baseline"; numeric: true
                text: moonView.ageAvailable ? moonView.age.toFixed(1) : "—"
            }
            ObservatoryText {
                t: root.t; x: 763; y: 322; width: 685; size: 28; color: root.t.muted
                text: moonView.ageAvailable ? moonView.phaseName + "  ·  月齢に基づく位相表示" : "月齢を取得できません"
            }
            Rectangle { x: 763; y: 428; width: 693; height: 1; color: root.t.rule }
            ObservatoryMetrics {
                t: root.t; x: 763; y: 486; width: 693
                metrics: [{name: "日の出", value: moonView.sunrise}, {name: "日の入り", value: moonView.sunset}]
            }
            ObservatoryText {
                t: root.t; x: 763; y: 656; width: 685; size: 26; color: root.t.muted
                text: moonView.daylightMinutes < 0 ? "昼の長さ —" :
                    "昼の長さ " + Math.floor(moonView.daylightMinutes / 60) + "時間" + moonView.daylightMinutes % 60 + "分"
            }
        }
    }
}
