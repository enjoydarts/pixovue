import QtQuick

Item {
    id: map

    required property var geography
    required property var markers
    required property var colors
    required property color accent
    property int selectedIndex: -1
    property string utc: ""
    signal pointSelected(int point)

    function projected(longitude, latitude) {
        return { x: plot.width * (longitude + 180) / 360,
                 y: plot.height / 2 + plot.width * (5 - latitude) / 360 }
    }

    // Dense groups reveal their country code on selection.
    function labelFits(index, point) {
        return !markers.some((p, i) => {
            if (i === index || !p.code) return false
            const other = projected(p.longitude, p.latitude)
            return Math.abs(other.x - point.x) < 72 && Math.abs(other.y - point.y) < 35
        })
    }

    Canvas {
        id: plot
        anchors.centerIn: parent
        width: parent.width
        height: parent.height
        clip: true
        property var features: map.geography || []
        property color surface: colors.background
        // A clear coastline on either background, without a rectangular sea.
        property color landColor: String(colors.onAccent) === "#ffffff" ? "#748687" : "#4B6669"
        property color grid: Qt.rgba(colors.rule.r, colors.rule.g, colors.rule.b, 0.22)
        property string utcMinute: map.utc.slice(0, 16)
        onUtcMinuteChanged: requestPaint()
        onFeaturesChanged: requestPaint()
        onSurfaceChanged: requestPaint()
        onGridChanged: requestPaint()
        onLandColorChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()

        function polygon(ctx, rings) {
            ctx.beginPath()
            for (const ring of rings) {
                let first = true
                for (const pair of ring) {
                    const pos = map.projected(pair[0], pair[1])
                    if (first) ctx.moveTo(pos.x, pos.y)
                    else ctx.lineTo(pos.x, pos.y)
                    first = false
                }
                ctx.closePath()
            }
            ctx.fill()
        }

        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            ctx.fillStyle = utcMinute ? (String(colors.onAccent) === "#ffffff" ? "#d0e1df" : "#233d42") : surface
            ctx.fillRect(0, 0, width, height)
            ctx.strokeStyle = grid
            ctx.lineWidth = 0.5
            ctx.beginPath()
            for (let lng = -180; lng <= 180; lng += 30) {
                const x = map.projected(lng, 0).x
                ctx.moveTo(x, 0); ctx.lineTo(x, height)
            }
            for (let lat = -60; lat <= 60; lat += 30) {
                const y = map.projected(0, lat).y
                ctx.moveTo(0, y); ctx.lineTo(width, y)
            }
            ctx.stroke()
            ctx.fillStyle = landColor
            for (const feature of features) {
                const geometry = feature.geometry
                if (geometry.type === "Polygon") polygon(ctx, geometry.coordinates)
                else if (geometry.type === "MultiPolygon") for (const rings of geometry.coordinates) polygon(ctx, rings)
            }
            const time = Date.parse(utcMinute + ":00Z")
            if (!utcMinute || !Number.isFinite(time)) return
            const date = new Date(time)
            const day = (time - Date.UTC(date.getUTCFullYear(), 0, 1)) / 86400000
            const minute = date.getUTCHours() * 60 + date.getUTCMinutes()
            const angle = 2 * Math.PI / 365 * (day - 0.5)
            const declination = 0.006918 - 0.399912 * Math.cos(angle) + 0.070257 * Math.sin(angle)
                - 0.006758 * Math.cos(2 * angle) + 0.000907 * Math.sin(2 * angle)
                - 0.002697 * Math.cos(3 * angle) + 0.00148 * Math.sin(3 * angle)
            const equation = 229.18 * (0.000075 + 0.001868 * Math.cos(angle) - 0.032077 * Math.sin(angle)
                - 0.014615 * Math.cos(2 * angle) - 0.040849 * Math.sin(2 * angle))
            const sun = map.projected(((180 - (minute + equation) / 4 + 540) % 360) - 180, declination * 180 / Math.PI)
            const step = 4
            if (width <= 0) return
            for (let y = 0; y < height; y += step) {
                const latitude = (5 + (height / 2 - y - step / 2) * 360 / width) * Math.PI / 180
                const polar = Math.sin(latitude) * Math.sin(declination)
                const equatorial = Math.cos(latitude) * Math.cos(declination)
                for (let x = 0; x < width; x += step) {
                    const longitude = (x + step / 2) * 360 / width - 180
                    const hourAngle = ((minute + equation + 4 * longitude) / 4 - 180) * Math.PI / 180
                    const elevation = polar + equatorial * Math.cos(hourAngle)
                    if (elevation < 0) {
                        ctx.fillStyle = Qt.rgba(0.01, 0.04, 0.08, Math.min(0.62, -elevation * 6))
                        ctx.fillRect(x, y, step, step)
                    }
                }
            }
            ctx.beginPath()
            ctx.arc(sun.x, sun.y, 10, 0, 2 * Math.PI)
            ctx.fillStyle = map.accent
            ctx.fill()
            ctx.lineWidth = 3
            ctx.strokeStyle = surface
            ctx.stroke()
        }

        Repeater {
            model: map.markers
            delegate: Item {
                id: marker
                required property var modelData
                required property int index
                readonly property int sourceIndex: typeof modelData.sourceIndex === "number" ? modelData.sourceIndex : index
                readonly property var point: map.projected(modelData.longitude, modelData.latitude)
                readonly property bool selected: map.selectedIndex === marker.sourceIndex
                width: 52
                height: 52
                x: point.x - width / 2
                y: point.y - height / 2
                Canvas {
                    anchors.fill: parent
                    property string category: marker.modelData.category || ""
                    property bool selected: marker.selected
                    property color surface: map.colors.surface
                    property color accent: map.accent
                    onCategoryChanged: requestPaint()
                    onSelectedChanged: requestPaint()
                    onSurfaceChanged: requestPaint()
                    onAccentChanged: requestPaint()
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.reset()
                        const center = width / 2
                        const radius = selected ? 15 : 10
                        ctx.fillStyle = surface
                        ctx.strokeStyle = accent
                        ctx.lineWidth = 3
                        ctx.beginPath()
                        if (category === "volcanoes") {
                            ctx.moveTo(center, center - radius)
                            ctx.lineTo(center + radius, center + radius * 0.8)
                            ctx.lineTo(center - radius, center + radius * 0.8)
                        } else if (category === "severeStorms") {
                            ctx.moveTo(center, center - radius)
                            ctx.lineTo(center + radius, center)
                            ctx.lineTo(center, center + radius)
                            ctx.lineTo(center - radius, center)
                        } else if (category === "floods") {
                            ctx.rect(center - radius * 0.72, center - radius * 0.72, radius * 1.44, radius * 1.44)
                        } else {
                            ctx.arc(center, center, radius, 0, Math.PI * 2)
                        }
                        ctx.closePath()
                        ctx.fill()
                        ctx.strokeStyle = surface
                        ctx.lineWidth = 7
                        ctx.stroke()
                        ctx.strokeStyle = accent
                        ctx.lineWidth = 3
                        ctx.stroke()
                        ctx.fillStyle = accent
                        ctx.beginPath()
                        ctx.arc(center, center, 2, 0, Math.PI * 2)
                        ctx.fill()
                    }
                }
                z: selected ? 1 : 0
                Text {
                    text: marker.modelData.code || ""
                    textFormat: Text.PlainText
                    visible: text.length > 0 && (marker.selected || map.labelFits(marker.index, marker.point))
                    font.pixelSize: 24; font.bold: true
                    color: map.accent; style: Text.Outline; styleColor: map.colors.background
                    x: marker.point.x + width + 22 <= plot.width ? 46 : 6 - width
                    y: Math.max(-marker.y, Math.min(plot.height - marker.y - height, (parent.height - height) / 2))
                }
                TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: map.pointSelected(marker.sourceIndex) }
            }
        }
    }

    Text {
        anchors.left: plot.left
        anchors.bottom: plot.bottom
        anchors.leftMargin: 8
        anchors.bottomMargin: plot.height * 0.115
        text: "Natural Earth"
        style: Text.Outline
        styleColor: colors.background
        color: colors.muted
        font.pixelSize: 20
    }
}
