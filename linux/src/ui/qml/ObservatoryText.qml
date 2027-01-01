import QtQuick

// Position on the visible ink rather than the font's locale-specific leading.
Item {
    id: label
    required property var t
    property alias text: glyphs.text
    property alias color: glyphs.color
    property int size: 24
    property bool numeric: false
    property int align: Text.AlignLeft
    property string pin: "top"
    property int minimum: Math.min(size, Math.max(16, Math.floor(size * 0.48)))
    readonly property real advance: glyphs.contentWidth
    implicitWidth: natural.advanceWidth
    implicitHeight: measured.tightBoundingRect.height
    DisplayTokens { id: fonts }
    TextMetrics {
        id: natural
        text: glyphs.text
        font.family: label.numeric ? fonts.numberFamily : fonts.textFamily
        font.pixelSize: label.size
    }
    TextMetrics {
        id: measured
        font: glyphs.font
        text: glyphs.text
    }
    Text {
        id: glyphs
        readonly property rect ink: measured.tightBoundingRect
        y: -baselineOffset - (label.pin === "baseline" ? 0 : ink.y +
            (label.pin === "center" ? ink.height / 2 : label.pin === "bottom" ? ink.height : 0))
        width: parent.width
        textFormat: Text.PlainText
        color: label.t.ink
        font.family: natural.font.family
        font.pixelSize: Math.max(label.minimum, Math.floor(label.size *
            Math.min(1, width / Math.max(1, natural.advanceWidth))))
        horizontalAlignment: label.align
    }
}
