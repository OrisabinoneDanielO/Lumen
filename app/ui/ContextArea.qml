import QtQuick

// Makes a list item have a context menu: fill the item with it. A right-click
// asks for the menu at the pointer; the Menu key and Shift+F10 ask for it on
// the item (contextmenu.js). Left clicks pass to what is under it.
MouseArea {
    readonly property bool isContextArea: true
    signal requested(real x, real y, bool keyboard)
    function openFromKeyboard() {
        requested(Math.min(24, width / 2), height / 2, true)
    }
    anchors.fill: parent
    acceptedButtons: Qt.RightButton
    onClicked: mouse => requested(mouse.x, mouse.y, false)
}
