import QtQuick
import QtQuick.Window

// A popover, menu or small dialog: solid (the window's colour and a 1 px
// border) or, with glass, liquid glass more opaque than the panels
// (GlassPanel kind "popup"). It grows from the control that opened it
// (growFrom: which corner or edge) as it appears: scale 0.96 to 1 with a
// fade, 200 ms; instant with reduce motion and while a window opens (Motion).
//
// roomBelow: how much of the window is left under its top edge, so a
// popover can cap its height and scroll instead of running off the window.
Rectangle {
    id: root

    property int growFrom: Item.Top
    // The corner size without glass (each popover's own; glass is rounder).
    property real solidRadius: 10
    readonly property real roomBelow: {
        const w = root.Window.window
        if (!w || !root.parent)
            return 100000
        const top = root.parent.mapToItem(null, 0, 0).y + root.y
        return Math.max(120, root.Window.height - top - 12)
    }

    radius: Theme.glass ? Theme.glassPopupRadius : solidRadius
    color: Theme.popupFill
    border.color: Theme.popupStroke
    transformOrigin: growFrom

    // A popover keeps the mouse wheel: scrolling over it (past the end of its
    // own list, or where it has none) never scrolls what is behind it
    // (Preview and Live scrolled with the Props list).
    MouseArea {
        objectName: "popupWheelGuard"
        anchors.fill: parent
        z: -2
        acceptedButtons: Qt.NoButton
        onWheel: wheel => wheel.accepted = true
    }

    Loader {
        id: glass
        anchors.fill: parent
        z: -1
        active: Theme.glass && root.visible
        sourceComponent: GlassPanel {
            kind: "popup"
            radius: root.radius
        }
    }

    // Escape from a button inside (Tab moved the keyboard here) closes it,
    // as Escape does from the show (Main.closePopovers).
    Keys.onEscapePressed: event => {
        const w = root.Window.window
        // Not one Main closes (the Screens setup): its own keys handle it.
        if (w && typeof w.closePopovers === "function" && w.closePopovers()) {
            if (typeof w.focusShow === "function")
                w.focusShow()
            event.accepted = true
        } else {
            event.accepted = false
        }
    }

    function grow() {
        growing.stop()
        if (!Motion.enabled) {
            scale = 1
            opacity = 1
            return
        }
        growing.restart()
    }
    onVisibleChanged: if (visible) grow()
    Component.onCompleted: if (visible) grow()

    ParallelAnimation {
        id: growing
        NumberAnimation {
            target: root
            property: "scale"
            from: Motion.popoverFrom
            to: 1
            duration: Motion.normal
            easing.type: Easing.Bezier
            easing.bezierCurve: Motion.curve
        }
        NumberAnimation {
            target: root
            property: "opacity"
            from: 0
            to: 1
            duration: Motion.normal
            easing.type: Easing.Bezier
            easing.bezierCurve: Motion.curve
        }
        // Grown: the glass looks again at where it is (it was placed while
        // still a little smaller).
        onFinished: if (glass.item) glass.item.place()
    }
}
