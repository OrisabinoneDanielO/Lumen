import QtQuick
import QtQuick.Layouts

// The volume of the video or sound on air (the controller's liveVolume, 0..1):
// click or drag; the output follows at once without restarting the media.
Item {
    id: root

    required property QtObject controller

    Layout.preferredWidth: 96
    implicitWidth: 96
    implicitHeight: 32
    Accessible.role: Accessible.Slider
    Accessible.name: qsTr("Volume")
    Accessible.description: Math.round(root.controller.liveVolume * 100) + "%"

    LText {
        id: icon
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        text: root.controller.liveVolume <= 0 ? "×" : "♪"
        font.pixelSize: 12
        color: Theme.textMuted
    }
    Rectangle {
        id: track
        anchors.left: icon.right
        anchors.leftMargin: 6
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        height: 6
        radius: 3
        color: Theme.raised
        Rectangle {
            width: parent.width * root.controller.liveVolume
            height: parent.height
            radius: 3
            color: Theme.live
        }
    }
    MouseArea {
        anchors.fill: track
        anchors.topMargin: -10
        anchors.bottomMargin: -10
        cursorShape: Qt.PointingHandCursor
        preventStealing: true
        function set(x) { root.controller.liveVolume = Math.max(0, Math.min(1, x / width)) }
        onPressed: mouse => set(mouse.x)
        onPositionChanged: mouse => { if (pressed) set(mouse.x) }
    }
}
