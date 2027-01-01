import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: prompt
    required property var paletteTokens
    property string detail: ""
    property string confirmText: "確認"
    property bool expanded: false
    readonly property real typeScale: expanded && parent
        ? Math.min(parent.width * 0.91 / 2330, parent.height * 0.86 / 1375) : 1
    property Item returnFocus: null
    property bool confirmSelected: false

    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    anchors.centerIn: parent
    width: parent ? Math.max(1, expanded ? parent.width * 0.91 : Math.min(1120, parent.width - 48)) : 1120
    implicitHeight: expanded && parent ? parent.height * 0.86
        : header.implicitHeight + contentItem.implicitHeight + footer.implicitHeight
            + topPadding + bottomPadding + 2 * spacing
    spacing: expanded ? 20 * typeScale : 16
    topPadding: expanded ? 0 : 16
    bottomPadding: expanded ? 0 : 28
    leftPadding: expanded ? 0 : 42
    rightPadding: leftPadding
    enter: Transition {}
    exit: Transition {}

    function selectButton(confirm) {
        confirmSelected = confirm
        const button = confirm ? confirmButton : cancelButton
        button.forceActiveFocus()
    }
    function ask(item) {
        returnFocus = item
        confirmSelected = false
        cancelButton.focus = true
        open()
        selectButton(false)
    }
    function restoreCancelFocus() {
        if (visible && !confirmSelected) selectButton(false)
    }
    function handleKey(event, onConfirmButton) {
        const key = event.key
        switch (key) {
        case Qt.Key_Return:
        case Qt.Key_Enter:
        case Qt.Key_Space:
            event.accepted = true
            if (!event.isAutoRepeat) {
                if (onConfirmButton && confirmSelected) accept()
                else reject()
            }
            break
        case Qt.Key_Tab:
        case Qt.Key_Backtab:
        case Qt.Key_Left:
        case Qt.Key_Right:
        case Qt.Key_Up:
        case Qt.Key_Down:
            event.accepted = true
            if (!event.isAutoRepeat) {
                const advance = key === Qt.Key_Tab || key === Qt.Key_Backtab
                    ? !onConfirmButton : key === Qt.Key_Right || key === Qt.Key_Down
                selectButton(advance)
            }
            break
        default:
            event.accepted = false
        }
    }

    onOpened: restoreCancelFocus()
    onClosed: {
        confirmSelected = false
        if (returnFocus && returnFocus.visible && returnFocus.enabled)
            returnFocus.forceActiveFocus()
        returnFocus = null
    }

    Overlay.modal: Rectangle {
        color: prompt.expanded ? prompt.paletteTokens.background : Qt.rgba(0, 0, 0, 0.58)
    }

    background: Rectangle {
        color: prompt.paletteTokens.background
        border.color: prompt.paletteTokens.rule
        border.width: prompt.expanded ? 0 : 1
        Rectangle {
            visible: !prompt.expanded
            x: 0
            y: 0
            width: 5
            height: parent.height
            color: prompt.paletteTokens.settings
        }
    }

    header: Label {
        width: prompt.width
        text: prompt.title
        font.family: "Noto Sans CJK JP"
        font.pixelSize: prompt.expanded ? 96 * prompt.typeScale : 48
        font.weight: Font.Medium
        color: prompt.paletteTokens.ink
        horizontalAlignment: prompt.expanded ? Text.AlignHCenter : Text.AlignLeft
        padding: 0
        leftPadding: prompt.leftPadding
        rightPadding: prompt.rightPadding
        topPadding: prompt.expanded ? 355 * prompt.typeScale : 28
        bottomPadding: prompt.expanded ? 30 * prompt.typeScale : 8
        wrapMode: Text.Wrap
    }

    contentItem: Label {
        width: prompt.availableWidth
        text: prompt.detail
        visible: text.length > 0
        font.family: "Noto Sans CJK JP"
        font.pixelSize: prompt.expanded ? 46 * prompt.typeScale : 29
        color: prompt.paletteTokens.muted
        horizontalAlignment: prompt.expanded ? Text.AlignHCenter : Text.AlignLeft
        verticalAlignment: Text.AlignTop
        wrapMode: Text.Wrap
        topPadding: 4
        bottomPadding: 18
    }

    footer: FocusScope {
        implicitHeight: prompt.expanded ? 105 * prompt.typeScale : 104
        focus: true
        Rectangle {
            anchors.top: parent.top
            width: parent.width
            height: 1
            color: prompt.paletteTokens.rule
        }
        Keys.onPressed: event => prompt.handleKey(event, false)

        RowLayout {
            id: buttons
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: prompt.leftPadding
            anchors.rightMargin: prompt.rightPadding
            anchors.bottom: parent.bottom
            spacing: 20 * prompt.typeScale

            ActionButton {
                id: cancelButton
                objectName: prompt.objectName + ".cancel"
                text: "キャンセル"
                focus: true
                paletteTokens: prompt.paletteTokens
                onClicked: prompt.reject()
            }
            Item { Layout.fillWidth: true }
            ActionButton {
                id: confirmButton
                objectName: prompt.objectName + ".confirm"
                text: prompt.confirmText
                paletteTokens: prompt.paletteTokens
                onActiveFocusChanged: if (activeFocus && !prompt.confirmSelected)
                    Qt.callLater(prompt.restoreCancelFocus)
                onClicked: prompt.accept()
            }
        }
    }

    component ActionButton: Button {
        id: action
        required property var paletteTokens
        font.family: "Noto Sans CJK JP"
        font.pixelSize: (prompt.expanded ? 40 : 27) * prompt.typeScale
        padding: 16 * prompt.typeScale
        topPadding: 8 * prompt.typeScale
        bottomPadding: topPadding
        implicitHeight: (prompt.expanded ? 88 : 66) * prompt.typeScale
        Keys.onPressed: event => prompt.handleKey(event, action === confirmButton)
        background: Rectangle {
            implicitWidth: (action === confirmButton ? 254 : 190) * prompt.typeScale
            implicitHeight: (prompt.expanded ? 88 : 66) * prompt.typeScale
            radius: 2
            color: action.down || action.activeFocus ? prompt.paletteTokens.surface : "transparent"
            border.color: action.activeFocus ? prompt.paletteTokens.settings : prompt.paletteTokens.rule
            border.width: action.activeFocus ? 3 : 1
        }
        contentItem: Label {
            text: action.text
            color: action === confirmButton ? prompt.paletteTokens.settings : prompt.paletteTokens.ink
            font: action.font
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
        }
    }
}
