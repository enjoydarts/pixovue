import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Dialog {
    id: prompt
    required property var paletteTokens
    property string detail: ""
    property string confirmText: "確認"
    property Item returnFocus: null
    property bool confirmSelected: false

    modal: true
    focus: true
    closePolicy: Popup.CloseOnEscape
    anchors.centerIn: parent
    width: 620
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

    contentItem: Label {
        text: prompt.detail
        visible: text.length > 0
        font.family: "Noto Sans CJK JP"
        font.pixelSize: 20
        color: prompt.paletteTokens.ink
        wrapMode: Text.Wrap
        padding: 8
    }

    footer: FocusScope {
        implicitHeight: buttons.implicitHeight + 16
        focus: true
        Keys.onPressed: event => prompt.handleKey(event, false)

        RowLayout {
            id: buttons
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.rightMargin: 12
            spacing: 8

            ActionButton {
                id: cancelButton
                objectName: prompt.objectName + ".cancel"
                text: "キャンセル"
                focus: true
                onClicked: prompt.reject()
            }
            ActionButton {
                id: confirmButton
                objectName: prompt.objectName + ".confirm"
                text: prompt.confirmText
                onActiveFocusChanged: if (activeFocus && !prompt.confirmSelected)
                    Qt.callLater(prompt.restoreCancelFocus)
                onClicked: prompt.accept()
            }
        }
    }

    component ActionButton: Button {
        id: action
        font.family: "Noto Sans CJK JP"
        font.pixelSize: 19
        Keys.onPressed: event => prompt.handleKey(event, action === confirmButton)
        background: Rectangle {
            implicitWidth: 125
            implicitHeight: 44
            radius: 4
            color: action.down ? prompt.paletteTokens.rule : prompt.paletteTokens.surface
            border.color: prompt.paletteTokens.settings
            border.width: action.activeFocus ? 2 : 0
        }
    }
}
