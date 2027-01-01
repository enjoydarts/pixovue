import QtQuick

Item {
    id: strip
    required property var t
    required property var metrics
    function local(value) {
        return typeof value === "string" && /^\d{4}-\d\d-\d\dT/.test(value)
            ? sceneState.localLabel(value) : String(value || "")
    }
    Repeater {
        model: strip.metrics
        delegate: Item {
            id: metric
            required property var modelData
            required property int index
            width: strip.width / Math.max(1, strip.metrics.length)
            x: index * width
            ObservatoryText {
                t: strip.t; width: parent.width - 22; size: 26
                text: metric.modelData.name
                color: strip.t.muted
            }
            ObservatoryText {
                t: strip.t; y: 46; width: parent.width - 20; size: 51
                text: strip.local(metric.modelData.value) || "—"
                numeric: !/[ぁ-龥]/.test(text)
            }
            ObservatoryText {
                t: strip.t; y: 108; width: parent.width - 20; size: 22
                text: strip.local(metric.modelData.detail)
                color: strip.t.faint
            }
        }
    }
}
