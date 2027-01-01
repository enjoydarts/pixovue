import QtQuick

Item {
    id: page
    required property var host
    readonly property var t: host.colors.observatory
    readonly property var v: host.view
    readonly property bool hourly: host.caseId === "indoor-hourly"
    readonly property bool market: host.family === "markets"
    readonly property bool prices: host.family === "fuel-prices" || host.family === "cost-of-living"
    readonly property bool kp: host.family === "space-weather"
    readonly property bool gauge: ["space-weather", "space-weather-detail", "air-quality", "air-quality-detail-1"].includes(host.caseId)
    readonly property bool ledger: v.content === "monitor"
    readonly property bool collecting: host.caseId === "cost-collecting"
    readonly property bool listFirst: ledger && hasRows
    readonly property bool hasPlot: v.points.length > 0 && !ledger
    readonly property bool hasRows: entries.length > 0
    readonly property var entries: market ? host.marketComparisons : v.rows
    readonly property var parts: host.countParts(collecting ? "—" : v.main)
    readonly property real labelWidth: market && hasPlot ? 760 : hasPlot || (!ledger && !market && v.main.length < 18) ? 740 : 1456
    readonly property real ruleY: gauge ? 704 : market ? 550 : ledger ? 456 : hasRows ? 606 : 690

    Loader {
        active: page.gauge
        x: 90; y: 128; width: 720; height: 570
        sourceComponent: ObservatoryGauge {
            t: page.t; large: true
            resolution: page.host.resolution
            maximum: page.kp ? 9 : 500
            majorTicks: page.kp ? [0,1,2,3,4,5,6,7,8,9] : [0,100,200,300,400,500]
            label: page.v.label
            value: page.v.gaugeValue
            decimals: page.kp ? 1 : 0
            caption: page.v.note
            gaugeColor: page.kp ? page.t.accent : !hasValue ? page.t.faint :
                value > 150 ? page.t.alert : value > 100 ? page.t.warn : value > 50 ? page.t.accent : page.t.secondary
        }
    }
    Item {
        visible: !page.gauge && !page.hourly
        x: 72
        width: page.labelWidth
        ObservatoryText {
            t: page.t; width: parent.width; y: page.prices ? 167 : 184
            size: page.market ? 35 : page.prices ? 29 : 31
            text: page.v.label; color: page.t.muted
        }
        ObservatoryText {
            t: page.t; width: parent.width; y: 207; size: 22
            text: page.v.indexBase || ""; color: page.t.faint
        }
        ObservatoryReading {
            t: page.t; width: parent.width
            y: page.market ? 412 : page.prices || page.ledger ? 350 : 435
            number: page.parts.number; unit: page.parts.unit
            size: page.market ? 249 : page.ledger ? 150 : page.prices ? (page.v.indexBase ? 151 : 169) : 198
            suffixSize: page.prices ? 45 : 55
        }
        ObservatoryText {
            t: page.t; width: parent.width - x; x: 4
            y: page.market ? 457 : page.prices || page.ledger ? 386 : 478
            size: page.prices ? 27 : 32
            text: page.v.note
            color: page.market ? page.t.secondary : page.ledger ? page.t.accent : page.t.muted
        }
    }
    Loader {
        active: page.hasPlot
        x: page.hourly ? 110 : page.gauge ? 850 : page.prices ? 865 : 875
        y: page.hourly ? 435 : page.market ? 244 : page.prices ? 270 : 276
        width: page.hourly ? 750 : 1490 - x; height: page.hourly ? 300 : page.market ? 238 : page.gauge ? 285 : page.prices ? 255 : 272
        sourceComponent: ObservatoryPlot {
            t: page.t; view: page.v; resolution: page.host.resolution
            market: page.market; geomagnetic: page.gauge && page.kp
            lineColor: geomagnetic ? page.t.accent : page.t.secondary
        }
    }
    ObservatoryText {
        t: page.t; x: 850; y: 392; width: 635; size: 30
        visible: !page.hourly && !page.hasPlot && !page.ledger && !page.market && page.v.main !== "—" && page.v.main.length > 0 && page.v.main.length < 18
        text: page.prices && page.v.title ? page.v.title : "時系列データは未取得"
        color: page.t.muted; align: Text.AlignHCenter
    }
    Rectangle {
        x: 72; y: page.ruleY; width: 1456; height: 1; color: page.t.rule
        visible: !page.hourly && (page.hasRows || page.v.info.length > 0)
    }
    ObservatoryMetrics {
        x: 72; y: page.hourly ? 171 : page.listFirst ? 763 : page.ruleY + 51; width: page.hourly ? 810 : 1456
        t: page.t; metrics: page.hourly ? [{name: page.v.label, value: page.v.main}].concat(page.v.info) : page.v.info
        visible: page.hourly || !page.hasRows || page.ledger
    }
    ObservatoryRows {
        x: page.hourly ? 945 : 72; y: page.hourly ? 282 : page.ruleY + 8
        width: 1528 - x; height: Math.max(0, (page.listFirst && page.v.info.length ? 734 : 910) - y)
        nameShare: page.hourly ? 0.57 : 0.36
        t: page.t; model: page.entries
        rowHeight: page.market ? 88 : 77
        onActivated: (row, entry) => {
            if (page.market && entry.ticker) page.host.sourceSelected("market-favorite:" + entry.ticker)
            else page.host.selection = page.market && row >= page.host.marketIndex ? row + 1 : row
        }
    }
}
