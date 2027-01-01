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
    spacing: 18
    function yes(v) { return v === true ? "はい" : v === false ? "いいえ" : "未確認" }
    function unit(k) {
        const item = services[k] || ({})
        return item.ActiveState ? item.ActiveState + "　再起動 " + (item.NRestarts || "0") + " 回　" + (item.Result || "") : "未確認"
    }
    function describe() {
        const connection = [["Worker", network], ["最終取得", core.lastSyncUtc || "取得記録なし"],
                            ["防災接続", seismic.connection || "未確認"], ["時刻同期", yes(clock.ntpSynced)]]
        const version = [["Linux 版", core.version || "未確認"], ["ソース", String(core.commit || "未確認").slice(0,12)],
                         ["IPC / データベース", (core.ipc || "—") + " / " + (core.schema || "—")]]
        const display = [["画面", Screen.width + " × " + Screen.height + "　論理ピクセル"],
                         ["表示倍率", Screen.devicePixelRatio.toFixed(2) + " 倍"],
                         ["文字", "Noto Sans CJK JP / Manrope"], ["輝度と省電力", "Ubuntu のディスプレイ設定で管理"]]
        if (caseId === "settings-12") return [["表示シーン", String((snapshot.settings?.rotation || []).filter(row => row.enabled).length)],
            ["外観", themeController.effective],["巡回方式", snapshot.settings?.smartRotation ? "スマート" : "固定順"]]
        if (caseId.startsWith("settings-wifi-")) return connection.concat([
            ["Wi-Fi の設定", caseId === "settings-wifi-symbols" ? "記号は Ubuntu のキーボードで切り替えます" :
                caseId === "settings-wifi-keyboard" ? "Ubuntu の接続ダイアログにパスワードを入力" : "Ubuntu のネットワーク設定を使用"],
            ["認証情報", "Pixovue ではパスワードを取得・保存しません"]])
        if (caseId === "linux-connectivity" || caseId === "settings-15" || caseId.includes("cellular"))
            return connection.concat([["接続先・使用量", "Ubuntu のネットワーク設定で確認"]])
        if (caseId === "linux-display" || caseId === "diagnostic-1") return display
        if (caseId === "diagnostic-2") return display.slice(0,2).concat([
            ["描画", "Qt Quick"], ["更新方式", "シーン変更とデータ更新に応じて描画"], ["画面の更新周波数", Number(Screen.refreshRate || 0).toFixed(1) + " Hz"]])
        if (caseId === "diagnostic-3") return Object.keys(snapshot).filter(k => snapshot[k]?.status).map(k =>
            [String((screenRoutes[k] || {}).title || k), String(snapshot[k].status)])
        if (caseId === "linux-auth" || caseId === "startup-initial") return [
            ["端末認証", network],["設定方法","管理者が pixovue-setup で登録"],["保管先","システムの認証情報領域"],["画面への表示","無効"]]
        if (caseId === "linux-export") return [["出力形式", "JSON　所有者のみ読み書き可"],["保存場所", "ドキュメントまたはホーム"],
            ["記録内容", "バージョン・時刻同期・受信状態・音声・サービスの状態"],
            ["除外", "認証情報・位置・記事・作品・生電文"]]
        if (caseId === "linux-maintenance") return [
            ["計画停止", yes(core.maintenance)], ["停止対象", "画面と音声。Core の受信は継続"],
            ["自動復旧", "計画停止の間は無効"], ["再開", "物理セッションで pixovuectl maintenance off"]]
        if (caseId === "linux-recovery") return [["Core",unit("core")],["画面",unit("ui")],["音声",unit("alert")],
            ["受信の空白",yes(seismic.eewGap)],["空白の開始",seismic.eewGapSince || "記録なし"],
            ["再購読",seismic.lastEewGapEndedAt || "記録なし"],
            ["監視地域",seismic.monitoringArea?.status || "未確認"],["連続障害時", "15 分の待機後に再試行"]]
        if (caseId === "linux-ledger") return [["台帳書き込み", yes(seismic.ledgerHealthy)],
            ["音声通知", seismic.lastNotificationState || "記録なし"], ["受信の空白", yes(seismic.eewGap)],
            ["津波情報の範囲", seismic.tsunami?.coverage || "未確認"],["購読世代", String(seismic.subscriptionGeneration ?? "—")]]
        if (caseId.startsWith("linux-audio")) return [["音声プロセス", yes(core.alertConnected)],
            ["出力可能", yes(audio.available)], ["最終通知", audio.lastDelivery || "記録なし"],
            ["通常 / 夜間", (snapshot.settings?.dayVolume ?? "—") + "% / " + (snapshot.settings?.nightVolume ?? "—") + "%"],
            ["テスト音", "設定済みの専用音のみ再生します"]]
        if (caseId.startsWith("settings-ota-") || caseId === "settings-7" || caseId === "linux-release-channel" || caseId === "linux-update-failed")
            return version.concat([["配布経路", "Linux 専用　署名付き amd64 パッケージ"], ["現在の処理", phase],
               ["更新条件", alerting ? "警報・受信状態の確認が必要" : "管理者による署名検証と計画停止が必要"],
               ["実行方法", "管理端末で pixovue-update を実行"]])
        if (caseId.startsWith("status-")) return [["現在時刻",sceneState.time],["電源",core.power || "Ubuntu の電源設定で確認"],["通信",network]]
        if (caseId.startsWith("startup-")) return [["時計",sceneState.time],["時刻同期",yes(clock.ntpSynced)],["初期化",yes(core.ready)]].concat(connection.slice(0,2))
        return [["Core", ready ? "接続中" : "未接続"], ["画面プロセス",yes(core.uiConnected)],
                ["音声プロセス",yes(core.alertConnected)], ["データベース",core.database || "未確認"],
                ["Worker",network], ["防災接続",seismic.connection || "未確認"]].concat(version)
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
        implicitHeight: 68
        contentItem: LabelText {
            text: button.text
            font.pixelSize: 21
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
        text: training ? "訓練・合成データ" : (!ready ? "Core と未接続　最終取得時の情報です" : "Pixovue Linux")
        color: !ready ? paletteTokens.alert : paletteTokens.settings
        font.pixelSize: 24
        font.bold: true
        leftPadding: 18
        Rectangle {
            width: 4
            height: parent.height - 4
            y: 2
            color: pane.alerting ? pane.paletteTokens.alert : pane.paletteTokens.settings
        }
    }
    LabelText {
        Layout.fillWidth: true
        text: caseId.startsWith("settings-wifi-") ? "ネットワーク接続" :
            caseId.startsWith("settings-ota-") || caseId === "settings-7" ? "アップデート状態" :
            caseId.startsWith("linux-audio") ? "音声の状態" :
            caseId.startsWith("linux-") || caseId.startsWith("diagnostic-") ? "稼働状態" : "現在の状態"
        color: paletteTokens.ink
        font.pixelSize: 29
        font.bold: true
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
            const next = Math.max(originY, Math.min(end, contentY + direction * 70))
            if (next === contentY) return false
            contentY = next
            return true
        }
        Layout.fillHeight: true
        Layout.fillWidth: true
        clip: true
        model: pane.facts
        delegate: Item {
            required property var modelData
            width: ListView.view.width
            height: Math.max(82, reading.implicitHeight + 28)
            Rectangle { width: parent.width; height: 1; color: paletteTokens.rule }
            LabelText { width: parent.width * 0.30; anchors.verticalCenter: parent.verticalCenter; text: modelData[0]; color: paletteTokens.muted; font.pixelSize: 22 }
            LabelText { id: reading; x: parent.width * 0.32; width: parent.width - x; anchors.verticalCenter: parent.verticalCenter; text: modelData[1]; font.pixelSize: 22 }
        }
        ScrollBar.vertical: ScrollBar {}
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
        spacing: 8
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
        visible: pane.caseId !== "settings-12"
        enabled: !training && !operations.busy && (pane.command === "doctor" || (ready && !alerting))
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
        width: 680
        paletteTokens: pane.paletteTokens
        title: pane.command === "test" ? "専用テスト音を再生しますか" : "受信を維持し、画面と音声を停止しますか"
        confirmText: pane.command === "test" ? "テスト音を再生" : "画面と音声を停止"
        onAccepted: if (!pane.training && !operations.busy && pane.ready && !pane.alerting) operations.run(pane.command)
    }
}
