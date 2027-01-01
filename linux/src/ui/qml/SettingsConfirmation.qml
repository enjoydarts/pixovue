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
    width: parent ? Math.min(700, Math.max(320, parent.width - 32)) : 620
    implicitHeight: header.height + Math.max(84, contentItem.implicitHeight) + footer.implicitHeight + bottomPadding
    padding: 28
    topPadding: 0
    bottomPadding: 20
    leftPadding: 28
    rightPadding: 28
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

    background: Rectangle {
        color: prompt.paletteTokens.background
        border.color: prompt.paletteTokens.rule
        border.width: 1
        Rectangle {
            x: 0
            y: 0
            width: 5
            height: parent.height
            color: prompt.paletteTokens.settings
        }
    }

    header: Label {
        width: prompt.width
        height: 78
        text: prompt.title
        font.family: "Noto Sans CJK JP"
        font.pixelSize: 27
        font.bold: true
        color: prompt.paletteTokens.ink
        padding: 0
        leftPadding: 10
        topPadding: 20
        bottomPadding: 14
        wrapMode: Text.Wrap
    }

    contentItem: Label {
        width: prompt.availableWidth
        text: prompt.detail
        visible: text.length > 0
        font.family: "Noto Sans CJK JP"
        font.pixelSize: 21
        color: prompt.paletteTokens.ink
        wrapMode: Text.Wrap
        leftPadding: 10
        rightPadding: 4
        topPadding: 8
        bottomPadding: 14
    }

    footer: FocusScope {
        implicitHeight: 68
        focus: true
        Keys.onPressed: event => prompt.handleKey(event, false)

        RowLayout {
            id: buttons
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.rightMargin: 12
            spacing: 12

            ActionButton {
                id: cancelButton
                objectName: prompt.objectName + ".cancel"
                text: "キャンセル"
                focus: true
                paletteTokens: prompt.paletteTokens
                onClicked: prompt.reject()
            }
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
        font.pixelSize: 20
        padding: 12
        implicitHeight: 52
        Keys.onPressed: event => prompt.handleKey(event, action === confirmButton)
        background: Rectangle {
            implicitWidth: action === confirmButton ? 190 : 148
            implicitHeight: 52
            radius: 2
            color: action === confirmButton ? prompt.paletteTokens.settings :
                action.down ? prompt.paletteTokens.surface : "transparent"
            border.color: action.activeFocus ? prompt.paletteTokens.settings : prompt.paletteTokens.rule
            border.width: action.activeFocus || action === confirmButton ? 1 : 0
        }
        contentItem: Label {
            text: action.text
            color: action === confirmButton ? prompt.paletteTokens.onAccent : prompt.paletteTokens.ink
            font: action.font
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            wrapMode: Text.Wrap
        }
    }
}
