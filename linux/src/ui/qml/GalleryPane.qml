import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: pane
    required property var gallery
    required property var colors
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
    readonly property bool editorial: pane.detail || ["gallery-curator", "gallery-rights"].includes(caseId) ||
        caseId.startsWith("gallery-long-") || preferences.galleryMode === "curator"
    readonly property bool exhibition: caseId === "gallery-exhibitions" || caseId === "gallery-masterpieces-restricted"
    readonly property bool rightsView: caseId === "gallery-rights"
    readonly property string label: ({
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
        color: pane.colors.ink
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
            color: action.down ? pane.colors.surface : "transparent"
            border.width: action.activeFocus ? 2 : 0
            border.color: pane.colors.settings
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: pane.colors.rule }
        }
        contentItem: Label {
            text: action.text
            color: action.enabled ? pane.colors.ink : pane.colors.muted
            font.pixelSize: 17
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    Item {
        anchors.fill: parent
        visible: !pane.exhibition
        Rectangle { anchors.fill: parent; color: pane.colors.background }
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
            text: artwork.status === Image.Loading || pane.gallery.status === "loading" || pane.libraryLoading
                ? "作品画像を読み込み中"
                : pane.libraryView && pane.selectedLibraryId && !pane.work.id
                ? "保存済みの作品情報を取得できません"
                : pane.selectionCount === 0 ? (pane.libraryView || pane.usable ? "表示できる作品がありません" : "作品情報を取得できません")
                : "作品画像を取得できません"
            color: pane.colors.ink
            visible: artwork.status !== Image.Ready
        }
        Item {
            anchors.fill: parent
            anchors.bottomMargin: informationBand.visible ? informationBand.height : 0
            TapHandler {
                enabled: !!pane.work.id
                onTapped: pane.immersive && pane.caseId === "gallery-immersive"
                          ? pane.opened("gallery") : pane.toggleDetail()
            }
        }

        Rectangle {
            id: informationBand
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: pane.controlsVisible ? Math.min(parent.height * 0.55, 420)
                 : Math.max(pane.immersive ? 100 : 142, metadata.implicitHeight + (pane.immersive ? 12 : 24))
            color: Qt.rgba(pane.colors.background.r, pane.colors.background.g,
                pane.colors.background.b, pane.controlsVisible ? 0.97 : 0.94)
            visible: !!pane.work.id || pane.controlsVisible

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: pane.controlsVisible ? 48 : 36
                anchors.rightMargin: 88
                anchors.topMargin: pane.controlsVisible ? 24 : pane.immersive ? 6 : 10
                anchors.bottomMargin: pane.controlsVisible ? 22 : pane.immersive ? 6 : 10
                spacing: 40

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
                        color: pane.colors.muted
                        font.pixelSize: 18
                    }
                    Label {
                        Layout.fillWidth: true
                        text: pane.work.title || (pane.masterpieces ? "世界の名画" : "")
                        font.family: "Noto Serif CJK JP"
                        font.pixelSize: pane.controlsVisible ? 38 : pane.immersive ? 22 : 27
                        maximumLineCount: pane.controlsVisible ? 2 : 1
                        elide: Text.ElideRight
                    }
                    Label {
                        Layout.fillWidth: true
                        text: [pane.work.creator, pane.work.creationDate, pane.work.institution || pane.work.provider]
                            .filter(Boolean).join("  ·  ")
                        color: pane.colors.muted
                        font.pixelSize: 19
                        maximumLineCount: 2
                        elide: Text.ElideRight
                    }
                    Label {
                        Layout.fillWidth: true
                        text: [pane.rights.identifier, pane.rights.attribution,
                            pane.historical ? (pane.work.provenance || "資料出典未確認") : ""]
                            .filter(Boolean).join("  ·  ")
                        color: pane.colors.muted
                        font.pixelSize: 18
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        visible: text.length > 0
                    }
                    Label {
                        Layout.fillWidth: true
                        text: pane.work.sourceUrl || ""
                        color: pane.colors.muted
                        font.pixelSize: 18
                        maximumLineCount: 1
                        elide: Text.ElideMiddle
                        visible: text.length > 0 && !pane.controlsVisible
                    }
                    Label {
                        Layout.fillWidth: true
                        text: pane.rights.url || ""
                        color: pane.colors.muted
                        font.pixelSize: 18
                        maximumLineCount: 1
                        elide: Text.ElideMiddle
                        visible: text.length > 0 && !pane.controlsVisible
                    }
                    Label {
                        Layout.fillWidth: true
                        text: pane.rightsView && !pane.rights.identifier && !pane.rights.url
                            ? "作品の利用条件を確認できません" : ""
                        color: pane.colors.gold
                        visible: text.length > 0
                    }
                    Label {
                        Layout.fillWidth: true
                        visible: pane.controlsVisible && pane.editorial && pane.work.descriptionAi === true
                        text: "AI生成の解説"
                        color: pane.colors.muted
                        font.pixelSize: 17
                    }
                    ScrollView {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 100
                        visible: pane.controlsVisible && (!!pane.work.sourceUrl || !!pane.rights.url)
                        clip: true
                        contentWidth: availableWidth
                        ColumnLayout {
                            width: parent.width
                            spacing: 4
                            Label {
                                Layout.fillWidth: true
                                text: "作品の出典 · " + (pane.work.sourceUrl || "")
                                color: pane.colors.muted
                                font.pixelSize: 18
                                visible: !!pane.work.sourceUrl
                            }
                            Label {
                                Layout.fillWidth: true
                                text: "利用条件 · " + (pane.rights.url || "")
                                color: pane.colors.muted
                                font.pixelSize: 18
                                visible: !!pane.rights.url
                            }
                        }
                    }
                    Label {
                        Layout.alignment: Qt.AlignRight
                        visible: pane.controlsVisible && pane.preferences.galleryClock !== false
                        text: sceneState.time + "  ·  " + sceneState.zone
                        color: pane.colors.muted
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
                            font.pixelSize: 19
                        }
                    }
                }

                Label {
                    Layout.alignment: Qt.AlignVCenter
                    visible: !pane.controlsVisible && pane.preferences.galleryClock !== false
                    text: sceneState.time + "  ·  " + sceneState.zone
                    color: pane.colors.muted
                    font.pixelSize: 22
                }
                ColumnLayout {
                    visible: pane.controlsVisible
                    Layout.preferredWidth: 600
                    Layout.minimumWidth: 420
                    Layout.maximumWidth: 700
                    Layout.fillHeight: true
                    spacing: 8
                    Flow {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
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
                        Layout.fillWidth: true
                        visible: pane.editorial && !pane.rightsView && pane.pages.length > 1
                        Control { text: "前のページ"; enabled: pane.page > 0; onClicked: --pane.page }
                        Label { text: (pane.page + 1) + " / " + pane.pages.length; color: pane.colors.muted }
                        Control { text: "次のページ"; enabled: pane.page + 1 < pane.pages.length; onClicked: ++pane.page }
                    }
                }
            }
        }
    }
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 38
        visible: pane.exhibition
        spacing: 18
        Label { text: "展示の選択"; font.pixelSize: 48 }
        Label {
            Layout.fillWidth: true
            text: pane.masterpiecesAvailable ? "世界の名画" : "世界の名画の提供条件を満たす作品を取得できません"
            color: pane.colors.muted
        }
        Control { text: "すべての展示"; onClicked: pane.opened("gallery") }
        Control { text: "世界の名画"; enabled: pane.masterpiecesAvailable; onClicked: pane.opened("gallery-masterpieces") }
        Control { text: "お気に入り"; onClicked: pane.opened("gallery-favorites") }
        Control { text: "固定作品"; onClicked: pane.opened("gallery-pinned") }
        Control { text: "表示履歴"; onClicked: pane.opened("gallery-history") }
        Control { text: "非表示の作品"; onClicked: pane.opened("gallery-filtered") }
        Control { text: "歴史資料"; onClicked: pane.opened("gallery-historical") }
        Control { text: "没入表示"; onClicked: pane.opened("gallery-immersive") }
        Item { Layout.fillHeight: true }
    }
}
