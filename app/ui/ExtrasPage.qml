import QtQuick
import QtQuick.Layouts

// The first-start Extras page: shown once, on the very first launch, over a
// dimmed window. A few optional extras, each a tick box, then Continue; Skip
// (or Escape) chooses nothing. It is never shown again.
GlassPopup {
    id: root

    required property QtObject extras
    signal closeRequested()
    growFrom: Item.Center

    width: 520
    height: column.implicitHeight + 24

    focus: true
    Component.onCompleted: forceActiveFocus()
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Escape)
            root.extras.skipFirstStart()
        event.accepted = true
    }

    property bool bibles: false
    property bool samples: false
    property bool stage: false

    component Choice: LButton {
        property bool on: false
        property string detail
        Layout.fillWidth: true
        implicitHeight: 44
        radius: 6
        fontSize: 12
        variant: on ? "primary" : "default"
    }

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 12
        spacing: 10

        SectionLabel {
            Layout.fillWidth: true
            text: qsTr("WELCOME TO LUMEN")
        }
        LText {
            Layout.fillWidth: true
            text: qsTr("Lumen is ready to use. You can add a few extras now, or skip this and add them later. You will not be asked again.")
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            font.pixelSize: 11
            color: Theme.textMuted
        }
        Choice {
            objectName: "extrasBibles"
            on: root.bibles
            text: (root.bibles ? "✓ " : "") + qsTr("More Bible translations")
            onClicked: root.bibles = !root.bibles
        }
        Choice {
            objectName: "extrasSamples"
            on: root.samples
            text: (root.samples ? "✓ " : "") + qsTr("Sample songs and themes")
            onClicked: root.samples = !root.samples
        }
        Choice {
            objectName: "extrasStage"
            on: root.stage
            text: (root.stage ? "✓ " : "") + qsTr("Stage display")
            onClicked: root.stage = !root.stage
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            Item { Layout.fillWidth: true }
            LButton {
                objectName: "extrasSkip"
                text: qsTr("Skip")
                variant: "ghost"
                implicitHeight: 30
                onClicked: root.extras.skipFirstStart()
            }
            LButton {
                objectName: "extrasContinue"
                text: qsTr("Continue")
                variant: "primary"
                implicitHeight: 30
                onClicked: root.extras.finishFirstStart(root.bibles, root.samples, root.stage)
            }
        }
    }
}
