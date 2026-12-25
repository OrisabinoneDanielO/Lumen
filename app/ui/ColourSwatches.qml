import QtQuick

// A row of colour dots to pick from (the editor's text and shape colours,
// prop colours). current: the colour chosen now ("#RRGGBB"), ringed.
// With a name, each dot is "<name>-RRGGBB" (for tests and accessibility).
// The last dot ("<name>-more") opens the full ColourPicker; a colour chosen
// there that is not a dot shows as an extra ringed dot ("<name>-custom").
Row {
    id: swatches
    property string current
    property string name
    property var colours: ["#FFFFFF", "#F2C38B", "#F08A24", "#E5484D", "#5B8DEF", "#70AD47", "#171A20", "#000000"]
    signal picked(string colour)
    spacing: 6
    readonly property bool custom: current !== "" && colours.indexOf(current.toUpperCase()) < 0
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
    Rectangle {
        objectName: swatches.name !== "" ? swatches.name + "-custom" : ""
        visible: swatches.custom
        width: 24
        height: 24
        radius: 12
        color: swatches.custom ? swatches.current : "transparent"
        border.width: 3
        border.color: Theme.next
        Accessible.role: Accessible.StaticText
        Accessible.name: swatches.current
    }
    Rectangle {
        id: more
        objectName: swatches.name !== "" ? swatches.name + "-more" : "colourMore"
        width: 24
        height: 24
        radius: 12
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#E5484D" }
            GradientStop { position: 0.33; color: "#FFD54F" }
            GradientStop { position: 0.66; color: "#26A69A" }
            GradientStop { position: 1.0; color: "#5B8DEF" }
        }
        border.color: Theme.border
        LText { anchors.centerIn: parent; text: "+"; font.pixelSize: 15; font.bold: true; color: "white" }
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("More colours")
        Loader {
            anchors.fill: parent
            active: moreMouse.containsMouse
            sourceComponent: LToolTip { text: qsTr("More colours") }
        }
        MouseArea {
            id: moreMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                if (!swatches.picker) {
                    swatches.picker = pickerComponent.createObject(swatches)
                    swatches.picker.picked.connect(c => swatches.picked(c))
                }
                swatches.picker.openUnder(more, swatches.current)
            }
        }
    }
    property var picker: null // made on first use
    Component {
        id: pickerComponent
        ColourPicker {}
    }
}
