import QtQuick

// Five fixed slots avoid layout jumps even with a proportional fallback font.
Row {
    id: face
    required property string time
    required property color ink
    property int size: 312
    property bool serif: false
    height: size * 1.21
    DisplayTokens { id: type }
    Repeater {
        model: 5
        Text {
            required property int index
            readonly property bool colon: index === 2
            readonly property string digits: face.time.length === 5 ? face.time : "——:——"
            text: digits[index]
            textFormat: Text.PlainText
            font.family: face.serif ? type.bookFamily : type.numberFamily
            font.pixelSize: text === "—" ? face.size * 0.46 : face.size
            color: face.ink
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            width: face.size * (colon ? 0.31 : 0.636)
            height: implicitHeight
            anchors.verticalCenter: parent.verticalCenter
        }
    }
}
