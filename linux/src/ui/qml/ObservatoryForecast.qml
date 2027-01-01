import QtQuick

Item {
    id: strip
    required property var app
    required property var t
    required property var clockState
    required property bool compact
    readonly property int count: app.hours.length
    readonly property bool noticeVisible: app.noticeVisible
    readonly property int headingY: compact ? (noticeVisible ? 630 : 647) : 576
    Rectangle { visible: !strip.compact; x: 72; y: 545; width: 1456; height: 1; color: strip.t.rule }
    ObservatoryText {
        t: strip.t; x: 72; y: strip.headingY; width: 670; size: strip.compact ? 27 : 31
        text: !strip.count ? "時間別予報" : !strip.clockState.connected ? "最終受信時の時間別予報" :
            strip.count === 8 ? "今後8時間" : "時間別予報  ·  " + strip.count + "件"
        color: strip.count && !strip.clockState.connected ? strip.t.warn : strip.t.muted
    }
    ObservatoryText {
        t: strip.t; x: 800; y: strip.headingY; width: 728; size: 27
        align: Text.AlignRight
        text: strip.noticeVisible ? "降水確率" : "予測気温 / 降水確率"
        visible: (!strip.compact || strip.noticeVisible) && !!strip.count
        color: strip.t.muted
    }
    ObservatoryText {
        t: strip.t; x: 72; y: strip.headingY + 118; width: 1456; size: 33
        visible: !strip.count
        align: Text.AlignHCenter
        text: "時間別予報を取得できません"
        color: strip.t.faint
    }
    Repeater {
        model: strip.app.hours
        Item {
            id: hour
            required property int index
            required property var modelData
            readonly property string label: strip.clockState.localLabel(modelData.time || modelData.observedAtUtc || "").split(" ")[0]
            readonly property real chance: Number.isFinite(modelData.rainChancePercent) &&
                modelData.rainChancePercent >= 0 && modelData.rainChancePercent <= 100 ? modelData.rainChancePercent : -1
            x: 72 + width * index - (strip.compact || strip.count < 8 ? 0 : index)
            width: 1456 / Math.max(1, strip.count)
            component Centered: ObservatoryText {
                t: strip.t
                width: hour.width
                align: Text.AlignHCenter
                numeric: true
                color: strip.t.muted
                size: strip.compact ? 28 : 27
            }
            Centered { y: strip.compact ? (strip.noticeVisible ? 682 : 703) : 630; text: hour.label }
            ObservatoryIcon {
                t: strip.t
                x: (hour.width - width) / 2
                y: (strip.compact ? (strip.noticeVisible ? 738 : 767) : 695) - height / 2
                width: strip.compact ? 59 : 55
                height: width
                kind: hour.modelData.condition || hour.modelData.conditionLabel || ""
                night: strip.app.darkSky(hour.label)
            }
            Centered {
                y: strip.compact ? (strip.noticeVisible ? 780 : 813) : 735
                size: strip.compact ? 43 : 47
                text: strip.app.valueText(hour.modelData.temperatureC, "°")
                color: strip.t.ink
            }
            Rectangle {
                visible: !strip.compact && !strip.noticeVisible && hour.chance >= 0
                x: (hour.width - width) / 2; y: 796; width: 48; height: 71
                color: strip.t.soft
                Rectangle {
                    width: parent.width
                    anchors.bottom: parent.bottom
                    height: parent.height * Math.max(0, hour.chance) / 100
                    color: strip.t.secondary
                }
            }
            Centered {
                y: strip.noticeVisible ? (strip.compact ? 825 : 800) : (strip.compact ? 878 : 888)
                text: hour.chance >= 0 ? strip.app.valueText(hour.chance, "%") : "—"
            }
        }
    }
}
