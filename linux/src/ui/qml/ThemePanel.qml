import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: panel
    required property var paletteTokens
    signal dismissed()
    signal saved()

    function apply(mode, method, day, night) {
        return themeController.preview(mode, method, day, night)
    }

    function commit() {
        if (apply(themeController.mode, themeController.method, dayField.text, nightField.text) &&
            themeController.save()) saved()
    }

    component Caption: Text {
        color: panel.paletteTokens.ink
        font.family: "Manrope"
        font.pixelSize: 18
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }

    component SettingButton: Button {
        id: settingButton
        implicitWidth: 160
        implicitHeight: 46
        background: Rectangle {
            radius: 7
            color: settingButton.down ? panel.paletteTokens.rule : panel.paletteTokens.surface
            border.width: settingButton.activeFocus ? 2 : 1
            border.color: settingButton.activeFocus ? panel.paletteTokens.settings : panel.paletteTokens.control
        }
        contentItem: Caption {
            text: settingButton.text
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    component TimeField: TextField {
        color: panel.paletteTokens.ink
        font.pixelSize: 23
        font.family: "Manrope"
        inputMethodHints: Qt.ImhTime
        maximumLength: 5
        background: Rectangle {
            radius: 6
            color: panel.paletteTokens.surface
            border.width: parent.activeFocus ? 2 : 1
            border.color: parent.activeFocus ? panel.paletteTokens.settings : panel.paletteTokens.control
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 20

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 144
            spacing: 14
            Repeater {
                model: [
                    {mode: "dark", label: "ダーク", desc: "固定 · 標準配色", swatch: "#101820", sample: "#1A2630"},
                    {mode: "light", label: "ライト", desc: "固定 · 明るい配色", swatch: "#F2F5F7", sample: "#E3EAF0"},
                    {mode: "auto", label: "自動", desc: "昼と夜を自動切替", swatch: "#1A2630", sample: "#E3EAF0"}
                ]
                Button {
                    id: card
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Accessible.name: modelData.label
                    checkable: true
                    checked: themeController.mode === modelData.mode
                    background: Rectangle {
                        radius: 13
                        color: panel.paletteTokens.surface
                        border.width: card.checked || card.activeFocus ? 3 : 1
                        border.color: card.checked || card.activeFocus ? panel.paletteTokens.settings : panel.paletteTokens.control
                    }
                    contentItem: RowLayout {
                        spacing: 16
                        Rectangle {
                            Layout.preferredWidth: 78; Layout.preferredHeight: 72
                            Layout.leftMargin: 12
                            radius: 8
                            color: card.modelData.swatch
                            Rectangle {
                                x: 9; y: 9; width: 60; height: 12; radius: 3
                                color: card.modelData.sample
                            }
                            Rectangle {
                                x: 9; y: 29; width: 43; height: 32; radius: 3
                                color: card.modelData.sample
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            Caption { text: card.modelData.label; font.pixelSize: 28; font.bold: true }
                            Caption { text: card.modelData.desc; color: panel.paletteTokens.muted }
                            Caption {
                                text: "選択中"
                                visible: card.checked
                                color: panel.paletteTokens.settings
                                font.pixelSize: 14
                            }
                        }
                    }
                    onClicked: panel.apply(modelData.mode, themeController.method, dayField.text, nightField.text)
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 25

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 550
                spacing: 14
                Caption {
                    text: themeController.mode === "auto" ? "自動切替の方法" : "自動切替の方法（固定中は無効）"
                    font.bold: true
                }
                ComboBox {
                    id: methodPicker
                    Layout.fillWidth: true
                    Layout.preferredHeight: 48
                    enabled: themeController.mode === "auto"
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
                        border.width: methodPicker.activeFocus ? 2 : 1
                        border.color: methodPicker.activeFocus ? panel.paletteTokens.settings : panel.paletteTokens.control
                    }
                    onActivated: panel.apply(themeController.mode, currentIndex === 1 ? "schedule" : "solar",
                                              dayField.text, nightField.text)
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 14
                    ColumnLayout {
                        Layout.fillWidth: true
                        Caption { text: "昼開始"; color: panel.paletteTokens.muted }
                        TimeField {
                            id: dayField
                            Layout.fillWidth: true
                            Layout.preferredHeight: 43
                            text: themeController.lightStart
                            enabled: themeController.mode === "auto"
                            Accessible.name: "昼開始"
                            onEditingFinished: panel.apply(themeController.mode, themeController.method, text, nightField.text)
                        }
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        Caption { text: "夜開始"; color: panel.paletteTokens.muted }
                        TimeField {
                            id: nightField
                            Layout.fillWidth: true
                            Layout.preferredHeight: 43
                            text: themeController.darkStart
                            enabled: themeController.mode === "auto"
                            Accessible.name: "夜開始"
                            onEditingFinished: panel.apply(themeController.mode, themeController.method, dayField.text, text)
                        }
                    }
                }
                Caption {
                    text: "時刻の基準 · " + themeController.zone
                    color: panel.paletteTokens.muted
                    font.pixelSize: 16
                }
                Item { Layout.fillHeight: true }
            }

            Rectangle {
                color: panel.paletteTokens.surface
                radius: 16
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 580
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 26
                    spacing: 12
                    Caption { text: "現在の実効表示"; color: panel.paletteTokens.muted }
                    Caption {
                        text: themeController.effective
                        font.pixelSize: 47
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
                    Item { Layout.fillHeight: true }
                }
            }
        }

        Caption {
            Layout.fillWidth: true
            visible: themeController.error.length > 0
            text: themeController.error
            color: panel.paletteTokens.alert
        }
        RowLayout {
            SettingButton { text: "変更を保存"; onClicked: panel.commit() }
            SettingButton { text: "破棄して戻る"; onClicked: panel.dismissed() }
        }
    }
}
