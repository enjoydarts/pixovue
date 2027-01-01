import QtQuick
import QtQuick.Controls

ListView {
    id: list
    required property var t
    property real rowHeight: 78
    property real nameShare: 0.36
    property bool stacked: false
    signal activated(int row, var entry)
    function label(value) {
        const s = String(value || "")
        return s.split(" · ").map(part => /^\d{4}-\d\d-\d\dT/.test(part)
            ? sceneState.datedLabel(part) : part).join(" · ")
    }
    visible: count > 0
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar { policy: list.contentHeight > list.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }

    delegate: ItemDelegate {
        id: row
        required property int index
        required property var modelData
        width: list.width
        height: Math.max(list.rowHeight, (list.stacked ? title.height + detail.height + amount.height + 28 :
                Math.max(title.height + base.height, detail.height, amount.height) + 20))
        activeFocusOnTab: true
        Accessible.name: [modelData.name, modelData.indexBase, modelData.detail, modelData.value].filter(Boolean).join("  ")
        onClicked: list.activated(index, modelData)
        onActiveFocusChanged: if (activeFocus) list.positionViewAtIndex(index, ListView.Contain)
        background: Rectangle {
            color: row.hovered || row.activeFocus ? list.t.soft : "transparent"
            border.width: row.activeFocus ? 2 : 0
            border.color: list.t.accent
            Rectangle {
                height: 1; width: parent.width
                anchors.bottom: parent.bottom
                color: list.t.rule
                visible: row.index + 1 < list.count && !row.activeFocus
            }
        }
        component ColumnText: Text {
            font.family: "Noto Sans CJK JP"
            textFormat: Text.PlainText
            wrapMode: Text.Wrap
            color: list.t.ink
        }
        ColumnText {
            id: title
            x: 4; y: list.stacked ? 7 : (row.height - height - base.height) / 2
            width: list.stacked ? row.width - 24 : row.width * list.nameShare
            text: list.label(row.modelData.name) || "—"
            font.pixelSize: list.stacked ? 28 : list.nameShare > 0.5 ? 25 : 32
        }
        ColumnText {
            id: base
            x: title.x; y: title.y + title.height; width: title.width
            text: row.modelData.indexBase || ""
            height: text ? implicitHeight : 0
            color: list.t.faint
            font.pixelSize: 21
        }
        ColumnText {
            id: detail
            x: list.stacked ? 4 : title.width + 36
            y: list.stacked ? amount.y + amount.height + 3 : (row.height - height) / 2
            width: list.stacked ? title.width : amount.x - x - 24
            text: list.label(row.modelData.detail)
            font.pixelSize: list.stacked ? 22 : 25
            color: list.t.muted
        }
        ColumnText {
            id: amount
            width: list.stacked ? title.width : row.width * 0.27
            x: list.stacked ? 4 : row.width - width - 14
            y: list.stacked ? title.y + title.height + 2 : (row.height - height) / 2
            horizontalAlignment: list.stacked ? Text.AlignLeft : Text.AlignRight
            text: row.modelData.value || "—"
            font.pixelSize: list.stacked ? 29 : 32
            color: row.modelData.tone === "alert" ? list.t.alert : row.modelData.tone === "warning"
                ? list.t.warn : list.stacked ? list.t.secondary : list.t.ink
        }
    }
}
