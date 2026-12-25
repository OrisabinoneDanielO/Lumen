import QtQuick
import QtQuick.Layouts

// The top of every popover: its title (small upper-case words), optionally a
// button or two for what the popover is for (Turn on, Off the stage display),
// and the close x. Put the extra buttons inside it.
RowLayout {
    id: root
    objectName: "popoverHeader"

    property string title
    signal closeRequested()
    default property alias actions: actionRow.data
    property string closeName: "popoverClose"

    Layout.fillWidth: true
    spacing: Theme.space2

    SectionLabel {
        Layout.fillWidth: true
        text: root.title
    }
    RowLayout {
        id: actionRow
        spacing: Theme.space1
    }
    LButton {
        objectName: root.closeName
        text: "✕"
        tip: qsTr("Close")
        size: "small"
        variant: "ghost"
        Accessible.name: qsTr("Close")
        onClicked: root.closeRequested()
    }
}
