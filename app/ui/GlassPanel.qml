import QtQuick
import QtQuick.Window

// A panel's glass (design/mockups/Appearance.html, Dark and Light glass): the
// window's backdrop under it, blurred, then a translucent tint, a 1 px rim and
// a brighter top edge. Put it behind a panel's content (z: -1, in a Loader
// active only while Theme.glass), so words and controls draw over it at full
// opacity; Preview, Live and slide pictures are drawn over it too and stay
// solid: glass is never put over a slide or a video.
//
// The blur is not done here: the window's GlassBackdrop blurred its static
// gradient once, and each panel shows its own part of that one texture.
Item {
    id: root
    objectName: "glassPanel"

    // The toolbar is a little clearer than the content panels.
    property bool bar: false
    property real radius: Theme.glassRadius
    readonly property Item backdrop: {
        const w = root.Window.window
        return w && w.glassBackdrop ? w.glassBackdrop : null
    }

    // Where this panel is in its window, to show the right part of the
    // texture. Positions change with layout (a panel border dragged, the
    // window resized), so look again when this or one of its parents moves.
    property point origin: Qt.point(0, 0)
    function place() {
        origin = root.mapToItem(null, 0, 0)
    }
    Component.onCompleted: place()
    onWidthChanged: place()
    onHeightChanged: place()
    Connections {
        target: root.parent
        function onXChanged() { root.place() }
        function onYChanged() { root.place() }
    }
    Connections {
        target: root.parent ? root.parent.parent : null
        function onXChanged() { root.place() }
        function onYChanged() { root.place() }
    }
    Connections {
        target: root.parent && root.parent.parent ? root.parent.parent.parent : null
        function onXChanged() { root.place() }
        function onYChanged() { root.place() }
    }

    // The texture in three strips (top, middle, bottom) that leave out the
    // corner squares, so nothing of it shows outside the rounded corners.
    Repeater {
        model: root.backdrop ? 3 : 0
        Item {
            required property int index
            readonly property real r: Math.min(root.radius, root.height / 2, root.width / 2)
            x: index === 1 ? 0 : r
            y: index === 0 ? 0 : index === 1 ? r : root.height - r
            width: index === 1 ? root.width : root.width - 2 * r
            height: index === 1 ? root.height - 2 * r : r
            clip: true
            ShaderEffect {
                x: -root.origin.x - parent.x
                y: -root.origin.y - parent.y
                width: root.backdrop ? root.backdrop.width : 0
                height: root.backdrop ? root.backdrop.height : 0
                property variant source: root.backdrop ? root.backdrop.blurred : null
            }
        }
    }
    Rectangle {
        objectName: "glassTint"
        anchors.fill: parent
        radius: root.radius
        color: root.bar ? Theme.glassBarTint : Theme.glassTint
        border.width: 1
        border.color: Theme.glassStroke
    }
    // Light from above: the top of the rim brighter.
    Item {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: root.radius * 0.6
        clip: true
        Rectangle {
            width: parent.width
            height: root.radius * 2 + 2
            radius: root.radius
            color: Theme.clear
            border.width: 1
            border.color: Theme.glassHighlight
        }
    }
}
