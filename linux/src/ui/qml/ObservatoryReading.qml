import QtQuick

// Both parts remain visible even for negative and triple-digit readings.
Item {
    id: reading
    required property var t
    required property string number
    required property string unit
    required property int size
    property int suffixSize: Math.max(24, Math.round(size * 0.3))
    ObservatoryText {
        id: magnitude
        t: reading.t
        width: parent.width - (suffix.visible ? suffix.width + 14 : 0)
        size: reading.size
        minimum: Math.min(38, reading.size)
        numeric: true
        pin: "baseline"
        text: reading.number
    }
    ObservatoryText {
        id: suffix
        t: reading.t
        visible: reading.number !== "—" && reading.unit.length > 0
        x: magnitude.advance + 14
        y: -3
        width: Math.min(implicitWidth, reading.width * 0.38)
        size: reading.suffixSize
        numeric: true
        pin: "baseline"
        text: reading.unit
        color: reading.t.muted
    }
}
