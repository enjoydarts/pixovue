import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ColumnLayout {
    id: pane
    required property string caseId
    required property var snapshot
    required property var paletteTokens
    required property Item keyboard
    signal opened(string target, Item origin)
    readonly property var core: snapshot.core || ({})
    readonly property var clock: snapshot.clock || ({})
    readonly property var audio: snapshot.audio || ({})
    readonly property var seismic: snapshot.disasters || ({})
    readonly property var services: operations.facts.systemd || ({})
    readonly property bool training: freezeRotation || core.fixtureMode === true
    readonly property bool ready: sceneState.connected && core.ready === true
    readonly property bool startup: caseId.startsWith("startup-")
    readonly property bool disconnected: caseId === "linux-degraded"
    readonly property bool standalone: startup || disconnected
    readonly property string reception: ({
        receiving: "受信中", connecting: "接続処理中", disconnected: "未接続",
        "requesting-ticket": "接続を準備中", "validating-subscription": "購読を確認中",
        "configuration-required": "受信設定が必要", degraded: "一部未確認", disabled: "無効"
    })[seismic.connection] || "未確認"
    readonly property string lead: ({
        "startup-initial": network === "未設定" ? "端末認証が未設定です" : "端末認証",
        "startup-saved": !ready ? "Core の接続を確認中" :
            core.networkState === "connecting" ? "データ接続を確認中" : "Core に接続しました",
        "startup-time": clock.ntpSynced === true ? "時刻同期を確認しました" : "時刻未同期",
        "linux-degraded": "Core 未接続",
        "linux-audio": audio.available === false ? "音声出力を利用できません" : "",
        "linux-recovery": seismic.eewGap === true ? "防災情報の受信に空白があります" : "",
        "linux-maintenance": core.maintenance === true ? "計画停止中" : "",
        "linux-update-failed": phase
    })[caseId] || ""
    readonly property bool leadWarning: disconnected || caseId === "linux-update-failed"
        || (caseId === "linux-recovery" && seismic.eewGap === true)
        || (caseId === "linux-audio" && audio.available === false)
    readonly property string leadDetail: ({
        "startup-initial": "管理者が pixovue-setup で端末を登録します。",
        "startup-saved": ready ? "" : "初期化とデータ受信の状態を確認します。",
        "startup-time": clock.ntpSynced === true ? "" : "時刻が確定するまで正確な現在時刻を表示できません。",
        "linux-degraded": "最新のデータを確認できません。稼働診断で接続状態を確認してください。",
        "linux-maintenance": core.maintenance === true ? "画面と音声の計画停止中も Core の受信は継続します。" : ""
    })[caseId] || ""
    readonly property bool alerting: !!seismic.active || !!seismic.eewGap || seismic.ledgerHealthy === false
    readonly property string network: ({online:"接続中",offline:"オフライン",authentication:"認証エラー",
        unconfigured:"未設定",connecting:"接続処理中",degraded:"一部未確認",network:"通信エラー",
        rate_limited:"再試行待ち"})[core.networkState] || "未確認"
    readonly property string phase: ({installing:"導入中",verifying:"健全性を確認中",failed:"更新失敗",
        rollback:"旧版に復旧中",rolled_back:"旧版に復旧",complete:"更新完了",idle:"待機中"})[core.updatePhase] || "更新処理なし"
    readonly property var descriptor: screenRoutes[caseId] || ({})
    readonly property var links: (descriptor.targets || []).filter(k => screenRoutes[k] && k !== caseId &&
        !["settings-discard","settings-saved","settings-ota-install","linux-update-failed"].includes(k))
    readonly property string command: caseId === "linux-maintenance" ? "maintenance" :
        caseId === "linux-export" ? "export" : caseId === "linux-audio-test" ? "test" : "doctor"
    readonly property var facts: describe()
    readonly property bool commandApplicable: (command !== "maintenance" || core.maintenance !== true)
        && (command !== "test" || audio.available === true)
    readonly property bool commandEnabled: !training && !operations.busy && commandApplicable
        && (command === "doctor" || (ready && !alerting))
    spacing: standalone ? 22 : 14
    function yes(v) { return v === true ? "はい" : v === false ? "いいえ" : "未確認" }
    function time(value, missing = "記録なし") {
        if (!value) return missing
        const timestamp = Date.parse(value)
        if (isNaN(timestamp) || !/(Z|[+-]\d\d:\d\d)$/.test(String(value))) return "未確認"
        return new Date(timestamp + 32400000).toISOString().slice(0, 16).replace("T", " ") + " JST"
    }
    function unit(k) {
        const item = services[k] || ({})
        return item.ActiveState ? item.ActiveState + "　再起動 " + (item.NRestarts || "0") + " 回　" + (item.Result || "") : "未確認"
    }
    function describe() {
        const lastData = ["最終取得", time(core.lastSyncUtc, "取得記録なし")]
        const connection = [["Worker", network], lastData, ["防災接続", reception], ["時刻同期", yes(clock.ntpSynced)]]
        const eewGap = ["緊急地震速報の受信空白", yes(seismic.eewGap)]
        const generation = ["購読世代", String(seismic.subscriptionGeneration ?? "未確認")]
        const refresh = Number(pane.Window.window?.screen?.refreshRate || 0)
        const refreshRate = ["更新周波数", refresh > 0 ? refresh.toFixed(1) + " Hz" : "未確認"]
        const version = [["Linux 版", core.version || "未確認"], ["ソース", String(core.commit || "未確認").slice(0,12)],
                         ["IPC / データベース", (core.ipc || "—") + " / " + (core.schema || "—")]]
        const display = [["画面の実効寸法", Screen.width > 0 && Screen.height > 0
                            ? Screen.width + " × " + Screen.height + " 論理ピクセル" : "未確認"],
                         ["DPR", Screen.devicePixelRatio > 0 ? Screen.devicePixelRatio.toFixed(2) + " 倍" : "未確認"],
                         refreshRate, ["描画", "Qt Quick"], ["文字", "Noto Sans CJK JP / Manrope"],
                         ["輝度と省電力", "Ubuntu のディスプレイ設定で管理"]]
        if (caseId === "settings-12") return [["表示シーン", String((snapshot.settings?.rotation || []).filter(row => row.enabled).length)],
            ["外観", themeController.effective],["巡回方式", snapshot.settings?.smartRotation ? "スマート" : "固定順"]]
        if (caseId.startsWith("settings-wifi-")) return connection.concat([
            ["Wi-Fi の設定", caseId === "settings-wifi-symbols" ? "記号は Ubuntu のキーボードで切り替えます" :
                caseId === "settings-wifi-keyboard" ? "Ubuntu の接続ダイアログにパスワードを入力" : "Ubuntu のネットワーク設定を使用"],
            ["認証情報", "Pixovue ではパスワードを取得・保存しません"]])
        if (caseId === "linux-connectivity" || caseId === "settings-15" || caseId.includes("cellular"))
            return connection.concat([eewGap, generation, ["接続先・使用量", "Ubuntu のネットワーク設定で確認"]])
        if (caseId === "linux-display" || caseId === "diagnostic-1") return display
        if (caseId === "diagnostic-2") return display.slice(0, 4).concat([
            ["更新方式", "シーン変更とデータ更新に応じて描画"]])
        if (caseId === "diagnostic-3") return Object.keys(snapshot).filter(k => snapshot[k]?.status).map(k =>
            [String((screenRoutes[k] || {}).title || k), String(snapshot[k].status)])
        if (caseId === "startup-initial") return [
            ["端末認証", network], ["保管先", "システムの認証情報領域"], ["認証情報の画面表示", "無効"]]
        if (caseId === "linux-auth") return [
            ["端末認証", network], ["設定方法", "管理者が pixovue-setup で登録"],
            ["保管先", "システムの認証情報領域"], ["認証情報の画面表示", "無効"]]
        if (caseId === "linux-export") return [["出力形式", "JSON　所有者のみ読み書き可"],["保存場所", "ドキュメントまたはホーム"],
            ["記録内容", "バージョン・時刻同期・受信状態・音声・サービスの状態"],
            ["除外", "認証情報・位置・記事・作品・生電文"]]
        if (caseId === "linux-maintenance") return [
            ["計画停止", yes(core.maintenance)], ["停止対象", "画面と音声。Core の受信は継続"],
            ["自動復旧", "計画停止の間は無効"], ["再開", "物理セッションで pixovuectl maintenance off"]]
        if (caseId === "linux-recovery") return [eewGap,
            ["空白の開始", time(seismic.eewGapSince)], ["空白の終了", time(seismic.lastEewGapEndedAt)],
            ["監視地域", seismic.monitoringArea?.status || "未確認"],
            ["連続障害時", "15 分の待機後に再試行"],
            ["Core", unit("core")], ["画面", unit("ui")], ["音声", unit("alert")]]
        if (caseId === "linux-ledger") return [["台帳書き込み", yes(seismic.ledgerHealthy)],
            ["音声通知", seismic.lastNotificationState || "記録なし"], eewGap,
            ["津波情報の範囲", ({complete: "取得済み", partial: "一部未確認"})[seismic.tsunami?.coverage] || "未確認"],
            generation]
        if (caseId.startsWith("linux-audio")) return [["音声プロセス", yes(core.alertConnected)],
            ["出力可能", yes(audio.available)], ["最終通知", audio.lastDelivery || "記録なし"],
            ["通常 / 夜間", (snapshot.settings?.dayVolume ?? "—") + "% / " + (snapshot.settings?.nightVolume ?? "—") + "%"],
            ["テスト音", "設定済みの専用音のみ再生します"]]
        if (caseId.startsWith("settings-ota-") || caseId === "settings-7" || caseId === "linux-release-channel" || caseId === "linux-update-failed")
            return [["現在の処理", phase], ["チャンネル", core.releaseChannel || "未確認"]].concat(version,
               [["配布経路", "Linux 専用の署名付き amd64 パッケージ"],
               ["更新条件", alerting ? "警報・受信状態の確認が必要" : "管理者による署名検証と計画停止が必要"],
               ["実行方法", "管理端末で pixovue-update を実行"]])
        if (caseId.startsWith("status-")) return [["現在時刻",sceneState.time],["電源",core.power || "Ubuntu の電源設定で確認"],["通信",network]]
        if (startup) return [["時刻同期", yes(clock.ntpSynced)], ["初期化", yes(core.ready)],
            ["Worker", network], lastData]
        const defense = ["防災接続", disconnected ? "最新状態は未確認" : reception]
        return [["Core", ready ? "接続中" : "未接続"], lastData, defense, ["Worker", network],
                ["画面プロセス", yes(core.uiConnected)], ["音声プロセス", yes(core.alertConnected)],
                ["データベース", core.database || "未確認"]].concat(version)
    }

    component LabelText: Text {
        color: pane.paletteTokens.ink
        font.family: "Noto Sans CJK JP"
        font.pixelSize: 23
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }
    component Command: Button {
        id: button
        readonly property string settingsKey: "button"
        activeFocusOnTab: true
        Keys.onPressed: event => pane.keyboard.handleKey(event, button)
        padding: 12
        topPadding: 6
        bottomPadding: topPadding
        implicitHeight: 56
        contentItem: LabelText {
            text: button.text
            font.pixelSize: 24
            verticalAlignment: Text.AlignVCenter
            color: button.enabled ? pane.paletteTokens.settings : pane.paletteTokens.muted
        }
        background: Rectangle { color: button.activeFocus || button.down ? pane.paletteTokens.surface : "transparent"
            border.width: button.activeFocus ? 2 : 0
            border.color: pane.paletteTokens.settings
            Rectangle { width: parent.width; height: 1; color: pane.paletteTokens.rule; anchors.bottom: parent.bottom } }
    }
    LabelText {
        Layout.fillWidth: true
        visible: text.length > 0
        text: pane.training ? "訓練・合成データ" : !pane.startup && !pane.disconnected && !pane.ready
            ? "Core 未接続 · 最終取得時の情報" : ""
        color: pane.training ? pane.paletteTokens.muted : pane.paletteTokens.gold
        font.pixelSize: 20
    }
    LabelText {
        Layout.fillWidth: true
        visible: text.length > 0
        text: pane.lead
        color: pane.leadWarning ? pane.paletteTokens.alert : pane.paletteTokens.ink
        font.pixelSize: pane.standalone ? 64 : 42
        font.weight: Font.Medium
        Accessible.role: Accessible.Heading
    }
    LabelText {
        Layout.fillWidth: true
        visible: text.length > 0
        text: pane.leadDetail
        color: pane.paletteTokens.muted
        font.pixelSize: 25
    }
    ListView {
        id: factList
        objectName: "operations.facts"
        readonly property string settingsKey: "facts"
        activeFocusOnTab: true
        keyNavigationEnabled: false
        Keys.onPressed: event => pane.keyboard.handleKey(event, factList)
        function scrollFacts(direction) {
            const end = Math.max(originY, originY + contentHeight - height)
            const next = Math.max(originY, Math.min(end, contentY + direction * 62))
            if (next === contentY) return false
            contentY = next
            return true
        }
        Layout.fillHeight: true
        Layout.fillWidth: true
        clip: true
        model: pane.facts
        Accessible.name: "診断の項目と状態"
        Connections {
            target: pane
            function onCaseIdChanged() { factList.positionViewAtBeginning() }
        }
        delegate: Item {
            required property var modelData
            width: ListView.view.width
            height: Math.max(pane.standalone ? 72 : 58, Math.max(label.implicitHeight, reading.implicitHeight) + 18)
            Rectangle { width: parent.width; height: 1; color: pane.paletteTokens.rule }
            LabelText {
                id: label
                width: parent.width * 0.38
                anchors.verticalCenter: parent.verticalCenter
                text: modelData[0]
                color: pane.paletteTokens.muted
                font.pixelSize: 24
            }
            LabelText {
                id: reading
                x: parent.width * 0.41
                width: parent.width - x - 12
                anchors.verticalCenter: parent.verticalCenter
                text: modelData[1]
                horizontalAlignment: Text.AlignRight
                font.pixelSize: 25
            }
        }
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
        Rectangle {
            parent: factList
            anchors.fill: parent
            z: 1
            color: "transparent"
            border.width: factList.activeFocus ? 2 : 0
            border.color: pane.paletteTokens.settings
        }
    }
    Flow {
        Layout.fillWidth: true
        spacing: 12
        Repeater {
            model: pane.links
            Command {
                id: link
                required property string modelData
                objectName: "operations.link." + modelData
                text: screenRoutes[modelData].title
                onClicked: pane.opened(modelData, link)
            }
        }
    }
    LabelText { Layout.fillWidth: true; visible: !training && text.length > 0; text: operations.result; color: paletteTokens.muted; font.pixelSize: 19 }
    Command {
        id: commandButton
        objectName: "operations.command"
        visible: pane.caseId !== "settings-12" && pane.commandApplicable
        enabled: pane.commandEnabled
        text: ({"doctor":"状態を更新", "maintenance":"画面と音声を停止…", "export":"診断情報を書き出す", "test":"テスト音を再生…"})[pane.command]
        onClicked: {
            if (pane.command === "maintenance" || pane.command === "test") confirmation.ask(commandButton)
            else operations.run(pane.command)
        }
    }
    function closeConfirmation() {
        if (confirmation && confirmation.visible) confirmation.reject()
    }

    SettingsConfirmation {
        id: confirmation
        objectName: "operations.confirmation"
        paletteTokens: pane.paletteTokens
        title: pane.command === "test" ? "専用テスト音を再生しますか" : "受信を維持し、画面と音声を停止しますか"
        confirmText: pane.command === "test" ? "テスト音を再生" : "画面と音声を停止"
        onAccepted: if (pane.commandEnabled) operations.run(pane.command)
    }
}
