import QtQuick

Item {
    id: reading
    required property string number
    required property string unit
    required property color ink
    property int size: type.hero
    property int unitSize: Math.max(22, size * 0.34)
    property int minimum: Math.min(size, 56)
    property color unitInk: ink
    property real gap: 8
    property alias numberItem: magnitude
    readonly property real naturalWidth: magnitude.implicitWidth + suffix.implicitWidth + gap
    implicitWidth: naturalWidth
    implicitHeight: size * 1.32
    baselineOffset: magnitude.baselineOffset + magnitude.y
    DisplayTokens { id: type }
    Text {
        id: magnitude
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(1, reading.width - suffix.implicitWidth - reading.gap)
        text: reading.number
        color: reading.ink
        font.family: type.numberFamily
        font.pixelSize: reading.size
        fontSizeMode: Text.HorizontalFit
        minimumPixelSize: reading.minimum
        textFormat: Text.PlainText
    }
    Text {
        id: suffix
        anchors.baseline: magnitude.baseline
        x: magnitude.contentWidth + reading.gap
        text: reading.number === "—" ? "" : reading.unit
        color: reading.unitInk
        font.family: type.numberFamily
        font.pixelSize: reading.unitSize
        textFormat: Text.PlainText
    }
}
