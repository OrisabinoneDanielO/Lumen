import QtQuick

// Single-line search box with placeholder text. Escape leaves it; Return
// accepts it. Clicking into it (or reaching it by key) selects what is
// there, so typing a new search replaces the old one.
Rectangle {
    id: root

    property alias text: input.text
    property string placeholder
    // Tests find the text input by this name.
    property string inputName: "searchInput"
    readonly property bool inputFocused: input.activeFocus
    signal escaped()
    signal accepted()
    // Return, Enter or the keyboard going elsewhere (to keep what was typed).
    signal editingFinished()

    function focusInput() { input.forceActiveFocus() }
    // Lets go of the keyboard (the text stays).
    function leave() { input.focus = false }

    implicitWidth: 240
    implicitHeight: Theme.controlNormal
    radius: Theme.controlRadius
    color: Theme.window
    border.color: input.activeFocus ? Theme.next : Theme.border

    Accessible.role: Accessible.EditableText
    Accessible.name: placeholder

    TextInput {
        id: input
        objectName: root.inputName
        anchors.fill: parent
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        verticalAlignment: TextInput.AlignVCenter
        color: Theme.text
        selectionColor: Theme.next
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontBody
        clip: true
        onEditingFinished: root.editingFinished()
        // After the press has placed the cursor: the whole search highlighted.
        onActiveFocusChanged: if (activeFocus) Qt.callLater(input.selectAll)
        Keys.onReturnPressed: root.accepted()
        Keys.onEnterPressed: root.accepted()
        Keys.onEscapePressed: {
            input.focus = false
            root.escaped()
        }
    }

    LText {
        anchors.fill: input
        verticalAlignment: Text.AlignVCenter
        visible: input.text === "" && !input.activeFocus
        text: root.placeholder
        color: Theme.textMuted
    }
}
