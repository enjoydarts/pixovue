import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "ScenePresentation.js" as Presentation

Item {
    id: dock
    objectName: "observatoryDock"
    required property var app
    required property var t

    readonly property real unit: Math.min(width / 1600, height / 1000)
    readonly property real inset: 26 * unit
    readonly property real panelHeight: (panelMode === "scenes" ? 564 : panelMode === "targets" ? 320 : 288) * unit
    property string panelMode: "controls"

    function dismiss() {
        if (panelMode === "controls") app.hideControls()
        else {
            const origin = panelMode === "scenes" ? scenesAction : relatedAction
            panelMode = "controls"
            origin.forceActiveFocus()
        }
    }
    function focusFirst(forward) {
        if (forward) {
            if (detailAction.visible) detailAction.forceActiveFocus(Qt.TabFocusReason)
            else settingsAction.forceActiveFocus(Qt.TabFocusReason)
        } else {
            closeAction.forceActiveFocus(Qt.BacktabFocusReason)
        }
    }

    function openScene(sceneId) {
        panelMode = "controls"
        app.openScene(sceneId)
        app.hideControls()
    }

    function previousScene() {
        const scenes = app.runningScenes.length ? app.runningScenes : ["clock"]
        const index = scenes.indexOf(app.family)
        return scenes[index < 0 ? scenes.length - 1 : (index - 1 + scenes.length) % scenes.length]
    }

    onVisibleChanged: if (visible) panelMode = "controls"

    MouseArea {
        objectName: "observatoryDock.dismissSurface"
        anchors.fill: parent
        z: 0
        onClicked: {
            dock.panelMode = "controls"
            dock.app.hideControls()
        }
    }

    Rectangle {
        id: panel
        x: dock.inset
        width: Math.max(0, dock.width - 2 * dock.inset)
        height: dock.panelHeight + 24 * dock.unit
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 0
        color: dock.t.soft
        z: 1

        Rectangle {
            width: parent.width
            height: Math.max(1, 2 * dock.unit)
            color: dock.t.accent
        }

        MouseArea {
            anchors.fill: parent
            z: 0
            onClicked: mouse => mouse.accepted = true
        }

        component DockButton: Button {
            id: button
            property bool selected: false
            property bool primary: false
            property bool compact: false
            activeFocusOnTab: true
            padding: 12 * dock.unit
            verticalPadding: 4 * dock.unit
            implicitHeight: (compact ? 46 : 56) * dock.unit
            background: Rectangle {
                color: button.activeFocus || button.down || button.selected ? dock.t.bg : "transparent"
                border.width: button.activeFocus ? Math.max(2, 2 * dock.unit) : 0
                border.color: dock.t.accent
                Rectangle {
                    x: 0
                    y: 8 * dock.unit
                    width: button.selected ? Math.max(3, 3 * dock.unit) : 0
                    height: parent.height - 16 * dock.unit
                    color: dock.t.accent
                }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: Math.max(1, dock.unit)
                    color: dock.t.rule
                }
            }
            contentItem: Text {
                text: button.text
                color: button.enabled ? (button.primary ? dock.t.accent : button.selected ? dock.t.secondary : dock.t.ink) : dock.t.muted
                font.family: "Noto Sans CJK JP"
                font.pixelSize: (button.compact ? 25 : 29) * dock.unit
                font.bold: button.selected || button.primary
                verticalAlignment: Text.AlignVCenter
                horizontalAlignment: Text.AlignLeft
                elide: Text.ElideRight
            }
        }

        Text {
            x: 28 * dock.unit
            y: 27 * dock.unit
            visible: dock.panelMode === "controls"
            text: "画面操作"
            color: dock.t.ink
            font.family: "Noto Sans CJK JP"
            font.pixelSize: 30 * dock.unit
            font.bold: true
        }

        RowLayout {
            id: actionRow
            x: 28 * dock.unit
            y: 101 * dock.unit
            width: parent.width - 56 * dock.unit
            height: 56 * dock.unit
            spacing: 12 * dock.unit
            visible: dock.panelMode === "controls"

            DockButton {
                id: detailAction
                objectName: "detailAction"
                visible: !!dock.app.primaryDetail
                enabled: visible
                text: "詳細  ·  Enter"
                primary: true
                onClicked: dock.openScene(dock.app.primaryDetail)
            }
            DockButton {
                id: settingsAction
                objectName: "settingsAction"
                text: "設定  ·  S"
                primary: true
                onClicked: {
                    dock.panelMode = "controls"
                    dock.app.hideControls()
                    dock.app.showSettings()
                }
            }
            Item { Layout.fillWidth: true }
            DockButton {
                objectName: "dock.previous"
                text: "前のシーン  ·  ←"
                compact: true
                onClicked: dock.openScene(dock.previousScene())
            }
            DockButton {
                objectName: "dock.pause"
                text: dock.app.paused && !freezeRotation ? "巡回再開  ·  Space" : "一時停止  ·  Space"
                compact: true
                enabled: !freezeRotation && !dock.app.quiet && !dock.app.detailPage
                onClicked: {
                    dock.app.paused = !dock.app.paused
                    dock.panelMode = "controls"
                    dock.app.hideControls()
                }
            }
            DockButton {
                objectName: "dock.next"
                text: "次のシーン  ·  →"
                compact: true
                enabled: !dock.app.detailPage
                onClicked: {
                    dock.app.navigate(1)
                    dock.app.hideControls()
                }
            }
            DockButton {
                objectName: "dock.close"
                id: closeAction
                text: "閉じる  ·  Esc"
                compact: true
                onClicked: dock.app.hideControls()
            }
        }

        RowLayout {
            x: 28 * dock.unit
            y: 193 * dock.unit
            width: parent.width - 56 * dock.unit
            height: 68 * dock.unit
            visible: dock.panelMode === "controls"
            spacing: 16 * dock.unit
            DockButton {
                id: scenesAction
                objectName: "dock.scenes"
                text: "全シーンを選択"
                compact: true
                onClicked: {
                    dock.panelMode = "scenes"
                    const current = sceneChoices.model.indexOf(dock.app.family)
                    const choice = sceneChoices.itemAt(Math.max(0, current))
                    if (choice) choice.forceActiveFocus()
                    else scenesClose.forceActiveFocus()
                }
            }
            DockButton {
                id: relatedAction
                objectName: "dock.targets"
                text: "関連画面"
                compact: true
                visible: (dock.app.route.targets || []).length > 0
                onClicked: {
                    dock.panelMode = "targets"
                    targetScroll.contentY = 0
                    const first = targetChoices.itemAt(0)
                    if (first) first.forceActiveFocus()
                    else targetsClose.forceActiveFocus()
                }
            }
            Text {
                Layout.fillWidth: true
                text: dock.app.route.title || "画面操作"
                color: dock.t.muted
                font.family: "Noto Sans CJK JP"
                font.pixelSize: 21 * dock.unit
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            Text {
                text: dock.app.paused && !freezeRotation ? "巡回停止中" : "← → シーン　Space 巡回"
                color: dock.t.muted
                font.family: "Noto Sans CJK JP"
                font.pixelSize: 19 * dock.unit
                verticalAlignment: Text.AlignVCenter
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 28 * dock.unit
            spacing: 10 * dock.unit
            visible: dock.panelMode === "scenes"
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 48 * dock.unit
                Text {
                    Layout.fillWidth: true
                    text: "シーンを選択"
                    color: dock.t.ink
                    font.family: "Noto Sans CJK JP"
                    font.pixelSize: 30 * dock.unit
                    font.bold: true
                    verticalAlignment: Text.AlignVCenter
                }
                DockButton {
                    id: scenesClose
                    objectName: "dock.scenes.close"
                    text: "操作へ戻る  ·  Esc"
                    compact: true
                    onClicked: dock.dismiss()
                }
            }
            GridLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                columns: 3
                columnSpacing: 24 * dock.unit
                rowSpacing: 0
                Repeater {
                    id: sceneChoices
                    model: dock.app.rotationDefault.filter(id => id !== "night")
                    DockButton {
                        required property string modelData
                        objectName: "dock.scene." + modelData
                        Layout.fillWidth: true
                        Layout.preferredWidth: (panel.width - 110 * dock.unit) / 3
                        Layout.preferredHeight: 46 * dock.unit
                        compact: true
                        selected: modelData === dock.app.family
                        text: (screenRoutes[modelData]?.title || modelData) + (selected ? "  ·  表示中" : "")
                        onClicked: dock.openScene(modelData)
                    }
                }
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 28 * dock.unit
            spacing: 10 * dock.unit
            visible: dock.panelMode === "targets"
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 48 * dock.unit
                Text {
                    Layout.fillWidth: true
                    text: "関連画面"
                    color: dock.t.ink
                    font.family: "Noto Sans CJK JP"
                    font.pixelSize: 30 * dock.unit
                    font.bold: true
                    verticalAlignment: Text.AlignVCenter
                }
                DockButton {
                    id: targetsClose
                    objectName: "dock.targets.close"
                    text: "操作へ戻る  ·  Esc"
                    compact: true
                    onClicked: dock.dismiss()
                }
            }
            Flickable {
                id: targetScroll
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: width
                contentHeight: targetGrid.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                clip: true
                ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
                GridLayout {
                    id: targetGrid
                    width: targetScroll.width
                    columns: 3
                    columnSpacing: 24 * dock.unit
                    rowSpacing: 4 * dock.unit
                    Repeater {
                        id: targetChoices
                        model: (dock.app.route.targets || []).filter(id => !!screenRoutes[id])
                        DockButton {
                            required property string modelData
                            objectName: "dock.route." + modelData
                            Layout.preferredHeight: 58 * dock.unit
                            Layout.fillWidth: true
                            Layout.preferredWidth: (panel.width - 110 * dock.unit) / 3
                            compact: true
                            text: Presentation.linkTitle(modelData, screenRoutes[modelData]?.title || modelData)
                            onActiveFocusChanged: if (activeFocus)
                                targetScroll.contentY = Math.max(0, Math.min(y, Math.max(targetScroll.contentY, y + height - targetScroll.height)))
                            onClicked: dock.openScene(modelData)
                        }
                    }
                }
            }
        }


    }
}
