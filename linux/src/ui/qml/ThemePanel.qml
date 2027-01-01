import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: panel
    required property var paletteTokens
    required property Item keyboard
    signal dismissed(Item origin)
    signal saved()
    property bool hasSaved: false
    property bool previewDirty: false

    function discard() {
        themeController.discard()
        previewDirty = false
        hasSaved = false
    }

    function apply(mode, method, day, night) {
        hasSaved = false
        const changed = mode !== themeController.mode || method !== themeController.method
            || day !== themeController.lightStart || night !== themeController.darkStart
        const applied = themeController.preview(mode, method, day, night)
        previewDirty = previewDirty || changed
        return applied
    }

    function commit() {
        if (apply(themeController.mode, themeController.method, dayField.text, nightField.text)
                && themeController.save()) {
            if (!freezeRotation && sceneState.connected)
                sceneState.updateSettings({themeMode: themeController.mode})
            hasSaved = true
            previewDirty = false
            saved()
        }
    }

    component Caption: Text {
        color: panel.paletteTokens.ink
        font.family: "Noto Sans CJK JP"
        font.pixelSize: 18
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }

    component SettingButton: Button {
        id: settingButton
        property bool primary: false
        readonly property string settingsKey: "button"
        activeFocusOnTab: true
        Keys.onPressed: event => panel.keyboard.handleKey(event, settingButton)
        implicitWidth: primary ? 182 : 164
        implicitHeight: 46
        background: Rectangle {
            radius: 9
            color: settingButton.primary && settingButton.enabled ? panel.paletteTokens.settings :
                settingButton.down ? panel.paletteTokens.rule : panel.paletteTokens.surface
            border.width: settingButton.activeFocus || !settingButton.primary ? 2 : 1
            border.color: settingButton.activeFocus ? panel.paletteTokens.settings : panel.paletteTokens.control
        }
        contentItem: Caption {
            text: settingButton.text
            color: settingButton.primary ? (settingButton.enabled ? panel.paletteTokens.onAccent : panel.paletteTokens.muted) : panel.paletteTokens.ink
            font.bold: settingButton.primary
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    component TimeField: TextField {
        id: control
        readonly property string settingsKey: "text"
        required property string settingsText
        text: settingsText
        readOnly: panel.keyboard.editingControl !== control
        Keys.onPressed: event => panel.keyboard.handleKey(event, control)
        onPressed: panel.keyboard.beginText(control, false)
        color: panel.paletteTokens.ink
        font.pixelSize: 23
        font.family: "Manrope"
        inputMethodHints: Qt.ImhTime
        maximumLength: 5
        background: Rectangle {
            radius: 6
            color: panel.paletteTokens.surface
            border.width: panel.keyboard.editingControl === control ? 3 : parent.activeFocus ? 2 : 1
            border.color: panel.keyboard.editingControl === control ? panel.paletteTokens.accent :
                parent.activeFocus ? panel.paletteTokens.settings : panel.paletteTokens.control
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 12

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 3
            Caption {
                text: "画面と外観"
                font.pixelSize: 29
                font.bold: true
            }
            Caption {
                text: "テーマ、切替時刻、夜間時計を設定します"
                color: panel.paletteTokens.muted
                font.pixelSize: 19
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 72
            Layout.maximumHeight: 72
            spacing: 10
            Repeater {
                model: [
                    {mode: "dark", label: "ダーク"},
                    {mode: "light", label: "ライト"},
                    {mode: "auto", label: "自動"}
                ]
                Button {
                    id: option
                    required property var modelData
                    readonly property string settingsKey: "button"
                    readonly property bool selected: themeController.mode === modelData.mode
                    objectName: "theme.mode." + modelData.mode
                    activeFocusOnTab: true
                    Keys.onPressed: event => panel.keyboard.handleKey(event, option)
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumWidth: 0
                    Layout.preferredWidth: 1
                    background: Rectangle {
                        color: option.selected || option.down ? panel.paletteTokens.surface : "transparent"
                        border.width: option.activeFocus ? 2 : 0
                        border.color: panel.paletteTokens.settings
                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: option.selected ? 3 : 1
                            color: option.selected ? panel.paletteTokens.settings : panel.paletteTokens.rule
                        }
                    }
                    contentItem: Caption {
                        text: (option.selected ? "✓  " : "") + option.modelData.label
                        font.pixelSize: 24
                        color: option.selected ? panel.paletteTokens.settings : panel.paletteTokens.ink
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                    }
                    Accessible.name: modelData.label + (selected ? "、選択中" : "")
                    onClicked: panel.apply(modelData.mode, themeController.method, dayField.text, nightField.text)
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 18

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 550
                spacing: 10
                Caption {
                    text: "自動切替の方法"
                    font.bold: true
                }
                Caption {
                    Layout.fillWidth: true
                    visible: themeController.mode !== "auto"
                    text: "時間帯でテーマを切り替える場合は「自動」を選びます。現在は「" +
                        (themeController.mode === "dark" ? "ダーク" : "ライト") + "」を終日表示します。"
                    color: panel.paletteTokens.muted
                    font.pixelSize: 20
                }
                ComboBox {
                    id: methodPicker
                    objectName: "theme.method"
                    readonly property string settingsKey: "choice"
                    Keys.onPressed: event => panel.keyboard.handleKey(event, methodPicker)
                    displayText: panel.keyboard.editingControl === methodPicker
                        ? textAt(panel.keyboard.choiceDraft) : currentText
                    onActiveFocusChanged: if (!activeFocus && panel.keyboard.editingControl === methodPicker)
                        panel.keyboard.editingControl = null
                    Layout.fillWidth: true
                    Layout.preferredHeight: 48
                    visible: themeController.mode === "auto"
                    model: ["日の出・日の入り", "指定時刻"]
                    currentIndex: themeController.method === "schedule" ? 1 : 0
                    contentItem: Caption {
                        text: methodPicker.displayText
                        leftPadding: 12
                        verticalAlignment: Text.AlignVCenter
                    }
                    background: Rectangle {
                        radius: 7
                        color: panel.paletteTokens.surface
                        border.width: panel.keyboard.editingControl === methodPicker ? 3 : methodPicker.activeFocus ? 2 : 1
                        border.color: panel.keyboard.editingControl === methodPicker ? panel.paletteTokens.accent :
                            methodPicker.activeFocus ? panel.paletteTokens.settings : panel.paletteTokens.control
                    }
                    onActivated: index => panel.apply(themeController.mode, index === 1 ? "schedule" : "solar",
                                                       dayField.text, nightField.text)
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: themeController.mode === "auto"
                    spacing: 14
                    ColumnLayout {
                        Layout.fillWidth: true
                        Caption { text: "昼開始"; color: panel.paletteTokens.ink; font.pixelSize: 19; font.bold: true }
                        TimeField {
                            id: dayField
                            Layout.fillWidth: true
                            Layout.preferredHeight: 43
                            objectName: "theme.lightStart"
                            settingsText: themeController.lightStart
                            enabled: themeController.mode === "auto"
                            Accessible.name: "昼開始"
                            onEditingFinished: {
                                if (panel.keyboard.editingControl !== dayField) return
                                panel.apply(themeController.mode, themeController.method, text, nightField.text)
                                panel.keyboard.finishText(dayField)
                            }
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        Caption { text: "夜開始"; color: panel.paletteTokens.ink; font.pixelSize: 19; font.bold: true }
                        TimeField {
                            id: nightField
                            Layout.fillWidth: true
                            Layout.preferredHeight: 43
                            objectName: "theme.darkStart"
                            settingsText: themeController.darkStart
                            enabled: themeController.mode === "auto"
                            Accessible.name: "夜開始"
                            onEditingFinished: {
                                if (panel.keyboard.editingControl !== nightField) return
                                panel.apply(themeController.mode, themeController.method, dayField.text, text)
                                panel.keyboard.finishText(nightField)
                            }
                        }
                    }
                }
                Caption {
                    text: (themeController.mode === "auto" ? "時刻の基準 · " : "現在の時刻 · ") + themeController.zone
                    color: panel.paletteTokens.ink
                    font.pixelSize: 19
                    font.bold: true
                }
                Item { Layout.fillHeight: true }
            }

            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 580
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 20
                    spacing: 10
                    Caption { text: "現在のテーマ"; color: panel.paletteTokens.ink; font.bold: true }
                    Caption {
                        text: themeController.effective
                        font.pixelSize: 40
                        font.bold: true
                    }
                    Caption {
                        Layout.fillWidth: true
                        text: themeController.reason
                        color: panel.paletteTokens.settings
                    }
                    Caption {
                        Layout.fillWidth: true
                        text: "次の切替 · " + (themeController.nextChange || "—")
                        color: panel.paletteTokens.muted
                    }
                    Rectangle { Layout.fillWidth: true; height: 1; color: panel.paletteTokens.rule }
                    Caption {
                        text: sceneState.time
                        color: panel.paletteTokens.ink
                        font.family: "Manrope"
                        font.pixelSize: 76
                        font.weight: Font.Medium
                        Accessible.name: "現在時刻 " + sceneState.time
                    }
                    Caption {
                        Layout.fillWidth: true
                        text: sceneState.date + "　·　" + sceneState.zone
                        color: panel.paletteTokens.muted
                        font.pixelSize: 21
                    }
                    Caption { text: "この画面の文字と色"; color: panel.paletteTokens.muted; font.pixelSize: 18 }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 20
                        Repeater {
                            model: [
                                {name: "文字", color: panel.paletteTokens.ink},
                                {name: "設定", color: panel.paletteTokens.settings},
                                {name: "注意", color: panel.paletteTokens.alert}
                            ]
                            RowLayout {
                                required property var modelData
                                spacing: 8
                                Rectangle { width: 28; height: 5; color: modelData.color }
                                Caption { text: modelData.name; color: panel.paletteTokens.muted; font.pixelSize: 18 }
                            }
                        }
                    }
                    Item { Layout.fillHeight: true }
                }
            }
        }

        Item {
            id: timeline
            Layout.fillWidth: true
            Layout.preferredHeight: 76
            readonly property var interval: themeController.interval
            readonly property bool autoMode: themeController.mode === "auto"
            Caption {
                text: timeline.autoMode ? (timeline.interval.solar ? "本日の日照時間" : "指定時刻の明暗") :
                      "終日　" + (themeController.mode === "light" ? "ライト" : "ダーク")
                color: panel.paletteTokens.muted
            }
            Rectangle {
                width: parent.width
                y: 33; height: 14
                color: themeController.mode === "light" ? "#dac294" : "#47545a"
                Repeater {
                    model: !timeline.autoMode ? [] : timeline.interval.start < timeline.interval.end ?
                        [[timeline.interval.start, timeline.interval.end]] : [[0, timeline.interval.end], [timeline.interval.start, 1]]
                    Rectangle {
                        required property var modelData
                        x: parent.width * modelData[0]
                        height: parent.height; width: parent.width * (modelData[1] - modelData[0])
                        color: "#dac294"
                    }
                }
                Rectangle {
                    visible: timeline.interval.now >= 0
                    x: (parent.width - 3) * timeline.interval.now
                    y: -7; height: 28; width: 3; color: panel.paletteTokens.ink
                }
            }
            Repeater {
                model: ["0時", "6時", "12時", "18時", "24時"]
                Caption {
                    required property int index
                    required property string modelData
                    x: (timeline.width - width) * index / 4
                    y: 55; color: panel.paletteTokens.muted; text: modelData; font.pixelSize: 16
                }
            }
        }
        Caption {
            Layout.fillWidth: true
            visible: themeController.error.length > 0
            text: themeController.error
            color: panel.paletteTokens.alert
        }
        Caption {
            Layout.fillWidth: true
            visible: panel.hasSaved || panel.previewDirty
            text: panel.previewDirty ? "未保存の変更があります。保存するか、破棄して戻ってください。" :
                "外観設定を保存しました"
            color: panel.previewDirty ? panel.paletteTokens.gold : panel.paletteTokens.settings
            font.pixelSize: 16
            Accessible.role: Accessible.StatusBar
        }
        RowLayout {
            spacing: 10
            SettingButton {
                objectName: "theme.save"
                text: "外観を保存"
                primary: true
                enabled: panel.previewDirty && !panel.keyboard.pending
                onClicked: {
                    panel.commit()
                    if (panel.hasSaved) cancelTheme.forceActiveFocus()
                }
            }
            SettingButton {
                id: cancelTheme
                objectName: "theme.cancel"
                text: panel.previewDirty ? "変更を破棄" : "戻る"
                onClicked: panel.dismissed(cancelTheme)
            }
        }
    }
}
