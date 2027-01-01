import QtQuick
import QtQuick.Controls

Item {
    id: page
    required property var host
    readonly property var t: host.colors.observatory
    readonly property var v: host.view
    readonly property var summary: v.overview
    readonly property var selected: ["traffic-detail", "transit-detail-4", "my-infra-service-detail"].includes(host.caseId) ? v.selectedRow : null
    Item {
        visible: !!page.summary
        readonly property var dataSet: page.summary || ({})
        id: totals
        ObservatoryText {
            t: page.t; x: 72; y: 187; width: 750; size: 34
            text: totals.dataSet.label || ""; color: page.t.muted
        }
        ObservatoryReading {
            t: page.t; x: 72; y: 426; width: 740; size: 249
            number: totals.dataSet.count || "—"; unit: totals.dataSet.unit || ""
        }
        ObservatoryText {
            t: page.t; x: 80; y: 469; width: 712; size: 31
            text: totals.dataSet.scope || ""; color: page.t.muted
        }
        Repeater {
            model: totals.dataSet.metrics || []
            delegate: Item {
                id: detail
                required property int index
                required property var modelData
                x: 850; y: 213 + index * 104; width: 678
                ObservatoryText {
                    t: page.t; width: 445; size: 30; color: page.t.muted
                    text: detail.modelData.name
                }
                ObservatoryText {
                    t: page.t; x: 460; y: -6; width: 218; size: 47
                    text: detail.modelData.value; align: Text.AlignRight
                }
                Rectangle { y: 75; width: parent.width; height: 1; color: page.t.rule }
            }
        }
        Rectangle { x: 72; y: 565; width: 1456; height: 1; color: page.t.rule }
    }
    Loader {
        active: !!page.selected
        sourceComponent: Item {
            readonly property var report: page.selected || ({})
            id: event
            ObservatoryText {
                t: page.t; x: 72; y: 205; width: 1456; size: 60
                text: event.report.name || ""
            }
            ObservatoryText {
                t: page.t; x: 72; y: 330; width: 1456; size: 101
                text: event.report.value || "—"
                color: event.report.tone === "alert" ? page.t.alert : event.report.tone === "warning" ? page.t.warn : page.t.ink
            }
            ScrollView {
                x: 72; y: 503; width: 1456; height: 244; clip: true
                contentWidth: availableWidth
                Text {
                    width: 1420; textFormat: Text.PlainText; wrapMode: Text.Wrap
                    text: event.report.detail || ""; font.pixelSize: 32; color: page.t.ink
                }
            }
            ObservatoryText {
                t: page.t; x: 72; y: 780; width: 1400; size: 29
                text: "掲載されている報告のみ"; color: page.t.muted
            }
        }
    }
    ObservatoryRows {
        x: 72; y: page.summary ? 575 : 204
        width: 1456; height: 901 - y; t: page.t
        id: reports
        model: page.selected ? [] : page.v.rows
        TapHandler {
            enabled: !!page.host.primaryDetail
            onTapped: point => {
                if (reports.indexAt(point.position.x + reports.contentX, point.position.y + reports.contentY) < 0)
                    page.host.opened(page.host.primaryDetail)
            }
        }
        rowHeight: page.summary ? 81 : 92
        onActivated: (row, entry) => {
            if (entry.eventId && page.host.family === "infra") page.host.openInfraEvent(entry.eventId)
            else {
                const host = page.host
                if (["transit", "transit-detail-1"].includes(host.caseId))
                    host.opened("transit-detail-4")
                else if (host.caseId === "my-infra-list-detail")
                    host.opened("my-infra-service-detail")
                else if (host.primaryDetail) host.opened(host.primaryDetail)
                host.selection = row
            }
        }
    }
    ObservatoryText {
        visible: !page.v.rows.length && !page.selected; t: page.t
        x: 72; y: page.summary ? 665 : 260; width: 1456; size: 51
        text: page.host.caseId === "transit-detail-2" ? "地域別データ未取得" :
            page.host.caseId === "transit-detail-3" ? "お気に入りデータ未設定" :
            page.v.status === "loading" ? "取得中" : "表示できる報告がありません"
        color: page.t.muted
    }
}
