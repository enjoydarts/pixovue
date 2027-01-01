import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: pane
    required property var gallery
    required property var colors
    readonly property var t: colors.observatory || colors
    required property bool usable
    property var preferences: ({})
    property string caseId: "gallery"
    property bool initialDetail: false
    property bool initialMasterpieces: false
    signal requestedScene(string sceneId)
    signal opened(string route)
    signal settings()
    property int index: 0
    property bool detail: initialDetail
    property bool masterpieces: initialMasterpieces
    property int page: 0
    property string selectedArtwork: ""
    property bool controlsVisible: true
    readonly property bool immersive: caseId === "gallery-immersive" || (caseId === "gallery" && preferences.galleryMode === "immersive")
    readonly property bool historical: caseId === "gallery-historical" || preferences.galleryMode === "historical"
    readonly property bool editorial: pane.detail || pane.historical || ["gallery-curator", "gallery-rights"].includes(caseId) ||
        caseId.startsWith("gallery-long-") || preferences.galleryMode === "curator"
    readonly property bool exhibition: caseId === "gallery-exhibitions" || caseId === "gallery-masterpieces-restricted"
    readonly property bool rightsView: caseId === "gallery-rights"
    readonly property string label: ({
        "gallery-detail": "作品情報", "gallery-exhibitions": "Gallery",
        "gallery-favorites": "お気に入り", "gallery-history": "表示履歴", "gallery-pinned": "固定作品",
        "gallery-filtered": "非表示の作品", "gallery-rights": "作品の利用条件", "gallery-curator": "作品解説",
        "gallery-historical": "歴史資料"
    })[caseId] || (masterpieces ? "世界の名画" : "Gallery")
    readonly property var shelf: sceneState.galleryLibrary
    readonly property var allWorks: usable ? gallery.artworks || [] : []
    readonly property bool libraryView: ["gallery-favorites", "gallery-history", "gallery-pinned", "gallery-filtered"].includes(caseId)
    readonly property var libraryIds: {
        const ids = ({
            "gallery-favorites": shelf.favorites || [],
            "gallery-history": shelf.history || [],
            "gallery-pinned": shelf.pinned ? [shelf.pinned] : [],
            "gallery-filtered": shelf.hidden || []
        })[caseId] || []
        return Array.from(ids).filter(id => typeof id === "string" && /^[a-f0-9]{64}$/.test(id))
    }
    readonly property var works: allWorks.filter(item => !(shelf.hidden || []).includes(item.id))
    readonly property int selectionCount: libraryView ? libraryIds.length : works.length
    readonly property string selectedLibraryId: libraryView ? (libraryIds[Math.max(0, Math.min(index, libraryIds.length - 1))] || "") : ""
    readonly property var work: libraryView
        ? (allWorks.find(item => item.id === selectedLibraryId) || ({}))
        : (works[Math.min(Math.max(0, index), works.length - 1)] || ({}))
    readonly property bool libraryLoading: !!selectedLibraryId && !work.id &&
        ["", "loading", "awaiting_selection"].includes(gallery.status || "")
    readonly property var rights: work.rights || ({})
    readonly property bool masterpiecesAvailable: (gallery.exhibitions || []).some(exhibit => exhibit.id === "masterpieces")
    readonly property var pages: {
        const text = gallery.descriptionLong || work.description || ""
        return text.split(/\n\s*\n/).map(paragraph => paragraph.trim()).filter(Boolean)
    }

    onVisibleChanged: {
        if (visible) {
            trackWork()
            queueLibraryLookup()
        } else {
            selectedArtwork = ""
        }
    }
    onSelectionCountChanged: index = Math.min(index, Math.max(0, selectionCount - 1))
    onSelectedLibraryIdChanged: queueLibraryLookup()
    function queueLibraryLookup() {
        if (visible && libraryView && selectedLibraryId && !freezeRotation)
            Qt.callLater(pane.refreshLibraryWork)
    }
    function refreshLibraryWork() {
        if (visible && libraryView && selectedLibraryId && !freezeRotation)
            requestedScene("gallery-detail:" + selectedLibraryId)
    }
    onInitialDetailChanged: detail = initialDetail
    onInitialMasterpiecesChanged: masterpieces = initialMasterpieces
    onCaseIdChanged: {
        page = caseId.startsWith("gallery-long-") ? Number(caseId.split("-").pop()) - 1 : 0
        index = 0
    }
    onWorkChanged: trackWork()
    function trackWork() {
        if (!visible || !work.id || exhibition || libraryView) return
        if (caseId !== "gallery-history") sceneState.updateGalleryLibrary("viewed", work.id)
        if (!freezeRotation && selectedArtwork !== work.id) {
            selectedArtwork = work.id
            if (!detail) requestedScene("gallery-artwork:" + work.id)
        }
    }
    function toggleDetail() {
        if (detail && initialDetail) {
            pane.opened(masterpieces ? "gallery-masterpieces" : "gallery")
        } else if (detail) {
            detail = false
            if (!libraryView) requestedScene(masterpieces ? "gallery-masterpieces" : "gallery")
        } else if (work.id) {
            detail = true
            if (!libraryView) requestedScene("gallery-detail:" + work.id)
        }
    }

    Timer {
        interval: Math.max(1, pane.preferences.galleryInterval || 5) * 60000
        repeat: true
        running: pane.visible && !pane.controlsVisible && !pane.editorial && !pane.exhibition && pane.caseId === "gallery" && !freezeRotation && pane.works.length > 1
        onTriggered: pane.index = (pane.index + 1) % pane.works.length
    }

    component Label: Text {
        color: pane.t.ink
        font.family: "Manrope"
        font.pixelSize: 21
        textFormat: Text.PlainText
        wrapMode: Text.Wrap
    }
    component Control: Button {
        id: action
        padding: 6
        activeFocusOnTab: true
        background: Rectangle {
            color: action.down ? pane.t.soft : "transparent"
            border.width: action.activeFocus ? 2 : 0
            border.color: pane.t.accent
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: pane.t.rule }
        }
        contentItem: Label {
            text: action.text
            color: action.enabled ? pane.t.ink : pane.t.muted
            font.pixelSize: 20
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    Item {
        anchors.fill: parent
        visible: !pane.exhibition
        Rectangle { anchors.fill: parent; color: pane.t.bg }
        Image {
            id: artwork
            // The caption and action panel must never obscure part of the image.
            anchors.fill: parent
            anchors.topMargin: pane.immersive && !pane.controlsVisible ? 0 : 34
            anchors.leftMargin: pane.immersive && !pane.controlsVisible ? 0 : 56
            anchors.rightMargin: pane.controlsVisible ? informationBand.width + 20 : anchors.leftMargin
            anchors.bottomMargin: pane.controlsVisible ? 52 : informationBand.visible ? informationBand.height + 16 : 0
            source: pane.work.imagePath || ""
            fillMode: Image.PreserveAspectFit
            asynchronous: !freezeRotation
            cache: false
        }
        Label {
            anchors.centerIn: artwork
            width: artwork.width
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: 36
            text: artwork.status === Image.Loading || pane.gallery.status === "loading" || pane.libraryLoading
                ? "作品画像を読み込み中"
                : pane.libraryView && pane.selectedLibraryId && !pane.work.id
                ? "保存済みの作品情報を取得できません"
                : pane.selectionCount === 0 ? (pane.libraryView || pane.usable ? "表示できる作品がありません" : "作品情報を取得できません")
                : "作品画像を取得できません"
            color: pane.t.ink
            visible: artwork.status !== Image.Ready
        }
        Item {
            anchors.fill: parent
            anchors.rightMargin: pane.controlsVisible ? informationBand.width : 0
            anchors.bottomMargin: !pane.controlsVisible && informationBand.visible ? informationBand.height : 0
            TapHandler {
                enabled: !!pane.work.id
                onTapped: pane.immersive && pane.caseId === "gallery-immersive"
                          ? pane.opened("gallery") : pane.toggleDetail()
            }
        }

        Rectangle {
            id: informationBand
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            width: pane.controlsVisible ? 685 : parent.width
            height: pane.controlsVisible ? parent.height :
                Math.max(pane.immersive ? 74 : 142, metadata.implicitHeight + (pane.immersive ? 12 : 24))
            color: pane.t.bg
            visible: pane.controlsVisible || (!!pane.work.id && (!pane.immersive || !!pane.rights.attribution))
            GridLayout {
                columns: pane.controlsVisible ? 1 : 2
                columnSpacing: 36
                rowSpacing: 20
                anchors.fill: parent
                anchors.leftMargin: pane.controlsVisible ? 26 : 72
                anchors.rightMargin: pane.controlsVisible ? 58 : 94
                anchors.topMargin: pane.controlsVisible ? 24 : pane.immersive ? 6 : 10
                anchors.bottomMargin: pane.controlsVisible ? 22 : pane.immersive ? 6 : 10

                ColumnLayout {
                    id: metadata
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumWidth: 0
                    spacing: 4
                    Label {
                        Layout.fillWidth: true
                        visible: pane.controlsVisible && pane.libraryView
                        text: pane.selectionCount ? (pane.index + 1) + " / " + pane.selectionCount + " 件" : "0 件"
                        color: pane.t.muted
                        font.pixelSize: 18
                    }
                    Label {
                        Layout.fillWidth: true
                        text: pane.work.title || (pane.masterpieces ? "世界の名画" : "")
                        font.family: "Noto Serif CJK JP"
                        font.pixelSize: pane.controlsVisible ? (text.length > 28 ? 30 : 43) : pane.immersive ? 22 : 33
                        maximumLineCount: pane.controlsVisible ? 4 : 2
                        elide: Text.ElideRight
                    }
                    Label {
                        Layout.fillWidth: true
                        text: [pane.work.creator, pane.work.creationDate, pane.work.institution || pane.work.provider]
                            .filter(Boolean).join("  ·  ")
                        color: pane.t.muted
                        font.pixelSize: 19
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                    Label {
                        Layout.fillWidth: true
                        text: [pane.rights.identifier, pane.rights.attribution,
                            pane.historical ? (pane.work.provenance || "資料出典未確認") : ""]
                            .filter(Boolean).join("  ·  ")
                        color: pane.t.muted
                        font.pixelSize: 18
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        visible: text.length > 0 && !pane.rightsView
                    }
                    Label {
                        Layout.fillWidth: true
                        text: pane.work.sourceUrl || ""
                        color: pane.t.muted
                        font.pixelSize: 18
                        maximumLineCount: 1
                        elide: Text.ElideMiddle
                        visible: text.length > 0 && !pane.controlsVisible
                    }
                    Label {
                        Layout.fillWidth: true
                        text: pane.rights.url || ""
                        color: pane.t.muted
                        font.pixelSize: 18
                        maximumLineCount: 1
                        elide: Text.ElideMiddle
                        visible: text.length > 0 && !pane.controlsVisible
                    }
                    Label {
                        Layout.fillWidth: true
                        text: pane.rightsView && !pane.rights.identifier && !pane.rights.url
                            ? "作品の利用条件を確認できません" : ""
                        color: pane.t.warn
                        visible: text.length > 0
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: pane.controlsVisible && pane.editorial && pane.work.descriptionAi === true
                        text: "AI生成の解説"
                        color: pane.t.muted
                        font.pixelSize: 17
                    }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.preferredHeight: pane.rightsView ? 270 : 100
                        Layout.fillHeight: pane.rightsView
                        visible: pane.controlsVisible && (pane.rightsView || !!pane.work.sourceUrl || !!pane.rights.url)
                        clip: true
                        contentWidth: availableWidth
                        ColumnLayout {
                            width: parent.width
                            spacing: pane.rightsView ? 18 : 4
                            Repeater {
                                model: pane.rightsView ? [
                                    ["権利", pane.rights.identifier], ["表示帰属", pane.rights.attribution],
                                    ["提供元", pane.work.provider || pane.work.institution],
                                    ["権利URL", pane.rights.url]
                                ] : []
                                delegate: ColumnLayout {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    spacing: 3
                                    Label { text: parent.modelData[0]; font.pixelSize: 19; color: pane.t.muted }
                                    Label { Layout.fillWidth: true; text: parent.modelData[1] || "未確認"; font.pixelSize: 24 }
                                }
                            }
                            Label {
                                Layout.fillWidth: true
                                text: "作品の出典 · " + (pane.work.sourceUrl || "")
                                color: pane.t.muted
                                font.pixelSize: 18
                                visible: !!pane.work.sourceUrl
                            }
                            Label {
                                Layout.fillWidth: true
                                text: "利用条件 · " + (pane.rights.url || "")
                                color: pane.t.muted
                                font.pixelSize: 18
                                visible: !!pane.rights.url && !pane.rightsView
                            }
                        }
                    }
                    Label {
                        Layout.alignment: Qt.AlignRight
                        visible: pane.controlsVisible && pane.preferences.galleryClock !== false
                        text: sceneState.time + "  ·  " + sceneState.zone
                        color: pane.t.muted
                        font.family: "Manrope"
                        font.pixelSize: 19
                    }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        visible: pane.controlsVisible && pane.editorial && !pane.rightsView
                        contentWidth: availableWidth
                        Label {
                            width: parent.width
                            text: pane.pages[Math.min(pane.page, pane.pages.length - 1)] || "提供元の作品解説はありません"
                            font.pixelSize: 25
                            lineHeight: 1.12
                        }
                    }
                }

                Label {
                    Layout.alignment: Qt.AlignVCenter
                    visible: !pane.controlsVisible && pane.preferences.galleryClock !== false
                    text: sceneState.time + "  ·  " + sceneState.zone
                    color: pane.t.muted
                    font.pixelSize: 22
                }
                ColumnLayout {
                    visible: pane.controlsVisible
                    Layout.fillWidth: true
                    Layout.preferredHeight: commands.implicitHeight + (pageBar.visible ? pageBar.implicitHeight + 16 : 0)
                    Layout.minimumHeight: Layout.preferredHeight
                    spacing: 8
                    Flow {
                        id: commands
                        Layout.fillWidth: true
                        Layout.preferredHeight: implicitHeight
                        spacing: 10
                        Control { text: pane.detail ? "詳細を閉じる" : "作品詳細"; enabled: pane.detail || !!pane.work.id; onClicked: pane.toggleDetail() }
                        Control { text: "前の作品"; enabled: pane.index > 0; onClicked: { --pane.index; pane.page = 0 } }
                        Control { text: "次の作品"; enabled: pane.index + 1 < pane.selectionCount; onClicked: { ++pane.index; pane.page = 0 } }
                        Control {
                            objectName: "galleryFavorite"
                            text: (pane.shelf.favorites || []).includes(pane.work.id || pane.selectedLibraryId) ? "お気に入りを解除" : "お気に入り"
                            enabled: !!pane.work.id || pane.caseId === "gallery-favorites" && !!pane.selectedLibraryId
                            onClicked: sceneState.updateGalleryLibrary("favorite", pane.work.id || pane.selectedLibraryId)
                        }
                        Control {
                            text: pane.shelf.pinned === (pane.work.id || pane.selectedLibraryId) ? "固定解除" : "固定"
                            enabled: !!pane.work.id || pane.caseId === "gallery-pinned" && !!pane.selectedLibraryId
                            onClicked: sceneState.updateGalleryLibrary("pin", pane.work.id || pane.selectedLibraryId)
                        }
                        Control {
                            text: pane.caseId === "gallery-filtered" ? "非表示を解除" : "非表示"
                            enabled: !!pane.work.id || pane.caseId === "gallery-filtered" && !!pane.selectedLibraryId
                            onClicked: sceneState.updateGalleryLibrary("hidden", pane.work.id || pane.selectedLibraryId)
                        }
                        Control { text: "利用条件"; visible: pane.editorial && !pane.rightsView; onClicked: pane.opened("gallery-rights") }
                        Control {
                            text: "提供元の利用条件を開く"
                            visible: pane.rightsView && typeof pane.rights.url === "string" && pane.rights.url.startsWith("https://")
                            onClicked: Qt.openUrlExternally(pane.rights.url)
                        }
                        Control { text: "展示選択"; onClicked: pane.opened("gallery-exhibitions") }
                        Control { text: "設定"; onClicked: pane.settings() }
                    }
                    RowLayout {
                        id: pageBar
                        Layout.fillWidth: true
                        visible: pane.editorial && !pane.rightsView && pane.pages.length > 1
                        Control { text: "前のページ"; enabled: pane.page > 0; onClicked: --pane.page }
                        Label { text: (pane.page + 1) + " / " + pane.pages.length; color: pane.t.muted }
                        Control { text: "次のページ"; enabled: pane.page + 1 < pane.pages.length; onClicked: ++pane.page }
                    }
                }
            }
        }
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 72
        anchors.rightMargin: 72
        anchors.topMargin: 28
        anchors.bottomMargin: 38
        visible: pane.exhibition
        spacing: 8
        Label { text: pane.caseId === "gallery-masterpieces-restricted" ? "名画の表示条件を確認" : "展示を選択"; font.pixelSize: 36 }
        Label {
            Layout.fillWidth: true
            text: pane.masterpiecesAvailable ? "展示とライブラリ" : "世界の名画の提供条件を満たす作品を取得できません"
            color: pane.t.muted
            font.pixelSize: 23
        }
        Item { Layout.preferredHeight: 14 }
        Repeater {
            model: [
                ["すべての展示", "gallery", "展示"],
                [((pane.gallery.exhibitions || []).find(item => item.id === "masterpieces") || {}).title || "世界の名画",
                 "gallery-masterpieces", pane.masterpiecesAvailable ? "展示" : "利用できません"],
                ["お気に入り", "gallery-favorites", "ライブラリ"],
                ["固定作品", "gallery-pinned", "ライブラリ"],
                ["表示履歴", "gallery-history", "ライブラリ"],
                ["非表示の作品", "gallery-filtered", "ライブラリ"],
                ["歴史資料", "gallery-historical", "解説"],
                ["没入表示", "gallery-immersive", "表示モード"]
            ]
            delegate: ItemDelegate {
                id: option
                required property var modelData
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 48
                activeFocusOnTab: true
                enabled: modelData[1] !== "gallery-masterpieces" || pane.masterpiecesAvailable
                Accessible.name: modelData[0] + "  " + modelData[2]
                background: Rectangle {
                    color: option.hovered || option.activeFocus ? pane.t.soft : "transparent"
                    border.width: option.activeFocus ? 2 : 0; border.color: pane.t.accent
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: pane.t.rule }
                }
                contentItem: RowLayout {
                    Label {
                        Layout.fillWidth: true
                        text: option.modelData[0]; font.pixelSize: 28
                        color: option.enabled ? pane.t.ink : pane.t.muted
                    }
                    Label { text: option.modelData[2]; color: option.enabled ? pane.t.secondary : pane.t.warn }
                }
                onClicked: pane.opened(modelData[1])
            }
        }
    }
}
