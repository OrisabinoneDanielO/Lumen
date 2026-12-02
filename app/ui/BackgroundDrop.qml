import QtQuick

// A picture or video from the library dropped here becomes a background
// (Preview and the slide grid: the item's own; Live: on screen now).
// Fills its parent and shows a frame while a video or picture is over it.
DropArea {
    id: drop

    signal mediaDropped(int row)
    property string hint: qsTr("Drop to use as background")

    anchors.fill: parent
    keys: ["lumen/plan"]
    z: 50
    onEntered: drag => {
        if (!drag.source || drag.source.source !== "media")
            drag.accepted = false
    }
    onDropped: drop => {
        const ghost = drop.source
        if (!ghost || ghost.source !== "media")
            return
        drop.accept(Qt.CopyAction)
        mediaDropped(ghost.row)
    }

    Rectangle {
        anchors.fill: parent
        visible: drop.containsDrag
        color: Theme.slidePressVeil
        border.color: Theme.next
        border.width: 3
        radius: 6
        LText {
            anchors.centerIn: parent
            width: parent.width - 16
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: drop.hint
            font.pixelSize: 13
            font.weight: Font.DemiBold
            color: Theme.textOnSlideButton
        }
    }
}
