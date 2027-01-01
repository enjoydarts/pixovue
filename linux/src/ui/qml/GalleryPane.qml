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
    property string rightsArtworkId: ""
    property bool controlsVisible: false
    readonly property bool immersive: caseId === "gallery-immersive" || (caseId === "gallery" && preferences.galleryMode === "immersive")
    readonly property bool historical: caseId === "gallery-historical" ||
        (caseId === "gallery" && preferences.galleryMode === "historical")
    readonly property bool longReading: caseId.startsWith("gallery-long-")
    readonly property bool reading: longReading || caseId === "gallery-curator" ||
        (caseId === "gallery" && preferences.galleryMode === "curator")
    readonly property bool editorial: pane.detail || pane.historical || reading || pane.rightsView
    readonly property bool exhibition: caseId === "gallery-exhibitions"
    readonly property bool restricted: caseId === "gallery-masterpieces-restricted"
    readonly property bool libraryList: libraryView && !detail
    readonly property bool statusView: restricted || (!exhibition && !libraryList && (!usable || !work.id))
    readonly property bool showcase: !editorial && !exhibition && !libraryList && !statusView
    readonly property bool showAttribution: !!(rights.identifier || rights.attribution)
    readonly property string attribution: [rights.identifier, rights.attribution].filter(Boolean).join("  ·  ")
    readonly property bool loading: caseId === "gallery-loading" ||
        ["loading", "awaiting_selection"].includes(gallery.status)
    readonly property string statusHeading: {
        if (restricted) return "名画の表示条件を確認"
        if (caseId === "gallery-masterpieces-empty") return "条件に一致する作品がありません"
        if (loading) return "作品を取得中"
        if (rightsView) return "利用条件を取得できません"
        if (gallery.status === "not_enabled") return "Galleryはオフです"
        return usable ? "表示する作品がありません" : "作品を取得できません"
    }
    readonly property string statusDescription: {
        if (restricted) return "現在の提供元・権利条件で世界の名画を表示できません"
        if (caseId === "gallery-masterpieces-empty") return "展示選択から条件に合う作品を探せます"
        if (loading) return "作品情報を待っています"
        if (gallery.status === "not_enabled") return "設定から展示の条件を確認できます"
        return usable ? "展示や絞り込みの条件を確認してください" : "次の取得までお待ちください"
    }
    readonly property bool rightsView: caseId === "gallery-rights"
    readonly property string label: ({
        "gallery-detail": "作品詳細", "gallery-exhibitions": "展示の選択",
        "gallery-masterpieces-detail": "世界の名画・作品詳細", "gallery-masterpieces-restricted": "世界の名画",
        "gallery-favorites": "お気に入り", "gallery-history": "表示履歴", "gallery-pinned": "固定作品",
        "gallery-filtered": "非表示の作品", "gallery-rights": "作品の利用条件", "gallery-curator": "作品解説",
        "gallery-historical": "歴史資料"
    })[caseId] || (reading ? "作品解説" : masterpieces ? "世界の名画" : "Gallery")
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
    readonly property var work: {
        if (rightsView && rightsArtworkId)
            return allWorks.find(item => item.id === rightsArtworkId) || ({})
        if (libraryView) return allWorks.find(item => item.id === selectedLibraryId) || ({})
        return works[Math.min(Math.max(0, index), works.length - 1)] || ({})
    }
    readonly property bool libraryLoading: !!selectedLibraryId && !work.id &&
        ["", "loading", "awaiting_selection"].includes(gallery.status || "")
    readonly property var rights: work.rights || ({})
    readonly property bool masterpiecesAvailable: (gallery.exhibitions || []).some(exhibit => exhibit.id === "masterpieces")
    readonly property var pages: {
        const text = (libraryView ? work.description : gallery.descriptionLong || work.description) || ""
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
        if (caseId !== "gallery-rights") rightsArtworkId = ""
        index = 0
    }
    onWorkChanged: trackWork()
    onPageChanged: if (description && description.contentItem) description.contentItem.contentY = 0
    onIndexChanged: if (library && libraryList) library.positionViewAtIndex(index, ListView.Contain)
    function trackWork() {
        if (!visible || !work.id || exhibition || restricted || libraryView || rightsView) return
        if (caseId !== "gallery-history") sceneState.updateGalleryLibrary("viewed", work.id)
        if (!freezeRotation && selectedArtwork !== work.id) {
            selectedArtwork = work.id
            if (!detail) requestedScene("gallery-artwork:" + work.id)
        }
    }
    function openRights() {
        if (!work.id) return
        rightsArtworkId = work.id
        pane.opened("gallery-rights")
    }
    function toggleDetail() {
        if (rightsView) return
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
    component ReadingView: ScrollView {
        id: scroll
        clip: true
        focusPolicy: Qt.TabFocus
        contentWidth: availableWidth
        ScrollBar.vertical.policy: ScrollBar.AsNeeded
        Keys.onPressed: event => {
            if (event.key !== Qt.Key_PageDown && event.key !== Qt.Key_PageUp) return
            const body = scroll.contentItem
            const step = Math.max(1, body.height - 48)
            const maximum = Math.max(0, body.contentHeight - body.height)
            body.contentY = Math.max(0, Math.min(maximum, body.contentY + (event.key === Qt.Key_PageDown ? step : -step)))
            event.accepted = true
        }
    }
    component Control: Button {
        id: action
        padding: 9
        verticalPadding: 6
        implicitHeight: Math.max(48, implicitContentHeight + topPadding + bottomPadding)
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
            font.pixelSize: 23
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    Rectangle { anchors.fill: parent; color: pane.t.bg }

    ObservatoryText {
        t: pane.t; x: 26; y: 27; width: parent.width * 0.60; size: 39
        visible: !pane.showcase
        text: pane.label
    }
    ObservatoryText {
        t: pane.t; x: 26; y: 82; width: parent.width * 0.60; size: 25
        visible: !pane.showcase
        text: pane.libraryList ? "作品ライブラリ" : pane.reading ?
            [pane.work.title, pane.work.creator].filter(Boolean).join("  ·  ") : ""
        color: pane.t.muted
    }
    ObservatoryText {
        t: pane.t; x: parent.width - 346; y: 29; width: 320; size: 27; align: Text.AlignRight
        visible: !pane.showcase && pane.preferences.galleryClock !== false
        numeric: sceneState.synchronized
        text: sceneState.synchronized ? sceneState.time + "  " + sceneState.zone : "時刻未同期"
        color: sceneState.synchronized ? pane.t.muted : pane.t.warn
    }

    Item {
        id: artworkArea
        anchors.left: parent.left
        anchors.leftMargin: pane.immersive ? 0 : 26
        anchors.top: parent.top
        anchors.topMargin: pane.showcase ? (pane.immersive ? 0 : 26) : 125
        anchors.bottom: pane.showcase && caption.visible ? caption.top :
            pane.controlsVisible ? commands.top : parent.bottom
        anchors.bottomMargin: pane.immersive ? 0 : pane.controlsVisible ? 16 : pane.showcase ? 0 : 42
        width: pane.showcase ? parent.width - anchors.leftMargin * 2 :
            parent.width * (pane.rightsView ? 0.36 : pane.longReading ? 0.295 : 0.56) - 26
        visible: (pane.editorial || pane.showcase) && !pane.libraryList && !pane.statusView
        Image {
            id: artwork
            anchors.fill: parent
            source: pane.usable && artworkArea.visible ? pane.work.imagePath || "" : ""
            fillMode: Image.PreserveAspectFit
            asynchronous: !freezeRotation
            cache: false
        }
        Label {
            anchors.centerIn: parent
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: 35
            text: artwork.status === Image.Loading ? "作品画像を読み込み中" : "作品画像を取得できません"
            color: pane.t.muted
            visible: artwork.status !== Image.Ready
        }
        TapHandler {
            enabled: !!pane.work.id && !pane.rightsView && !pane.reading
            onTapped: pane.immersive && pane.caseId === "gallery-immersive"
                ? pane.opened("gallery") : pane.toggleDetail()
        }
    }

    Item {
        id: caption
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: pane.controlsVisible ? commands.top : parent.bottom
        height: !visible ? 0 : pane.immersive ? attributionLabel.implicitHeight + 22 : 112
        visible: pane.showcase && (!pane.immersive || pane.showAttribution)
        ObservatoryText {
            t: pane.t; x: 26; y: 8; width: parent.width * 0.58; size: 37
            visible: !pane.immersive
            text: pane.work.title || ""
        }
        ObservatoryText {
            t: pane.t; x: parent.width * 0.61; y: 14; width: parent.width - x - 94; size: 27; align: Text.AlignRight
            visible: !pane.immersive
            text: [pane.work.creator, pane.work.creationDate].filter(Boolean).join("  ·  ")
            color: pane.t.muted
        }
        Label {
            id: attributionLabel
            x: 26; y: pane.immersive ? 8 : 57; width: parent.width - (pane.immersive ? 52 : 450)
            text: [pane.masterpieces && !pane.immersive ? "世界の名画" : "", pane.attribution,
                !pane.immersive && (pane.work.institution || pane.work.provider)].filter(Boolean).join("  ·  ")
            color: pane.t.muted
            font.pixelSize: pane.immersive ? 18 : 22
            maximumLineCount: 2
            elide: Text.ElideRight
            visible: !!text
        }
        ObservatoryText {
            t: pane.t; x: parent.width - 390; y: 62; width: 296; size: 23; align: Text.AlignRight
            visible: !pane.immersive && pane.preferences.galleryClock !== false
            text: sceneState.synchronized ? sceneState.time + "  " + sceneState.zone : "時刻未同期"
            color: sceneState.synchronized ? pane.t.muted : pane.t.warn
        }
    }

    ColumnLayout {
        id: article
        anchors.left: artworkArea.right
        anchors.leftMargin: pane.longReading || pane.rightsView ? 62 : 45
        anchors.right: parent.right
        anchors.rightMargin: 62
        anchors.top: parent.top
        anchors.topMargin: 190
        anchors.bottom: pane.controlsVisible ? commands.top : parent.bottom
        anchors.bottomMargin: pane.controlsVisible ? 18 : 41
        spacing: pane.reading ? 12 : 16
        visible: pane.editorial && !pane.statusView && !pane.libraryList && !pane.exhibition

        Label {
            Layout.fillWidth: true
            text: pane.rightsView ? "権利情報" : pane.work.title || ""
            visible: !pane.reading && !!text
            font.family: "Noto Serif CJK JP"
            font.pixelSize: pane.rightsView ? 40 : text.length > 22 ? 38 : 52
            maximumLineCount: 3
            elide: Text.ElideRight
        }
        Label {
            Layout.fillWidth: true
            visible: !pane.reading && !!text
            text: pane.rightsView ? pane.work.title || "" : pane.work.creator || ""
            font.pixelSize: 30
            color: pane.t.muted
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        Label {
            Layout.fillWidth: true
            visible: !pane.reading && !pane.rightsView && !!text
            text: [pane.work.creationDate, pane.work.institution || pane.work.provider].filter(Boolean).join("  ·  ")
            font.pixelSize: 25
            color: pane.t.muted
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        Label {
            Layout.fillWidth: true
            visible: pane.historical
            text: pane.work.provenance ? "資料出典  " + pane.work.provenance : "資料出典未確認"
            color: pane.work.provenance ? pane.t.muted : pane.t.warn
            font.pixelSize: 24
            maximumLineCount: 2
            elide: Text.ElideRight
        }

        RowLayout {
            Layout.fillWidth: true
            visible: !pane.rightsView && (pane.reading || pane.pages.length > 1)
            spacing: 26
            Label {
                Layout.fillWidth: true
                text: "作品解説" + (pane.pages.length > 1 ?
                    "  " + (Math.min(pane.page, pane.pages.length - 1) + 1) + " / " + pane.pages.length : "")
                font.pixelSize: 29
                color: pane.t.muted
            }
            Control { text: "前のページ"; visible: pane.pages.length > 1; enabled: pane.page > 0; onClicked: --pane.page }
            Control { text: "次のページ"; visible: pane.pages.length > 1; enabled: pane.page + 1 < pane.pages.length; onClicked: ++pane.page }
        }
        Label {
            Layout.fillWidth: true
            visible: !pane.rightsView && pane.work.descriptionAi === true
            text: "AI生成の解説"
            font.pixelSize: 22
            color: pane.t.muted
        }

        ReadingView {
            id: description
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: !pane.rightsView
            Label {
                width: description.availableWidth
                text: pane.pages[Math.min(pane.page, pane.pages.length - 1)] || "提供元の作品解説はありません"
                font.pixelSize: 29
                lineHeight: 1.31
            }
        }
        ReadingView {
            id: rightsPanel
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: pane.rightsView
            ColumnLayout {
                width: rightsPanel.availableWidth
                spacing: 16
                Repeater {
                    model: [
                        ["権利", pane.rights.identifier],
                        ["表示帰属", pane.rights.attribution],
                        ["提供元", pane.work.provider || pane.work.institution],
                        ["作品の出典", pane.work.sourceUrl],
                        ["利用条件URL", pane.rights.url]
                    ]
                    delegate: ColumnLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 4
                        Label { Layout.fillWidth: true; text: parent.modelData[0]; font.pixelSize: 23; color: pane.t.muted }
                        Label { Layout.fillWidth: true; text: parent.modelData[1] || "未確認"; font.pixelSize: 28; wrapMode: Text.Wrap }
                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: pane.t.rule }
                    }
                }
            }
        }
        Label {
            Layout.fillWidth: true
            visible: !pane.rightsView && !!text
            text: pane.attribution
            font.pixelSize: 23
            color: pane.t.muted
            maximumLineCount: 2
            elide: Text.ElideRight
        }
    }

    Item {
        anchors.fill: parent
        visible: pane.statusView
        Rectangle {
            id: stateDial
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height * 0.23
            width: 106; height: 106; radius: width / 2
            color: "transparent"; border.color: pane.t.rule; border.width: 2
            Rectangle {
                anchors.centerIn: parent
                visible: !pane.loading
                width: 28; height: 3; color: pane.t.accent
            }
            Row {
                anchors.centerIn: parent
                visible: pane.loading
                spacing: 10
                Rectangle { width: 3; height: 26; color: pane.t.accent }
                Rectangle { width: 3; height: 26; color: pane.t.accent }
            }
        }
        Label {
            x: 72; width: parent.width - 144; y: stateDial.y + 156
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: 61
            text: pane.statusHeading
        }
        Label {
            x: 72; width: parent.width - 144; y: stateDial.y + 258
            horizontalAlignment: Text.AlignHCenter
            font.pixelSize: 29
            text: pane.statusDescription
            color: pane.t.muted
        }
    }

    ListView {
        id: library
        visible: pane.libraryList
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: 26
        anchors.rightMargin: 26
        anchors.top: parent.top
        anchors.topMargin: 154
        anchors.bottom: pane.controlsVisible ? commands.top : parent.bottom
        anchors.bottomMargin: 53
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }
        model: library.visible ? pane.libraryIds : []
        delegate: ItemDelegate {
            id: libraryRow
            required property string modelData
            required property int index
            readonly property var entry: pane.allWorks.find(item => item.id === modelData) || ({})
            readonly property bool selected: pane.index === index
            width: library.width - 14; height: 202
            padding: 0
            Accessible.name: entry.title || "保存済みの作品"
            background: Rectangle {
                color: libraryRow.activeFocus || libraryRow.hovered ? pane.t.soft : "transparent"
                border.width: libraryRow.activeFocus ? 2 : 0
                border.color: pane.t.accent
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: pane.t.rule }
            }
            contentItem: Item {
                Image {
                    id: thumbnail
                    x: 0; y: 14; width: Math.min(parent.width * 0.25, 300); height: 174
                    source: libraryRow.entry.imagePath || ""
                    fillMode: Image.PreserveAspectFit
                    asynchronous: !freezeRotation
                    cache: false
                }
                Label {
                    anchors.centerIn: thumbnail
                    width: thumbnail.width
                    horizontalAlignment: Text.AlignHCenter
                    visible: thumbnail.status !== Image.Ready
                    text: thumbnail.status === Image.Loading || (libraryRow.selected && pane.libraryLoading) ? "取得中" : "画像未取得"
                    color: pane.t.muted
                }
                ObservatoryText {
                    t: pane.t; x: thumbnail.width + 49; y: 47; width: parent.width - x - 27; size: 40
                    text: libraryRow.entry.title || "保存済みの作品情報を取得できません"
                    color: libraryRow.selected ? pane.t.accent : pane.t.ink
                }
                ObservatoryText {
                    t: pane.t; x: thumbnail.width + 49; y: 107; width: parent.width - x - 27; size: 28
                    text: [libraryRow.entry.creator, libraryRow.entry.creationDate].filter(Boolean).join("  ·  ")
                    color: pane.t.muted
                }
                ObservatoryText {
                    t: pane.t; x: thumbnail.width + 49; y: 152; width: parent.width - x - 27; size: 22
                    text: [libraryRow.entry.rights?.identifier, libraryRow.entry.rights?.attribution].filter(Boolean).join("  ·  ")
                    color: pane.t.muted
                }
            }
            onClicked: {
                if (selected && entry.id) pane.toggleDetail()
                else pane.index = index
            }
        }
    }
    Label {
        x: 72; width: parent.width - 144; y: parent.height * 0.33
        horizontalAlignment: Text.AlignHCenter
        visible: pane.libraryList && !pane.selectionCount
        text: ({
            "gallery-favorites": "お気に入りの作品はありません",
            "gallery-pinned": "固定された作品はありません",
            "gallery-history": "表示履歴はありません",
            "gallery-filtered": "非表示にした作品はありません"
        })[pane.caseId] || "保存された作品はありません"
        font.pixelSize: 48
    }

    Flow {
        id: commands
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 26
        anchors.rightMargin: 98
        anchors.bottomMargin: 22
        visible: pane.controlsVisible && !pane.exhibition
        spacing: 24
        Control { text: pane.detail ? "詳細を閉じる" : "作品詳細"; visible: !pane.statusView && !pane.rightsView && !pane.reading; enabled: pane.detail || !!pane.work.id; onClicked: pane.toggleDetail() }
        Control { text: "前の作品"; visible: !pane.statusView && !pane.rightsView; enabled: pane.index > 0; onClicked: { --pane.index; pane.page = 0 } }
        Control { text: "次の作品"; visible: !pane.statusView && !pane.rightsView; enabled: pane.index + 1 < pane.selectionCount; onClicked: { ++pane.index; pane.page = 0 } }
        Control {
            objectName: "galleryFavorite"
            visible: !pane.statusView && !pane.rightsView
            text: (pane.shelf.favorites || []).includes(pane.work.id || pane.selectedLibraryId) ? "お気に入りを解除" : "お気に入り"
            enabled: !!pane.work.id || pane.caseId === "gallery-favorites" && !!pane.selectedLibraryId
            onClicked: sceneState.updateGalleryLibrary("favorite", pane.work.id || pane.selectedLibraryId)
        }
        Control {
            visible: !pane.statusView && !pane.rightsView
            text: pane.shelf.pinned === (pane.work.id || pane.selectedLibraryId) ? "固定解除" : "固定"
            enabled: !!pane.work.id || pane.caseId === "gallery-pinned" && !!pane.selectedLibraryId
            onClicked: sceneState.updateGalleryLibrary("pin", pane.work.id || pane.selectedLibraryId)
        }
        Control {
            visible: !pane.statusView && !pane.rightsView
            text: pane.caseId === "gallery-filtered" ? "非表示を解除" : "非表示"
            enabled: !!pane.work.id || pane.caseId === "gallery-filtered" && !!pane.selectedLibraryId
            onClicked: sceneState.updateGalleryLibrary("hidden", pane.work.id || pane.selectedLibraryId)
        }
        Control { text: "利用条件"; visible: pane.editorial && !pane.rightsView && !pane.statusView; onClicked: pane.openRights() }
        Control {
            text: "提供元の利用条件を開く"
            visible: pane.rightsView && typeof pane.rights.url === "string" && pane.rights.url.startsWith("https://")
            onClicked: Qt.openUrlExternally(pane.rights.url)
        }
        Control { text: "展示選択"; onClicked: pane.opened("gallery-exhibitions") }
        Control { text: "設定"; onClicked: pane.settings() }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 26
        anchors.rightMargin: 106
        anchors.topMargin: 151
        anchors.bottomMargin: 52
        visible: pane.exhibition
        spacing: 5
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
