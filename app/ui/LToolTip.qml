import QtQuick
import QtQuick.Controls.Basic

// A short word on what a sign-only button or light is, after a moment's hover,
// in the theme's popup colours. Made while the pointer is over it.
Item {
    id: root

    property string text

    anchors.fill: parent

    ToolTip {
        id: tooltip
        objectName: "toolTip"
        visible: true
        delay: 600
        // Under a button at the top of the window, over it elsewhere, so it
        // never covers the thing pointed at.
        y: root.mapToItem(null, 0, 0).y < 60 ? root.height + 4 : -implicitHeight - 4
        text: root.text
        padding: 7
        leftPadding: 10
        rightPadding: 10
        contentItem: LText {
            text: tooltip.text
            font.pixelSize: Theme.fontCaption
        }
        background: Rectangle {
            radius: Theme.controlRadius - 2
            color: Theme.popupFill
            border.color: Theme.popupStroke
        }
    }
}
