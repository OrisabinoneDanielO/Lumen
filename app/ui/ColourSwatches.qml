import QtQuick

// A row of colour dots to pick from (the editor's text and shape colours,
// prop colours). current: the colour chosen now ("#RRGGBB"), ringed.
// With a name, each dot is "<name>-RRGGBB" (for tests and accessibility).
Row {
    id: swatches
    property string current
    property string name
    property var colours: ["#FFFFFF", "#F2C38B", "#F08A24", "#E5484D", "#5B8DEF", "#70AD47", "#171A20", "#000000"]
    signal picked(string colour)
    spacing: 6
    Repeater {
        model: swatches.colours
        delegate: Rectangle {
            required property string modelData
            objectName: swatches.name !== "" ? swatches.name + "-" + modelData.substring(1) : ""
            width: 24
            height: 24
            radius: 12
            color: modelData
            border.width: swatches.current.toUpperCase() === modelData ? 3 : 1
            border.color: swatches.current.toUpperCase() === modelData ? Theme.next : Theme.border
            Accessible.role: Accessible.Button
            Accessible.name: modelData
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: swatches.picked(parent.modelData)
            }
        }
    }
}
