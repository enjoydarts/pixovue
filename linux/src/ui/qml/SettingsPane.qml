import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

FocusScope {
    id: pane
    objectName: "settingsPane"
    required property string caseId
    required property var paletteTokens
    required property var snapshot
    required property var routes
    required property var sceneIds
    signal opened(string target)
    signal dismissed()

    property var edits: ({})
    property bool awaitingSettingsSave: false
    property string saveResult: ""
    readonly property var saved: snapshot.settings || ({})
    readonly property bool available: sceneState.connected && Object.keys(saved).length > 0
    readonly property bool pending: sceneState.settingsResult === "saving"
    readonly property bool dirty: Object.keys(edits).length > 0
    readonly property bool operation: /^(linux-|settings-wifi-|settings-ota-|diagnostic-|status-|startup-)/.test(caseId)
        || ["settings-7", "settings-12", "settings-15", "settings-cellular-status", "cellular-status-home"].includes(caseId)
    readonly property bool appearance: caseId === "settings" || caseId === "settings-1" || caseId.startsWith("theme-")
    readonly property bool rotationPage: ["settings-0", "settings-11"].includes(caseId)
    readonly property bool confirmationPage: ["settings-reset", "settings-discard"].includes(caseId)
    readonly property bool savedPage: caseId === "settings-saved"
    readonly property bool standalone: confirmationPage || savedPage || caseId.startsWith("startup-") || caseId === "linux-degraded"
    readonly property string result: saveResult ||
        (freezeRotation && savedPage ? (snapshot.fixtureSettingsResult || "") : "")
    readonly property string resultMessage: ({
        saving: "設定を保存中", saved: "設定を保存しました", storage_failed: "設定を保存できませんでした",
        invalid_settings: "設定値を確認してください", disconnected: "Core との接続が切断されました"
    })[result] || ""
    readonly property var categoryGroups: [
        { title: "巡回と表示", items: [
            ["settings-1", "画面と外観"], ["settings-0", "表示と巡回"], ["settings-8", "Smart Rotation"],
            ["settings-9", "優先判定ルール"], ["settings-profile", "Smart プロファイル"],
            ["settings-10", "日常モニター"], ["settings-11", "巡回順"]
        ]},
        { title: "防災と音声", items: [
            ["settings-3", "毎時チャイム"], ["settings-4", "音と防災"],
            ["settings-5", "地震速報音"], ["settings-6", "津波通知音"], ["settings-14", "宇宙天気速報"]
        ]},
        { title: "データと位置情報", items: [
            ["settings-15", "通信とデータ"], ["settings-cellular-status", "通信状態・利用量"],
            ["settings-wifi-list", "ネットワーク状態"], ["settings-16", "位置情報"]
        ]},
        { title: "Gallery", items: [["settings-13", "Gallery 設定"]] },
        { title: "システム", items: [
            ["linux-display", "ディスプレイ"], ["settings-7", "アプリ更新"],
            ["linux-health", "稼働診断"], ["settings-2", "描画品質"], ["settings-12", "設定とシステム"],
            ["linux-connectivity", "受信と通信"], ["linux-audio", "音声出力状態"],
            ["linux-ledger", "通知台帳"], ["linux-recovery", "障害と自動復旧"],
            ["linux-maintenance", "メンテナンス"], ["linux-export", "診断情報の出力"],
            ["linux-auth", "端末認証"], ["linux-update-failed", "更新の失敗と復旧"],
            ["diagnostic-1", "描画とフォント"], ["diagnostic-2", "描画ベンチマーク"],
            ["diagnostic-3", "データ表示診断"]
        ]}
    ]
    // Keep the legacy night slot in saved settings, but never offer it for rotation.
    readonly property var rotation: {
        const savedOrder = read("rotation") || []
        if (!savedOrder.length) return sceneIds.map(id => ({sceneId: id}))
        if (savedOrder.some(row => row.sceneId !== "night" && row.enabled)) return savedOrder
        return savedOrder.map(row => row.sceneId === "clock" ? Object.assign({}, row, {enabled: true}) : row)
    }
    readonly property var rotationRows: rotation.filter(row => row.sceneId !== "night")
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

    readonly property bool hasChanges: dirty || themePanel.previewDirty
    property var pageHistory: []
    property var category: null
    property var editingControl: null
    property int numberDraft: 0
    property int choiceDraft: 0
    property string textBeforeEdit: ""
    property var afterDiscard: null

    function targets(root) {
        if (!root || !root.enabled || !root.visible) return []
        if (root.settingsKey !== undefined) return [root]
        return root.children.reduce((items, child) => items.concat(targets(child)), [])
    }
    function contains(parent, item) {
        for (let current = item; current; current = current.parent) {
            if (current === parent) return true
        }
        return false
    }
    function reveal(view, item) {
        if (!view || !contains(view.contentItem, item)) return
        const y = item.mapToItem(view.contentItem, 0, 0).y
        const margin = 4
        if (y < view.contentY + margin)
            view.contentY = Math.max(view.originY, y - margin)
        else if (y + item.height > view.contentY + view.height - margin)
            view.contentY = Math.min(view.originY + Math.max(0, view.contentHeight - view.height),
                                     y + item.height - view.height + margin)
    }
    function focusItem(item) {
        const target = item === rotationList ? rotationCursor : item
        if (target) target.forceActiveFocus(Qt.OtherFocusReason)
    }
    Connections {
        target: pane.Window.window
        function onActiveFocusItemChanged() {
            const item = pane.Window.window.activeFocusItem
            if (!item || !pane.visible || !pane.enabled || !pane.contains(pane, item)) return
            pane.reveal(categoryScroll, item)
            pane.reveal(generalScroll, item)
            if (!pane.contains(rotationList, item)) return
            for (let ancestor = item; ancestor !== rotationList; ancestor = ancestor.parent) {
                if (ancestor.rotationRowIndex !== undefined) {
                    pane.selectRotation(ancestor.rotationRowIndex)
                    break
                }
            }
        }
    }
    function focusCategory() {
        if (!visible || !enabled) return
        if (standalone) {
            focusContent()
            return
        }
        const options = targets(navigation)
        category = options.find(item => item.objectName === categoryName(caseId))
            || (options.includes(category) ? category : options[0])
        focusItem(category)
    }
    function categoryName(target) {
        if (["settings", "settings-1"].includes(target) || target.startsWith("theme-"))
            return "settingsNavigation.settings-1"
        if (target.startsWith("settings-wifi-")) return "settingsNavigation.settings-wifi-list"
        if (target.startsWith("settings-ota-") || target === "linux-release-channel")
            return "settingsNavigation.settings-7"
        if (target === "linux-audio-test") return "settingsNavigation.linux-audio"
        return "settingsNavigation." + target
    }
    function categoryTitle(target) {
        for (const group of categoryGroups)
            for (const item of group.items)
                if (item[0] === target) return item[1]
        return routes[target]?.title || "設定"
    }
    function focusContent(objectName = "") {
        if (!visible || !enabled) return
        const options = targets(content)
        focusItem(options.find(item => item.objectName === objectName) || options[0] || (standalone ? pane : category))
    }
    function enterCategory(button, target) {
        category = button
        pageHistory = []
        if (caseId !== target) opened(target)
        Qt.callLater(focusContent)
    }
    function enterPage(target, origin) {
        if (target === caseId || !routes[target]) return
        if (!["settings", "theme", "linux", "startup", "diagnostic", "status"].includes(routes[target].family)
                || target === "theme-night-override") {
            exitWithConfirmation(() => opened(target), origin)
            return
        }
        pageHistory = pageHistory.concat({page: caseId, control: origin.objectName})
        opened(target)
        Qt.callLater(focusContent)
    }
    function goUp(control) {
        if (control && control.settingsKey === "category") {
            leave(control)
        } else if (control && contains(rotationList, control) && control !== rotationList) {
            focusItem(rotationList)
        } else if (pageHistory.length) {
            const previous = pageHistory[pageHistory.length - 1]
            pageHistory = pageHistory.slice(0, -1)
            opened(previous.page)
            Qt.callLater(focusContent, previous.control)
        } else if (standalone) {
            leave(control)
        } else {
            focusCategory()
        }
    }
    function beginText(control, selectText) {
        if (editingControl === control) return
        editingControl = control
        textBeforeEdit = control.text
        if (selectText) control.selectAll()
    }
    function finishText(control) {
        if (editingControl === control) editingControl = null
        control.deselect()
    }
    function backFromEdit(control) {
        editingControl = null
        if (control.settingsKey === "text") {
            control.text = textBeforeEdit
            control.text = Qt.binding(() => control.settingsText)
            control.deselect()
        }
    }
    function handleKey(event, control) {
        let key = event.key
        const enter = key === Qt.Key_Return || key === Qt.Key_Enter
        const up = key === Qt.Key_Up
        const down = key === Qt.Key_Down
        const left = key === Qt.Key_Left
        const right = key === Qt.Key_Right
        const direction = (up || left) ? -1 : (down || right) ? 1 : 0
        const kind = control ? control.settingsKey : ""
        if (kind === "choice" && control.popup.visible) {
            if (key === Qt.Key_Escape) {
                event.accepted = true
                if (!event.isAutoRepeat) {
                    control.popup.close()
                    control.forceActiveFocus()
                }
            } else {
                // The ComboBox handles highlighting and activation in its popup.
                event.accepted = enter && event.isAutoRepeat
            }
            return
        }
        event.accepted = true
        if (key === Qt.Key_Escape) {
            if (event.isAutoRepeat) return
            if (editingControl) backFromEdit(editingControl)
            else goUp(control)
            return
        }
        if (control && editingControl === control) {
            if (enter) {
                if (!event.isAutoRepeat) {
                    if (kind === "number") {
                        editingControl = null
                        control.settingsSet(numberDraft)
                    } else if (kind === "choice") {
                        editingControl = null
                        control.activated(choiceDraft)
                    } else {
                        control.editingFinished()
                    }
                }
            } else if (kind === "number" && direction) {
                const step = (up || right) ? control.stepSize : -control.stepSize
                numberDraft = Math.max(control.from, Math.min(control.to, numberDraft + step))
            } else if (kind === "choice" && direction) {
                choiceDraft = Math.max(0, Math.min(control.count - 1, choiceDraft + direction))
            } else {
                event.accepted = false
            }
            return
        }
        if (enter) {
            if (event.isAutoRepeat) return
            if (!control) focusCategory()
            else if (kind === "number") {
                numberDraft = control.value
                editingControl = control
            } else if (kind === "choice" && control.count > 0) {
                choiceDraft = Math.max(0, control.currentIndex)
                editingControl = control
            } else if (kind === "text") beginText(control, true)
            else if (kind === "switch") control.settingsSet(!control.checked)
            else if (kind === "rotation") focusItem(targets(rotationList.currentItem)[0])
            else if (kind !== "choice" && kind !== "facts") control.clicked()
            return
        }
        if (!direction) {
            event.accepted = false
            return
        }
        if (!control) {
            focusCategory()
            return
        }
        if (kind === "category") {
            if (right) control.clicked()
            else if (!left) moveFocus(targets(navigation), control, direction)
        } else if (kind === "rotation") {
            if (left) focusCategory()
            else if (right || (down && control.currentIndex === control.count - 1))
                moveFocus(targets(content), control, 1)
            else if (control.count > 0)
                selectRotation(Math.max(0, Math.min(control.count - 1, control.currentIndex + direction)))
        } else if (contains(rotationList, control)) {
            if (up || down) selectRotation(rotationList.currentIndex + direction, control.settingsKeyId)
            else moveFocus(targets(rotationList.currentItem), control, direction)
        } else if (kind !== "facts" || left || right || !control.scrollFacts(direction)) {
            moveFocus(targets(content), control, direction)
        }
    }
    function moveFocus(options, control, direction) {
        focusItem(options[options.indexOf(control) + direction])
    }
    function selectRotation(index, settingsKeyId = "") {
        if (index < 0 || index >= rotationList.count) return
        rotationList.currentIndex = index
        rotationList.positionViewAtIndex(index, ListView.Contain)
        if (settingsKeyId) {
            const row = targets(rotationList.currentItem)
            focusItem(row.find(item => item.settingsKeyId === settingsKeyId) || row[0] || rotationList)
        }
    }
    function restoreRotation(index, settingsKeyId) {
        Qt.callLater(() => {
            if (!rotationList.visible) return
            rotationList.forceLayout()
            selectRotation(index, settingsKeyId)
        })
    }

    Keys.onPressed: event => handleKey(event, null)

    function suspendKeyboard() {
        if (editingControl) backFromEdit(editingControl)
        if (resetPrompt && resetPrompt.visible) resetPrompt.close()
        if (discardPrompt && discardPrompt.visible) {
            afterDiscard = null
            discardPrompt.close()
        }
        if (operationPane) operationPane.closeConfirmation()
    }

    function resumeKeyboard() {
        if (!visible || !enabled) return
        if (confirmationPage) showCasePrompt()
        else focusCategory()
    }

    onVisibleChanged: {
        if (visible) Qt.callLater(resumeKeyboard)
        else {
            pageHistory = []
            suspendKeyboard()
        }
    }
    onEnabledChanged: {
        if (enabled) Qt.callLater(resumeKeyboard)
        else suspendKeyboard()
    }

    function read(key) {
        return Object.prototype.hasOwnProperty.call(edits, key) ? edits[key] : saved[key]
    }
    function change(key, value) {
        const next = Object.assign({}, edits)
        if (JSON.stringify(saved[key]) === JSON.stringify(value)) delete next[key]
        else next[key] = value
        edits = next
        if (!awaitingSettingsSave) saveResult = ""
    }
    function changeRotation(index, key, value, control) {
        const row = rotationRows[index]
        if (!row) return
        if (key === "enabled" && !value && !rotationRows.some(other => other.sceneId !== row.sceneId && other.enabled))
            return
        const next = rotation.map(item => Object.assign({}, item))
        next.find(item => item.sceneId === row.sceneId)[key] = value
        const focusedKey = control.activeFocus ? control.settingsKeyId : ""
        change("rotation", next)
        if (focusedKey) restoreRotation(index, focusedKey)
    }
    function moveRotation(index, shift, control) {
        const other = index + shift
        if (!rotationRows[index] || !rotationRows[other]) return
        const next = rotation.slice()
        const from = next.findIndex(row => row.sceneId === rotationRows[index].sceneId)
        const to = next.findIndex(row => row.sceneId === rotationRows[other].sceneId)
        const row = next[from]
        next[from] = next[to]
        next[to] = row
        const focusedKey = control.activeFocus ? control.settingsKeyId : ""
        change("rotation", next)
        if (focusedKey) restoreRotation(other, focusedKey)
    }
    function persist() {
        if (dirty) requestSettingsSave(edits)
    }
    function requestSettingsSave(patch) {
        if (pending || !available) return false
        awaitingSettingsSave = true
        if (sceneState.updateSettings(patch)) return true
        awaitingSettingsSave = false
        return false
    }
    function leave(origin = null) {
        exitWithConfirmation(() => dismissed(), origin)
    }
    function exitWithConfirmation(action, origin = null) {
        if (pending) return
        if (!hasChanges) {
            action()
            return
        }
        afterDiscard = action
        discardPrompt.ask(origin || pane.Window.window.activeFocusItem)
    }
    function discardChanges() {
        pane.edits = ({})
        pane.saveResult = ""
        themePanel.discard()
    }
    Connections {
        target: sceneState
        function onSettingsResultChanged() {
            if (!pane.awaitingSettingsSave) return
            pane.saveResult = sceneState.settingsResult
            if (pane.saveResult !== "saving") {
                pane.awaitingSettingsSave = false
                if (pane.saveResult === "saved") pane.edits = ({})
            }
        }
    }

    component Caption: Text {
        color: pane.paletteTokens.ink
        font.family: "Noto Sans CJK JP"
        font.pixelSize: 20
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }
    component Rule: Rectangle {
        Layout.fillWidth: true
        height: 1
        color: pane.paletteTokens.rule
    }
    component FocusOutline: Rectangle {
        property bool editing: false
        anchors.fill: parent
        z: 1
        color: "transparent"
        radius: 4
        border.color: editing ? pane.paletteTokens.accent : pane.paletteTokens.settings
        border.width: editing ? 3 : 2
        visible: parent.activeFocus
    }
    component SettingSwitch: Switch {
        id: control
        font.pixelSize: 21
        font.family: "Manrope"
        readonly property string settingsKey: "switch"
        property string settingsKeyId: ""
        signal settingsSet(bool value)
        onToggled: settingsSet(checked)
        activeFocusOnTab: true
        Keys.onPressed: event => pane.handleKey(event, control)
        spacing: 14
        indicator: Rectangle {
            implicitWidth: 48
            implicitHeight: 28
            x: control.mirrored ? control.width - width : 0
            y: (control.height - height) / 2
            radius: height / 2
            color: control.checked ? pane.paletteTokens.settings : pane.paletteTokens.surface
            border.width: control.activeFocus ? 2 : 1
            border.color: control.activeFocus ? pane.paletteTokens.settings : pane.paletteTokens.control
            Rectangle {
                x: control.checked ? parent.width - width - 3 : 3
                y: 3
                width: 20
                height: 20
                radius: 10
                color: control.checked ? pane.paletteTokens.onAccent : pane.paletteTokens.muted
                Behavior on x { NumberAnimation { duration: 120 } }
            }
        }
        FocusOutline {}
    }
    component SettingNumber: SpinBox {
        id: control
        font.pixelSize: 20
        font.family: "Manrope"
        implicitWidth: 186
        readonly property string settingsKey: "number"
        property string settingsKeyId: ""
        required property int settingsValue
        signal settingsSet(int value)
        value: pane.editingControl === control ? pane.numberDraft : settingsValue
        onValueModified: settingsSet(value)
        onActiveFocusChanged: if (!activeFocus && pane.editingControl === control) pane.editingControl = null
        activeFocusOnTab: true
        Keys.onPressed: event => pane.handleKey(event, control)
        background: Rectangle {
            radius: 3
            color: pane.paletteTokens.surface
            border.width: control.activeFocus ? 2 : 1
            border.color: control.activeFocus ? pane.paletteTokens.settings : pane.paletteTokens.control
        }
        FocusOutline { editing: pane.editingControl === control }
    }
    component SettingText: TextField {
        id: control
        font.pixelSize: 20
        font.family: "Manrope"
        background: Rectangle {
            color: pane.paletteTokens.surface
            border.color: pane.paletteTokens.control
            radius: 6
            implicitHeight: 44
        }
        readonly property string settingsKey: "text"
        required property string settingsText
        text: settingsText
        readOnly: pane.editingControl !== control
        Keys.onPressed: event => pane.handleKey(event, control)
        onPressed: pane.beginText(control, false)
        onEditingFinished: pane.finishText(control)
        FocusOutline { editing: pane.editingControl === control }
    }
    component SettingChoice: ComboBox {
        id: control
        font.pixelSize: 20
        font.family: "Manrope"
        readonly property string settingsKey: "choice"
        displayText: pane.editingControl === control ? textAt(pane.choiceDraft) : currentText
        onActiveFocusChanged: if (!activeFocus && pane.editingControl === control) pane.editingControl = null
        Keys.onPressed: event => pane.handleKey(event, control)
        implicitHeight: 46
        contentItem: Caption {
            leftPadding: 12
            rightPadding: 32
            text: control.displayText
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: 3
            color: pane.paletteTokens.surface
            border.width: control.activeFocus ? 2 : 1
            border.color: control.activeFocus ? pane.paletteTokens.settings : pane.paletteTokens.control
        }
        indicator: Caption {
            x: control.width - width - 12
            y: (control.height - height) / 2
            text: "⌄"
            color: control.activeFocus ? pane.paletteTokens.settings : pane.paletteTokens.muted
            font.pixelSize: 22
        }
        FocusOutline { editing: pane.editingControl === control }
    }

    component Action: Button {
        id: button
        property bool selected: false
        property bool primary: false
        property string settingsKey: "button"
        property string settingsKeyId: ""
        Keys.onPressed: event => pane.handleKey(event, button)
        padding: 12
        implicitHeight: button.settingsKey === "category" ? 54 : 60
        activeFocusOnTab: true
        contentItem: RowLayout {
            spacing: 10
            Caption {
                Layout.fillWidth: true
                text: button.text
                color: button.primary ? (button.enabled ? pane.paletteTokens.onAccent : pane.paletteTokens.muted) : button.selected ? pane.paletteTokens.settings :
                    button.enabled ? pane.paletteTokens.ink : pane.paletteTokens.muted
                font.pixelSize: 21
                font.bold: button.selected
                verticalAlignment: Text.AlignVCenter
                horizontalAlignment: button.settingsKey === "category" ? Text.AlignLeft : Text.AlignHCenter
            }
            Caption {
                visible: button.selected
                text: "›"
                color: pane.paletteTokens.settings
                font.pixelSize: 23
                horizontalAlignment: Text.AlignHCenter
            }
        }
        background: Rectangle {
            radius: 8
            color: button.primary ? (button.enabled ? pane.paletteTokens.settings : pane.paletteTokens.surface) :
                button.down || button.selected ? pane.paletteTokens.surface : "transparent"
            border.color: button.activeFocus ? pane.paletteTokens.settings :
                button.primary && button.enabled ? pane.paletteTokens.settings : "transparent"
            border.width: button.activeFocus || button.primary ? 1 : 0
            Rectangle {
                x: 1
                y: 8
                width: button.selected ? 3 : 0
                height: parent.height - 16
                radius: 2
                color: pane.paletteTokens.settings
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: Math.max(0, (pane.width - 1460) / 2)
        anchors.rightMargin: anchors.leftMargin
        anchors.bottomMargin: 16
        spacing: 0

        RowLayout {
            id: pageHeader
            visible: !pane.confirmationPage
            Layout.fillWidth: true
            Layout.preferredHeight: 66
            Layout.minimumHeight: 58
            spacing: 18
            Caption {
                Layout.fillWidth: true
                text: pane.routes[pane.caseId]?.title || pane.categoryTitle(pane.caseId)
                font.pixelSize: 34
                font.weight: Font.Medium
                elide: Text.ElideRight
            }
            Caption {
                visible: pane.rotationPage
                text: "有効 " + (pane.available ? pane.rotationRows.filter(row => row.enabled === true).length : "—")
                    + " / " + pane.rotationRows.length
                color: pane.paletteTokens.muted
                font.pixelSize: 24
            }
            Rectangle {
                visible: pane.dirty
                Layout.preferredHeight: 34
                Layout.preferredWidth: dirtyHeaderLabel.implicitWidth + 22
                radius: 2
                color: pane.paletteTokens.surface
                border.width: 1
                border.color: pane.paletteTokens.settings
                Caption {
                    id: dirtyHeaderLabel
                    anchors.centerIn: parent
                    text: "未保存 · " + Object.keys(pane.edits).length + "項目"
                    color: pane.paletteTokens.settings
                    font.pixelSize: 16
                    font.bold: true
                }
            }
            Caption {
                text: sceneState.time
                font.family: "Manrope"
                font.pixelSize: 27
                color: pane.paletteTokens.ink
                Accessible.name: "現在時刻 " + sceneState.time
            }
            Caption {
                text: sceneState.zone
                font.family: "Manrope"
                font.pixelSize: 19
                color: pane.paletteTokens.muted
            }
        }
        Rule { visible: !pane.confirmationPage }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.topMargin: 14
            spacing: 27

        ColumnLayout {
            id: navigation
            visible: !pane.standalone
            Layout.fillHeight: true
            Layout.preferredWidth: Math.max(250, Math.min(320, pane.width * 0.21))
            Layout.minimumWidth: 228
            Layout.maximumWidth: 330
            spacing: 10
            Caption {
                Layout.fillWidth: true
                text: pane.editingControl ? (pane.editingControl.settingsKey === "text" ? "Enter で確定 · Esc で取り消す" :
                    "矢印で変更 · Enter で確定\nEsc で取り消す") :
                    rotationList.activeFocus ? "↑↓ で行を選択 · Enter で編集\n→ で保存・破棄へ" :
                    "矢印で移動 · Enter で決定\nEsc で一段戻る"
                color: pane.paletteTokens.muted
                font.pixelSize: 16
            }
            Flickable {
                id: categoryScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: width
                contentHeight: categoryRows.implicitHeight + 8
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; width: 8 }
                ColumnLayout {
                    id: categoryRows
                    width: categoryScroll.width - 10
                    spacing: 16
                    Repeater {
                        model: pane.categoryGroups
                        ColumnLayout {
                            required property var modelData
                            Layout.fillWidth: true
                            spacing: 2
                            Caption {
                                Layout.fillWidth: true
                                text: parent.modelData.title
                                color: pane.paletteTokens.muted
                                font.pixelSize: 19
                                font.bold: true
                                topPadding: 8
                                leftPadding: 8
                            }
                            Repeater {
                                model: parent.modelData.items
                                Action {
                                    id: categoryButton
                                    required property var modelData
                                    objectName: "settingsNavigation." + modelData[0]
                                    settingsKey: "category"
                                    Layout.fillWidth: true
                                    text: modelData[1]
                                    selected: objectName === pane.categoryName(pane.caseId)
                                    Accessible.name: modelData[1]
                                    Accessible.description: selected ? "選択中" : "設定カテゴリ"
                                    onClicked: pane.enterCategory(categoryButton, modelData[0])
                                }
                            }
                        }
                    }
                }
            }
            Action {
                id: returnButton
                objectName: "settingsNavigation.return"
                settingsKey: "category"
                text: "ダッシュボードへ戻る"
                onClicked: pane.leave(returnButton)
            }
        }
        Rectangle { visible: !pane.standalone; Layout.fillHeight: true; width: 1; color: pane.paletteTokens.rule }
        ColumnLayout {
            id: content
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumWidth: 0
            spacing: 14

            RowLayout {
                id: contentHeader
                visible: false
                Layout.fillWidth: true
                Layout.preferredHeight: 58
                spacing: 12
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Caption {
                        text: pane.categoryTitle(pane.caseId)
                        font.pixelSize: 25
                        font.bold: true
                    }
                    Caption {
                        text: pane.operation ? "端末の状態と操作" : "設定値は保存後に反映されます"
                        color: pane.paletteTokens.muted
                        font.pixelSize: 16
                    }
                }
                Rectangle {
                    visible: pane.dirty
                    Layout.preferredHeight: 32
                    Layout.preferredWidth: dirtyLabel.implicitWidth + 22
                    radius: 16
                    color: pane.paletteTokens.surface
                    border.width: 1
                    border.color: pane.paletteTokens.settings
                    Caption {
                        id: dirtyLabel
                        anchors.centerIn: parent
                        text: "未保存 · " + Object.keys(pane.edits).length + "項目"
                        color: pane.paletteTokens.settings
                        font.pixelSize: 16
                        font.bold: true
                    }
                }
            }

            ThemePanel {
                id: themePanel
                keyboard: pane
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: pane.appearance
                paletteTokens: pane.paletteTokens
                onDismissed: origin => pane.leave(origin)
            }
            Rule { visible: pane.appearance }
            RowLayout {
                Layout.fillWidth: true
                visible: pane.appearance
                spacing: 18
                Caption { text: "夜間時計"; font.pixelSize: 24; font.bold: true }
                SettingSwitch {
                    objectName: "setting.nightEnabled"
                    checked: pane.read("nightEnabled") === true
                    enabled: pane.available && !pane.pending
                    Accessible.name: "夜間時計"
                    onSettingsSet: value => pane.change("nightEnabled", value)
                }
                Caption { text: "開始 / 終了"; color: pane.paletteTokens.muted; font.pixelSize: 21 }
                Repeater {
                    model: [["nightStart", "夜間開始"], ["nightEnd", "夜間終了"]]
                    SettingText {
                        required property var modelData
                        objectName: "setting." + modelData[0]
                        Layout.preferredWidth: 108
                        Layout.preferredHeight: 50
                        font.pixelSize: 23
                        settingsText: pane.read(modelData[0]) || ""
                        enabled: pane.available && !pane.pending && pane.read("nightEnabled") === true
                        maximumLength: 5
                        placeholderText: modelData[1]
                        Accessible.name: modelData[1]
                        onEditingFinished: pane.change(modelData[0], text)
                    }
                }
                Action {
                    objectName: "settings.night.save"
                    text: "夜間設定を保存"
                    primary: true
                    enabled: pane.dirty && pane.available && !pane.pending
                    onClicked: pane.persist()
                }
            }
            Rule { visible: pane.appearance }
            RowLayout {
                Layout.fillWidth: true
                visible: pane.appearance
                spacing: 16
                Layout.bottomMargin: 4
                Action {
                    id: resetButton
                    objectName: "settings.reset"
                    text: "初期設定に戻す"
                    enabled: pane.available && !pane.pending
                    onClicked: resetPrompt.ask(resetButton)
                }
                Action {
                    id: displayButton
                    objectName: "settings.display"
                    text: "ディスプレイ"
                    onClicked: pane.enterPage("linux-display", displayButton)
                }
            }

            ListView {
                id: rotationList
                objectName: "rotationList"
                readonly property string settingsKey: "rotation"
                Accessible.name: "巡回シーン"
                activeFocusOnTab: true
                keyNavigationEnabled: false
                Keys.onPressed: event => pane.handleKey(event, rotationList)
                Item { id: rotationCursor; parent: rotationList }
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded; active: true }
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: pane.rotationPage
                clip: true
                model: pane.rotationRows
                delegate: Item {
                    id: entry
                    required property var modelData
                    required property int index
                    readonly property int rotationRowIndex: index
                    width: rotationList.width - 16
                    height: Math.max(rotationList.height / 11, rowTitle.implicitHeight + 16)
                    Rectangle {
                        anchors.fill: parent
                        color: "transparent"
                        border.color: pane.paletteTokens.settings
                        border.width: 2
                        visible: entry.ListView.isCurrentItem && rotationList.activeFocus
                    }
                    RowLayout {
                        anchors.fill: parent
                        Caption {
                            id: rowTitle
                            Layout.fillWidth: true
                            text: pane.routes[entry.modelData.sceneId]?.title || entry.modelData.sceneId
                        }
                        SettingSwitch {
                            id: rotationEnabled
                            settingsKeyId: "enabled"
                            objectName: "rotation.enabled." + entry.modelData.sceneId
                            Accessible.name: pane.routes[entry.modelData.sceneId]?.title || entry.modelData.sceneId
                            enabled: pane.available && !pane.pending
                            checked: entry.modelData.enabled === true
                            onSettingsSet: value => pane.changeRotation(entry.index, "enabled", value, rotationEnabled)
                        }
                        SettingNumber {
                            id: rotationSeconds
                            settingsKeyId: "seconds"
                            objectName: "rotation.seconds." + entry.modelData.sceneId
                            Accessible.name: "表示秒数"
                            from: 5; to: 86400; stepSize: 5
                            settingsValue: entry.modelData.seconds || 30
                            enabled: pane.available && !pane.pending
                            onSettingsSet: value => pane.changeRotation(entry.index, "seconds", value, rotationSeconds)
                        }
                        Caption { text: "秒"; color: pane.paletteTokens.muted }
                        Action {
                            id: rotationUp
                            settingsKeyId: "up"
                            objectName: "rotation.up." + entry.modelData.sceneId
                            text: "↑"
                            enabled: pane.available && !pane.pending && entry.index > 0
                            onClicked: pane.moveRotation(entry.index, -1, rotationUp)
                            Accessible.name: "上へ移動"
                        }
                        Action {
                            id: rotationDown
                            settingsKeyId: "down"
                            objectName: "rotation.down." + entry.modelData.sceneId
                            text: "↓"
                            enabled: pane.available && !pane.pending && entry.index + 1 < rotationList.count
                            onClicked: pane.moveRotation(entry.index, 1, rotationDown)
                            Accessible.name: "下へ移動"
                        }
                    }
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: pane.paletteTokens.rule }
                }
            }

            OperationPane {
                id: operationPane
                keyboard: pane
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: pane.operation
                caseId: pane.caseId
                snapshot: pane.snapshot
                paletteTokens: pane.paletteTokens
                onOpened: (target, origin) => pane.enterPage(target, origin)
            }
            Flickable {
                id: generalScroll
                objectName: "settings.general.scroll"
                Layout.fillWidth: true
                Layout.fillHeight: true
                visible: !pane.appearance && !pane.rotationPage && !pane.operation && !pane.standalone
                contentWidth: width
                contentHeight: generalRows.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                ScrollBar.vertical: ScrollBar {}
                ColumnLayout {
                    id: generalRows
                    width: generalScroll.width - 10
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
                            Layout.minimumHeight: 64
                            Caption { Layout.fillWidth: true; text: field.modelData[1]; font.pixelSize: 22 }
                                SettingSwitch {
                                    objectName: "setting." + field.key
                                    visible: field.type === "bool"
                                    enabled: field.canEdit
                                    checked: field.value === true
                                    onSettingsSet: value => pane.change(field.key, value)
                                    Accessible.name: field.modelData[1]
                                }
                                SettingNumber {
                                    objectName: "setting." + field.key
                                    visible: field.type === "volume" || field.type === "threshold" || field.type === "range"
                                    enabled: field.canEdit
                                    from: field.type === "range" ? field.modelData[3][0] : 0
                                    to: field.type === "threshold" ? 9 : field.type === "range" ? field.modelData[3][1] : 100
                                    textFromValue: function(value) { return field.type === "threshold" ? ["使用しない", "1", "2", "3", "4", "5弱", "5強", "6弱", "6強", "7"][value] : String(value) }
                                    settingsValue: typeof field.value === "number" ? field.value : 0
                                    onSettingsSet: value => pane.change(field.key, value)
                                    Accessible.name: field.modelData[1]
                                }
                                SettingText {
                                    objectName: "setting." + field.key
                                    Layout.preferredWidth: 260
                                    visible: field.type === "text"
                                    enabled: field.canEdit
                                    settingsText: typeof field.value === "string" ? field.value : ""
                                    onEditingFinished: pane.change(field.key, text)
                                    Accessible.name: field.modelData[1]
                                }
                                SettingChoice {
                                    id: choices
                                    objectName: "setting." + field.key
                                    Layout.preferredWidth: 270
                                    visible: field.type === "choice"
                                    enabled: field.canEdit
                                    model: (field.modelData[3] || []).map(option => option[1])
                                    currentIndex: (field.modelData[3] || []).findIndex(option => option[0] === field.value)
                                    onActivated: index => pane.change(field.key, field.modelData[3][index][0])
                                    Accessible.name: field.modelData[1]
                                }
                            }
                            Rule {}
                        }
                    }
                    Repeater {
                        model: pane.caseId === "settings-13" ? pane.providers : []
                        SettingSwitch {
                            required property int index
                            required property string modelData
                            objectName: "setting.galleryProviders." + index
                            text: modelData
                            enabled: pane.available && !pane.pending && typeof pane.read("galleryProviders") === "number"
                            checked: typeof pane.read("galleryProviders") === "number" &&
                                (pane.read("galleryProviders") & (1 << index)) !== 0
                            onSettingsSet: value => {
                                const mask = pane.read("galleryProviders")
                                const flag = 1 << index
                                pane.change("galleryProviders", value ? mask | flag : mask & ~flag)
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
                            Layout.minimumHeight: 68
                            Caption { Layout.fillWidth: true; text: modelData[0]; font.pixelSize: 22 }
                            Caption { Layout.preferredWidth: Math.min(490, generalScroll.width * 0.52); text: modelData[1]; color: pane.paletteTokens.muted; font.pixelSize: 21 }
                            }
                            Rule {}
                        }
                    }
                    Repeater {
                        model: ((pane.routes[pane.caseId] || {}).targets || []).filter(target =>
                            !["settings-saved", "settings-discard", pane.caseId].includes(target))
                        Action {
                            id: linkedAction
                            required property string modelData
                            objectName: "settings.link." + modelData
                            visible: !!pane.routes[modelData]
                            text: pane.routes[modelData] ? pane.routes[modelData].title : ""
                            onClicked: pane.enterPage(modelData, linkedAction)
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
                Layout.fillWidth: true
                visible: !pane.standalone && pane.resultMessage.length > 0
                text: pane.resultMessage
                color: pane.result === "saved" ? pane.paletteTokens.settings : pane.paletteTokens.gold
                font.pixelSize: 26
                Accessible.role: Accessible.StatusBar
            }
            ColumnLayout {
                visible: pane.savedPage
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 18

                Item { Layout.fillHeight: true; Layout.preferredHeight: 1 }
                Caption {
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: pane.resultMessage || "保存結果を確認できません"
                    font.pixelSize: 56
                    font.weight: Font.Medium
                    Accessible.role: Accessible.StatusBar
                }
                Caption {
                    visible: pane.result === "saved"
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: "反映された設定で表示を続けます。"
                    color: pane.paletteTokens.muted
                    font.pixelSize: 27
                }
                Item { Layout.fillHeight: true; Layout.preferredHeight: 2 }
                Rule {}
                RowLayout {
                    Layout.fillWidth: true
                    Action {
                        id: savedBack
                        objectName: "settings.link.settings-12"
                        text: "設定に戻る"
                        onClicked: pane.enterPage("settings-12", savedBack)
                    }
                    Item { Layout.fillWidth: true }
                    Action {
                        id: savedClose
                        text: "閉じる"
                        onClicked: pane.leave(savedClose)
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                visible: pane.operation && pane.standalone
                Action {
                    id: standaloneBack
                    text: "戻る · Esc"
                    onClicked: pane.goUp(standaloneBack)
                }
            }
            RowLayout {
                Layout.fillWidth: true
                visible: !pane.appearance && !pane.operation && !pane.standalone
                spacing: 12
                Caption {
                    Layout.fillWidth: true
                    text: pane.dirty ? "未保存の変更" : pane.resultMessage ? "" : "変更はありません"
                    color: pane.dirty ? pane.paletteTokens.gold : pane.paletteTokens.muted
                    font.pixelSize: 16
                    Accessible.role: Accessible.StatusBar
                }
                Action {
                    id: discardButton
                    objectName: "settings.discard"
                    text: "変更を破棄"
                    enabled: pane.dirty && !pane.pending
                    onClicked: {
                        pane.afterDiscard = () => pane.focusContent()
                        discardPrompt.ask(discardButton)
                    }
                }
                Action {
                    objectName: "settings.save"
                    text: "変更を保存"
                    primary: true
                    enabled: pane.dirty && pane.available && !pane.pending
                    onClicked: pane.persist()
                }
            }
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

    function showCasePrompt() {
        if (!visible || !enabled) return
        const prompt = caseId === "settings-reset" ? resetPrompt
            : caseId === "settings-discard" ? discardPrompt : null
        if (prompt && !prompt.visible) prompt.ask(pane.Window.window?.activeFocusItem || null)
    }

    function finishConfirmationPage() {
        if (!visible || !enabled || !confirmationPage) return
        pane.opened(pane.routes[pane.caseId]?.back || "settings-12")
        Qt.callLater(focusCategory)
    }

    onCaseIdChanged: {
        Qt.callLater(showCasePrompt)
        if (standalone && !confirmationPage) Qt.callLater(focusContent)
    }
    Component.onCompleted: Qt.callLater(resumeKeyboard)
    SettingsConfirmation {
        id: resetPrompt
        objectName: "settings.resetPrompt"
        parent: pane.Overlay.overlay
        expanded: true
        title: "初期設定に戻しますか？"
        detail: "表示・巡回・通知の設定を初期値に戻します。"
        confirmText: "初期設定に戻す"
        paletteTokens: pane.paletteTokens
        onAccepted: {
            if (pane.requestSettingsSave({reset: true})) {
                themePanel.discard()
                pane.focusContent()
            }
            pane.finishConfirmationPage()
        }
        onRejected: pane.finishConfirmationPage()
    }
    SettingsConfirmation {
        id: discardPrompt
        objectName: "settings.discardPrompt"
        parent: pane.Overlay.overlay
        expanded: true
        title: "変更を破棄しますか？"
        detail: "保存していない変更を取り消します。"
        confirmText: "変更を破棄"
        paletteTokens: pane.paletteTokens
        onAccepted: {
            pane.discardChanges()
            if (pane.afterDiscard) pane.afterDiscard()
            pane.afterDiscard = null
            pane.finishConfirmationPage()
        }
        onRejected: {
            pane.afterDiscard = null
            pane.finishConfirmationPage()
        }
    }
}
