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

    Canvas {
        id: plot
        anchors.centerIn: parent
        width: parent.width
        height: parent.height
        clip: true
        property var features: map.geography || []
        property color surface: colors.surface
        property color landColor: Qt.tint(colors.surface, Qt.rgba(accent.r, accent.g, accent.b, 0.16))
        property color grid: colors.rule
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
            ctx.fillStyle = surface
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
        }

        Repeater {
            model: map.markers
            delegate: Item {
                id: marker
                required property var modelData
                required property int index
                readonly property int sourceIndex: typeof modelData.sourceIndex === "number" ? modelData.sourceIndex : index
                readonly property var point: map.projected(modelData.longitude, modelData.latitude)
                width: 28
                height: 28
                x: point.x - width / 2
                y: point.y - height / 2
                Rectangle {
                    anchors.centerIn: parent
                    width: map.selectedIndex === marker.sourceIndex ? 22 : 15
                    height: width
                    radius: width / 2
                    color: plot.surface
                    border.color: map.accent
                    border.width: 2
                    Rectangle {
                        anchors.centerIn: parent
                        width: 7; height: 7; radius: 4
                        color: map.accent
                    }
                }
                TapHandler { onTapped: map.pointSelected(marker.sourceIndex) }
            }
        }
    }

    Text {
        anchors.left: plot.left
        anchors.bottom: plot.bottom
        anchors.margins: 8
        text: "Natural Earth"
        color: colors.muted
        font.pixelSize: 15
    }
}
