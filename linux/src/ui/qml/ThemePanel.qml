import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: panel
    required property var paletteTokens
    signal dismissed()
    signal saved()
    property bool hasSaved: false

    function apply(mode, method, day, night) {
        hasSaved = false
        return themeController.preview(mode, method, day, night)
    }

    function commit() {
        if (apply(themeController.mode, themeController.method, dayField.text, nightField.text)
                && themeController.save()) {
            if (!freezeRotation && sceneState.connected)
                sceneState.updateSettings({themeMode: themeController.mode})
            hasSaved = true
            saved()
        }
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
            Layout.preferredHeight: 88
            spacing: 14
            Repeater {
                model: [
                    {mode: "dark", label: "ダーク"},
                    {mode: "light", label: "ライト"},
                    {mode: "auto", label: "自動"}
                ]
                Button {
                    id: option
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Accessible.name: modelData.label
                    checkable: true
                    checked: themeController.mode === modelData.mode
                    background: Rectangle {
                        color: option.down ? panel.paletteTokens.surface : "transparent"
                        border.width: option.activeFocus ? 2 : 0
                        border.color: panel.paletteTokens.settings
                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: option.checked ? 3 : 1
                            color: option.checked ? panel.paletteTokens.settings : panel.paletteTokens.rule
                        }
                    }
                    contentItem: Caption {
                        text: option.modelData.label
                        font.pixelSize: 29
                        color: option.checked ? panel.paletteTokens.settings : panel.paletteTokens.ink
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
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

            Item {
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

        Item {
            id: timeline
            Layout.fillWidth: true
            Layout.preferredHeight: 85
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
            visible: panel.hasSaved
            text: "外観設定を保存しました"
            color: panel.paletteTokens.settings
        }
        RowLayout {
            SettingButton { text: "変更を保存"; onClicked: panel.commit() }
            SettingButton { text: "破棄して戻る"; onClicked: panel.dismissed() }
        }
    }
}
