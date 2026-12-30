import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: pane
    required property var gallery
    required property var colors
    required property bool usable
    property bool initialDetail: false
    property bool initialMasterpieces: false
    signal requestedScene(string sceneId)

    property int index: 0
    property bool detail: initialDetail
    property bool masterpieces: initialMasterpieces
    readonly property var works: usable ? gallery.artworks || [] : []
    readonly property var work: works[Math.min(Math.max(0, index), works.length - 1)] || ({})
    readonly property var rights: work.rights || ({})
    readonly property bool masterpiecesAvailable: (gallery.exhibitions || []).some(exhibit => exhibit.id === "masterpieces")

    onWorksChanged: index = Math.min(index, Math.max(0, works.length - 1))
    onVisibleChanged: if (!visible && !initialDetail) detail = false

    function changeExhibition() {
        masterpieces = !masterpieces
        detail = false
        index = 0
        requestedScene(masterpieces ? "gallery-masterpieces" : "gallery")
    }
    function toggleDetail() {
        if (detail) {
            detail = false
            requestedScene(masterpieces ? "gallery-masterpieces" : "gallery")
        } else if (work.id) {
            detail = true
            requestedScene("gallery-detail:" + work.id)
        }
    }

    component Label: Text {
        color: pane.colors.ink
        font.family: "Manrope"
        font.pixelSize: 18
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }
    component ControlButton: Button {
        id: controlButton
        background: Rectangle {
            radius: 6
            color: controlButton.down ? pane.colors.rule : pane.colors.surface
            border.width: controlButton.activeFocus ? 2 : 1
            border.color: controlButton.activeFocus ? pane.colors.settings : pane.colors.control
        }
        contentItem: Label {
            text: controlButton.text
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 14
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 24
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: pane.detail ? 690 : 1120
                Image {
                    id: artwork
                    anchors.fill: parent
                    source: pane.work.imagePath || ""
                    fillMode: Image.PreserveAspectFit
                    asynchronous: true
                    cache: false
                }
                Label {
                    anchors.centerIn: parent
                    text: pane.works.length === 0 ? "表示できる作品がありません" :
                        artwork.status === Image.Loading ? "作品画像を読み込み中" : "作品画像を取得できません"
                    color: colors.muted
                    visible: artwork.status !== Image.Ready
                }
                TapHandler {
                    enabled: pane.works.length > 0
                    onTapped: pane.toggleDetail()
                }
            }
            ScrollView {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 480
                visible: pane.detail
                clip: true
                contentWidth: availableWidth
                Column {
                    width: parent.width
                    spacing: 14
                    Label { width: parent.width; text: work.title || ""; font.pixelSize: 33; font.bold: true }
                    Label { width: parent.width; text: [work.creator, work.creationDate].filter(Boolean).join("  ·  "); color: colors.muted }
                    Label { width: parent.width; text: work.institution || work.provider || ""; color: colors.muted }
                    Label { width: parent.width; text: [rights.identifier, rights.attribution].filter(Boolean).join("  ·  "); color: colors.muted }
                    Label { width: parent.width; text: rights.url || ""; font.pixelSize: 16; color: colors.muted }
                    Label { width: parent.width; text: work.descriptionAi ? "AI生成の解説" : "作品解説"; font.bold: true }
                    Label { width: parent.width; text: gallery.descriptionLong || work.description || "提供元の作品解説はありません" }
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            Label {
                Layout.fillWidth: true
                text: pane.works.length > 0 ? (pane.work.title || "") + "  ·  " +
                    (pane.work.institution || pane.work.provider || "") : pane.gallery.source || ""
                color: colors.muted
            }
            ControlButton {
                text: pane.masterpieces ? "すべての展示" : "世界の名画"
                visible: !pane.detail
                enabled: pane.masterpieces || pane.masterpiecesAvailable
                onClicked: pane.changeExhibition()
            }
            ControlButton { text: "前の作品"; visible: !pane.detail && pane.index > 0; onClicked: --pane.index }
            ControlButton {
                text: pane.detail ? "閉じる" : "作品詳細"
                enabled: pane.detail || pane.works.length > 0
                onClicked: pane.toggleDetail()
            }
            ControlButton { text: "次の作品"; visible: !pane.detail && pane.index + 1 < pane.works.length; onClicked: ++pane.index }
        }
    }
}
