import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: pane
    required property string caseId
    required property var paletteTokens
    required property var snapshot
    required property var routes
    required property var sceneIds
    signal opened(string target)
    signal dismissed()

    property var edits: ({})
    property bool saveRequested: false
    property bool closeAfterDiscard: false
    readonly property var saved: snapshot.settings || ({})
    readonly property bool available: sceneState.connected && Object.keys(saved).length > 0
    readonly property bool pending: sceneState.settingsResult === "saving"
    readonly property bool dirty: Object.keys(edits).length > 0
    readonly property bool operation: /^(linux-|settings-wifi-|settings-ota-|diagnostic-|status-|startup-)/.test(caseId)
        || ["settings-7", "settings-12", "settings-15", "settings-cellular-status", "cellular-status-home"].includes(caseId)
    readonly property bool appearance: caseId === "settings" || caseId === "settings-1" || caseId.startsWith("theme-")
    readonly property bool rotationPage: ["settings-0", "settings-11"].includes(caseId)
    readonly property var categories: [
        ["settings-1", "画面と外観"], ["settings-0", "表示と巡回"], ["settings-8", "Smart Rotation"],
        ["settings-9", "優先判定ルール"], ["settings-10", "日常モニター"], ["settings-13", "Gallery"], ["settings-14", "宇宙天気速報"],
        ["settings-3", "毎時チャイム"], ["settings-4", "音と防災"], ["settings-15", "通信とデータ"], ["settings-16", "位置情報"],
        ["linux-display", "ディスプレイ"], ["linux-release-channel", "アプリ更新"], ["linux-health", "稼働診断"]
    ]
    readonly property var rotation: read("rotation") || []
    readonly property var controls: {
        switch (caseId) {
        case "settings-3": return [
            ["chimeEnabled", "毎時チャイム", "bool"], ["chimeVolume", "チャイム音量（%）", "volume"],
            ["chimeStart", "開始", "text"], ["chimeEnd", "終了", "text"]]
        case "settings-4": return [
            ["eewEnabled", "緊急地震速報の受信", "bool"], ["tsunamiEnabled", "津波情報の受信", "bool"],
            ["disasterLocationConsent", "位置を利用して監視地域を取得", "bool"],
            ["regionCode", "固定の地震速報地域（3桁）", "text"], ["tsunamiAreaCode", "固定の津波予報区（3桁）", "text"]]
        case "settings-5": return [
            ["warningSound", "緊急地震速報（警報）の音", "bool"], ["forecastSound", "緊急地震速報（予報）の音", "bool"],
            ["unknownWarningSound", "監視地域が未確認の警報音", "bool"],
            ["nationwideWarningSound", "監視地域外の全国警報音", "bool"],
            ["forecastThreshold", "予報の通知震度", "threshold"],
            ["dayVolume", "通常音量（%）", "volume"], ["nightVolume", "夜間音量（%）", "volume"]]
        case "settings-6": return [
            ["tsunamiWarningSound", "津波警報音", "bool"], ["tsunamiAdvisorySound", "津波注意報音", "bool"],
            ["dayVolume", "通常音量（%）", "volume"], ["nightVolume", "夜間音量（%）", "volume"]]
        case "settings-8": return [["rotationEnabled", "自動巡回", "bool"], ["smartRotation", "Smart Rotation", "bool"]]
        case "settings-9": return [
            ["smartRain", "降水", "bool"], ["smartRainThreshold", "降水確率（%）", "range", [0,100]],
            ["smartInfra", "サービス障害", "bool"], ["smartTransit", "鉄道運行", "bool"],
            ["smartSpace", "宇宙天気", "bool"], ["smartOutdoor", "暑さ指数", "bool"],
            ["smartHeatThreshold", "暑さ指数の閾値", "range", [20,45]],
            ["smartConsecutiveLimit", "連続優先の上限", "range", [1,5]],
            ["smartCooldownMinutes", "同じシーンの抑制（分）", "range", [1,60]]]
        case "settings-profile": return [
            ["smartProfile", "Smart プロファイル", "choice", [["automatic","自動"],["morning","朝"],["work","仕事"],
                ["travel","移動"],["evening","夕方"],["night","夜間"],["holiday","休日"]]]]
        case "settings-10": return [
            ["journeyElevation", "高度データを表示", "bool"], ["journeyExtras", "履歴・ロガー状態を表示", "bool"]]
        case "settings-16": return [
            ["journeyConsent", "移動シーンで位置を利用", "bool"],
            ["disasterLocationConsent", "防災の地域判定・気象警報・履歴で位置を利用", "bool"]]
        case "settings-13": return [
            ["galleryTheme", "テーマ", "choice", [["all","すべて"],["fine-art","Fine Art"],
              ["time-travel","Time Travel"],["historical-atlas","Historical Atlas"],["natural-history","Natural History"],
              ["vintage-design","Vintage Design"],["japanese-heritage","Japanese Heritage"],["mixed","Mixed Gallery"]]],
            ["galleryExhibition", "展示", "choice", [["","すべて"],["masterpieces","世界の名画"]]],
            ["galleryMode", "表示モード", "choice", [["museum","美術館"],["immersive","没入"],["curator","作品解説"],["historical","歴史資料"]]],
            ["galleryInterval", "作品の切替間隔", "choice", [[1,"1分"],[5,"5分"],[15,"15分"],[30,"30分"],
                [60,"1時間"],[180,"3時間"],[1440,"24時間"]]],
            ["galleryClock", "時計を表示", "bool"], ["galleryTranslation", "翻訳", "bool"],
            ["galleryCommentary", "AI解説", "bool"], ["masterpieces", "世界の名画", "bool"]]
        case "settings-14": return [["spaceWeatherEnabled", "宇宙天気速報の受信", "bool"], ["spaceWeatherSound", "宇宙天気速報音", "bool"], ["nightVolume", "夜間音量（%）", "volume"]]
        default: return []
        }
    }
    readonly property var providers: ["Europeana", "Art Institute of Chicago", "The Met",
        "Cleveland Museum of Art", "Smithsonian", "Japan Search", "National Diet Library", "Rijksmuseum"]

    function read(key) {
        return Object.prototype.hasOwnProperty.call(edits, key) ? edits[key] : saved[key]
    }
    function change(key, value) {
        const next = Object.assign({}, edits)
        if (JSON.stringify(saved[key]) === JSON.stringify(value)) delete next[key]
        else next[key] = value
        edits = next
    }
    function changeRotation(index, key, value) {
        const next = rotation.map(row => Object.assign({}, row))
        next[index][key] = value
        change("rotation", next)
    }
    function moveRotation(index, shift) {
        const next = rotation.slice()
        const other = index + shift
        if (other < 0 || other >= next.length) return
        const row = next[index]
        next[index] = next[other]
        next[other] = row
        change("rotation", next)
    }
    function persist() {
        if (dirty && sceneState.updateSettings(edits)) saveRequested = true
    }
    function leave() {
        if (dirty) {
            closeAfterDiscard = true
            discardPrompt.open()
        } else {
            dismissed()
        }
    }
    Connections {
        target: sceneState
        function onSettingsResultChanged() {
            if (pane.saveRequested && sceneState.settingsResult === "saved") pane.edits = ({})
        }
    }

    component Caption: Text {
        color: pane.paletteTokens.ink
        font.family: "Manrope"
        font.pixelSize: 20
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }
    component Rule: Rectangle {
        Layout.fillWidth: true
        height: 1
        color: pane.paletteTokens.rule
    }
    component Action: Button {
        id: button
        property bool selected: false
        padding: 9
        activeFocusOnTab: true
        contentItem: Caption {
            text: button.text
            color: button.selected ? pane.paletteTokens.settings :
                button.enabled ? pane.paletteTokens.ink : pane.paletteTokens.muted
            verticalAlignment: Text.AlignVCenter
            horizontalAlignment: Text.AlignLeft
        }
        background: Rectangle {
            color: button.down ? pane.paletteTokens.surface : "transparent"
            border.color: pane.paletteTokens.settings
            border.width: button.activeFocus ? 2 : 0
            Rectangle {
                width: button.selected ? 3 : 0
                height: parent.height
                color: pane.paletteTokens.settings
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        spacing: 27

        ColumnLayout {
            Layout.fillHeight: true
            Layout.preferredWidth: 295
            Layout.maximumWidth: 310
            spacing: 4
            Caption { text: "設定"; font.pixelSize: 30; font.bold: true; bottomPadding: 11 }
            Repeater {
                model: pane.categories
                Action {
                    required property var modelData
                    Layout.fillWidth: true
                    text: modelData[1]
                    selected: pane.caseId === modelData[0] || (pane.appearance && modelData[0] === "settings-1")
                    onClicked: pane.opened(modelData[0])
                }
            }
            Item { Layout.fillHeight: true }
            Action { text: "ダッシュボードに戻る"; onClicked: pane.leave() }
        }
        Rectangle { Layout.fillHeight: true; width: 1; color: pane.paletteTokens.rule }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 820
            spacing: 10

            ThemePanel {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: pane.appearance
                paletteTokens: pane.paletteTokens
                onDismissed: pane.leave()
            }
            RowLayout {
                Layout.fillWidth: true
                visible: pane.appearance
                Caption { text: "夜間時計" }
                Switch {
                    checked: pane.read("nightEnabled") === true
                    enabled: pane.available && !pane.pending
                    Accessible.name: "夜間時計"
                    onToggled: pane.change("nightEnabled", checked)
                }
                Repeater {
                    model: [["nightStart", "夜間開始"], ["nightEnd", "夜間終了"]]
                    TextField {
                        required property var modelData
                        Layout.preferredWidth: 100
                        text: pane.read(modelData[0]) || ""
                        enabled: pane.available && !pane.pending && pane.read("nightEnabled") === true
                        maximumLength: 5
                        placeholderText: modelData[1]
                        Accessible.name: modelData[1]
                        onEditingFinished: pane.change(modelData[0], text)
                    }
                }
                Action { text: "夜間設定を保存"; enabled: pane.dirty && !pane.pending; onClicked: pane.persist() }
                Action { text: "初期設定に戻す"; enabled: pane.available && !pane.pending; onClicked: resetPrompt.open() }
                Action { text: "ディスプレイ"; onClicked: pane.opened("linux-display") }
            }

            ListView {
                id: rotationList
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: pane.rotationPage
                clip: true
                model: pane.rotation.length ? pane.rotation : pane.sceneIds.map(id => ({sceneId: id}))
                delegate: Item {
                    id: entry
                    required property var modelData
                    required property int index
                    width: rotationList.width
                    height: 59
                    RowLayout {
                        anchors.fill: parent
                        Caption {
                            Layout.fillWidth: true
                            text: pane.routes[entry.modelData.sceneId].title
                        }
                        Switch {
                            Accessible.name: pane.routes[entry.modelData.sceneId].title
                            enabled: pane.available && !pane.pending
                            checked: entry.modelData.enabled === true
                            onToggled: pane.changeRotation(entry.index, "enabled", checked)
                        }
                        SpinBox {
                            from: 5; to: 86400; stepSize: 5
                            value: entry.modelData.seconds || 30
                            enabled: pane.available && !pane.pending
                            onValueModified: pane.changeRotation(entry.index, "seconds", value)
                        }
                        Caption { text: "秒"; color: pane.paletteTokens.muted }
                        Action {
                            text: "↑"
                            enabled: pane.available && !pane.pending && entry.index > 0
                            onClicked: pane.moveRotation(entry.index, -1)
                            Accessible.name: "上へ移動"
                        }
                        Action {
                            text: "↓"
                            enabled: pane.available && !pane.pending && entry.index + 1 < pane.rotation.length
                            onClicked: pane.moveRotation(entry.index, 1)
                            Accessible.name: "下へ移動"
                        }
                    }
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: pane.paletteTokens.rule }
                }
            }

            OperationPane {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: pane.operation
                caseId: pane.caseId
                snapshot: pane.snapshot
                paletteTokens: pane.paletteTokens
                onOpened: target => pane.opened(target)
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: !pane.appearance && !pane.rotationPage && !pane.operation
                contentWidth: availableWidth
                clip: true
                ColumnLayout {
                    width: parent.width
                    spacing: 9
                    Repeater {
                        model: pane.controls
                        ColumnLayout {
                            id: field
                            required property var modelData
                            Layout.fillWidth: true
                            readonly property string key: modelData[0]
                            readonly property var value: pane.read(key)
                            readonly property string type: modelData[2]
                            readonly property bool canEdit: pane.available && !pane.pending && value !== undefined &&
                                (!(key === "journeyElevation" || key === "journeyExtras") || pane.read("journeyConsent") === true)
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.minimumHeight: 48
                                Caption { Layout.fillWidth: true; text: field.modelData[1] }
                                Switch {
                                    visible: field.type === "bool"
                                    enabled: field.canEdit
                                    checked: field.value === true
                                    onToggled: pane.change(field.key, checked)
                                    Accessible.name: field.modelData[1]
                                }
                                SpinBox {
                                    visible: field.type === "volume" || field.type === "threshold" || field.type === "range"
                                    enabled: field.canEdit
                                    from: field.type === "range" ? field.modelData[3][0] : 0
                                    to: field.type === "threshold" ? 9 : field.type === "range" ? field.modelData[3][1] : 100
                                    textFromValue: function(value) { return field.type === "threshold" ? ["使用しない", "1", "2", "3", "4", "5弱", "5強", "6弱", "6強", "7"][value] : String(value) }
                                    value: typeof field.value === "number" ? field.value : 0
                                    onValueModified: pane.change(field.key, value)
                                    Accessible.name: field.modelData[1]
                                }
                                TextField {
                                    Layout.preferredWidth: 260
                                    visible: field.type === "text"
                                    enabled: field.canEdit
                                    text: typeof field.value === "string" ? field.value : ""
                                    onEditingFinished: pane.change(field.key, text)
                                    Accessible.name: field.modelData[1]
                                }
                                ComboBox {
                                    id: choices
                                    Layout.preferredWidth: 270
                                    visible: field.type === "choice"
                                    enabled: field.canEdit
                                    model: (field.modelData[3] || []).map(option => option[1])
                                    currentIndex: (field.modelData[3] || []).findIndex(option => option[0] === field.value)
                                    onActivated: pane.change(field.key, field.modelData[3][currentIndex][0])
                                    Accessible.name: field.modelData[1]
                                }
                            }
                            Rule {}
                        }
                    }
                    Repeater {
                        model: pane.caseId === "settings-13" ? pane.providers : []
                        Switch {
                            required property int index
                            required property string modelData
                            text: modelData
                            enabled: pane.available && !pane.pending && typeof pane.read("galleryProviders") === "number"
                            checked: typeof pane.read("galleryProviders") === "number" &&
                                (pane.read("galleryProviders") & (1 << index)) !== 0
                            onToggled: {
                                const mask = pane.read("galleryProviders")
                                const flag = 1 << index
                                pane.change("galleryProviders", checked ? mask | flag : mask & ~flag)
                            }
                        }
                    }
                    Action {
                        visible: pane.caseId === "settings-16" && pane.read("indoorSensorConfirmed") !== undefined
                        text: pane.read("indoorSensorConfirmed") === true ? "室内センサーの同一地点確認を取り消す" : "室内センサーが同一地点にあることを確認"
                        enabled: pane.available && !pane.pending && (pane.read("indoorSensorConfirmed") === true ||
                            !!((pane.snapshot.weather || {}).location || {}).siteId)
                        onClicked: {
                            const confirmed = pane.read("indoorSensorConfirmed") === true
                            pane.change("indoorSensorConfirmed", !confirmed)
                            pane.change("indoorSiteId", confirmed ? "" : ((pane.snapshot.weather || {}).location || {}).siteId)
                        }
                    }
                    Caption {
                        Layout.fillWidth: true
                        visible: pane.caseId === "settings-profile" && pane.read("smartProfile") === "automatic" && !sceneState.synchronized
                        text: "時刻を同期した後にプロファイルを判定します"
                        color: pane.paletteTokens.gold
                    }
                    Caption {
                        Layout.fillWidth: true
                        visible: ["settings-8", "settings-9", "settings-profile"].includes(pane.caseId) && smartRotation.reason.length > 0
                        text: smartRotation.reason
                        color: pane.paletteTokens.muted
                    }
                    Repeater {
                        model: pane.controls.length ? [] : pane.operationFacts()
                        ColumnLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.minimumHeight: 52
                                Caption { Layout.fillWidth: true; text: modelData[0] }
                                Caption { Layout.preferredWidth: 490; text: modelData[1]; color: pane.paletteTokens.muted }
                            }
                            Rule {}
                        }
                    }
                    Repeater {
                        model: ((pane.routes[pane.caseId] || {}).targets || []).filter(target =>
                            !["settings-saved", "settings-discard"].includes(target))
                        Action {
                            required property string modelData
                            visible: !!pane.routes[modelData]
                            text: pane.routes[modelData] ? pane.routes[modelData].title : ""
                            onClicked: pane.opened(modelData)
                        }
                    }
                }
            }

            Caption {
                Layout.fillWidth: true
                visible: !pane.appearance && !pane.operation && !pane.available && (pane.rotationPage || pane.controls.length > 0)
                text: "Core から設定を読み込めません"
                color: pane.paletteTokens.gold
            }
            Caption {
                readonly property string result: pane.saveRequested ? sceneState.settingsResult :
                    freezeRotation && pane.caseId === "settings-saved" ? (pane.snapshot.fixtureSettingsResult || "") : ""
                Layout.fillWidth: true
                visible: !pane.operation && text.length > 0
                text: ({
                    saving:"保存中", saved:"変更を保存しました", storage_failed:"設定を保存できませんでした",
                    invalid_settings:"設定値を確認してください", disconnected:"Core との接続が切断されました"
                })[result] || ""
                color: result === "saved" ? pane.paletteTokens.settings : pane.paletteTokens.gold
            }
            RowLayout {
                Layout.fillWidth: true
                visible: !pane.appearance && !pane.operation
                Action { text: "変更を破棄"; enabled: pane.dirty && !pane.pending; onClicked: { pane.closeAfterDiscard = false; discardPrompt.open() } }
                Action { text: "変更を保存"; enabled: pane.dirty && pane.available && !pane.pending; onClicked: pane.persist() }
            }
        }
    }

    function operationFacts() {
        const runtime = snapshot.core || ({})
        const audio = snapshot.audio || ({})
        const clock = snapshot.clock || ({})
        const disaster = snapshot.disasters || ({})
        const value = (x) => typeof x === "boolean" ? (x ? "はい" : "いいえ") :
            typeof x === "number" || typeof x === "string" ? String(x) : "確認できません"
        switch (caseId) {
        case "settings-2":
            return [["論理表示領域", "1600 × 1000"], ["表示スケール", "画面解像度に合わせて調整"]]
        case "linux-display": case "settings-12":
            return [["画面出力・輝度・省電力", "Linux のディスプレイ設定を使用"], ["アプリの表示", "横画面"]]
        case "linux-audio": case "linux-audio-test":
            return [["音声出力", value(audio.available)], ["最終通知", value(audio.lastDelivery)], ["通常音量", value(saved.dayVolume)], ["夜間音量", value(saved.nightVolume)]]
        case "linux-connectivity": case "settings-15":
            return [["Core 接続", sceneState.connected ? "接続中" : "接続なし"], ["ネットワーク", value(runtime.networkState)],
                    ["最終取得", value(runtime.lastSyncUtc)], ["配信接続", value(disaster.connection)],
                    ["購読世代", value(disaster.subscriptionGeneration)], ["EEW ギャップ", value(disaster.eewGap)]]
        case "linux-recovery": case "linux-degraded":
            return [["Core 稼働状態", value(runtime.ready)], ["UI 接続", value(runtime.uiConnected)],
                    ["Alert 接続", value(runtime.alertConnected)], ["DB", value(runtime.database)],
                    ["メンテナンス", value(runtime.maintenance)]]
        case "linux-maintenance":
            return [["メンテナンス", value(runtime.maintenance)], ["Core 稼働状態", value(runtime.ready)],
                    ["配信接続", value(disaster.connection)]]
        case "linux-auth":
            return [["配信接続", value(disaster.connection)], ["購読世代", value(disaster.subscriptionGeneration)],
                    ["通知受付", value(runtime.alertConnected)]]
        case "linux-export": case "diagnostic-1": case "diagnostic-2": case "diagnostic-3":
            return [["Linux バージョン", value(runtime.version)], ["コミット", value(runtime.commit)],
                    ["IPC", value(runtime.ipc)], ["スキーマ", value(runtime.schema)], ["DB", value(runtime.database)]]
        case "linux-ledger":
            return [["通知台帳", value(disaster.ledgerHealthy)], ["通知受付", value(disaster.connection)]]
        case "linux-release-channel": case "linux-update-failed": case "settings-7":
            return [["アップデート方式", "署名付き Linux パッケージ"], ["チャンネル", value(runtime.releaseChannel)],
                    ["更新状態", value(runtime.updateStatus)]]
        case "settings-cellular-status":
            return [["モバイル通信", "Linux のネットワーク設定を使用"]]
        default:
            return [["Core", sceneState.connected ? "接続中" : "接続なし"], ["時刻同期", value(clock.ntpSynced)],
                    ["防災受信", value(disaster.connection)], ["音声出力", value(audio.available)],
                    ["Core 稼働状態", value(runtime.ready)], ["Linux バージョン", value(runtime.version)]]
        }
    }

    onCaseIdChanged: {
        if (caseId === "settings-reset") resetPrompt.open()
        if (caseId === "settings-discard") discardPrompt.open()
    }
    Component.onCompleted: {
        if (caseId === "settings-reset") resetPrompt.open()
        if (caseId === "settings-discard") discardPrompt.open()
    }
    Dialog {
        id: resetPrompt
        title: "初期設定に戻しますか"
        modal: true
        width: 520
        implicitWidth: 520
        anchors.centerIn: parent
        standardButtons: Dialog.Yes | Dialog.No
        contentItem: Caption { text: "表示・巡回・通知の設定を初期値に戻します。"; color: pane.paletteTokens.ink }
        onAccepted: {
            if (sceneState.updateSettings({reset: true})) pane.saveRequested = true
        }
    }
    Dialog {
        id: discardPrompt
        title: "変更を破棄しますか"
        modal: true
        width: 520
        implicitWidth: 520
        anchors.centerIn: parent
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: {
            pane.edits = ({})
            pane.saveRequested = false
            if (pane.closeAfterDiscard) pane.dismissed()
        }
    }
}
