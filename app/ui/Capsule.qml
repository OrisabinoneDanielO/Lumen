import QtQuick

// A group of floating controls in a row (design/mockups/Appearance.html):
// with glass, a clear glass capsule around them (GlassPanel kind "capsule":
// a tint, a flat rim and an inner line, no blur); without glass, just the
// row, laid out exactly as before (no padding, nothing drawn).
//
// Buttons inside set `capsule: true` (LButton), so with glass their own fill
// goes and they become pills on the capsule; Live/warn/black fills stay.
Item {
    id: root
    objectName: "capsule"

    default property alias content: row.data
    property alias spacing: row.spacing
    // Padding around the row, only with glass.
    property real padding: 4
    property real sidePadding: padding
    // Stretch the row to the capsule's width (Previous/Next).
    property bool fill: false
    readonly property real pad: Theme.glass ? padding : 0
    readonly property real sidePad: Theme.glass ? sidePadding : 0

    implicitWidth: row.implicitWidth + 2 * sidePad
    implicitHeight: row.implicitHeight + 2 * pad

    Loader {
        anchors.fill: parent
        z: -1
        active: Theme.glass && root.visible
        sourceComponent: GlassPanel { kind: "capsule" }
    }
    Row {
        id: row
        x: root.sidePad
        y: root.pad
        width: root.fill ? root.width - 2 * root.sidePad : implicitWidth
    }
}
