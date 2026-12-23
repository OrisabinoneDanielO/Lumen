import QtQuick
import QtQuick.Layouts

// Updates (optional, off until asked): checks whether a newer Lumen has been
// published and, if so, opens its download page. Lumen never downloads or
// installs anything by itself.
GlassPopup {
    id: root

    required property QtObject updates
    // For "Copy diagnostics" (null: the section is left out).
    property QtObject diagnostics: null
    signal closeRequested()
    growFrom: Item.TopLeft

    width: Theme.popoverNarrow
    height: Math.min(column.implicitHeight + 2 * Theme.popoverPadding, roomBelow)

    Flickable {
        id: flick
        anchors.fill: parent
        anchors.margins: Theme.popoverPadding
        contentWidth: width
        contentHeight: column.implicitHeight
        clip: true
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: column
            width: flick.width
            spacing: 8

            PopoverHeader {
                title: qsTr("UPDATES")
                onCloseRequested: root.closeRequested()
            }
            LText {
                objectName: "updateStatus"
                Layout.fillWidth: true
                text: root.updates.status !== "" ? root.updates.status
                                                  : qsTr("Lumen only looks for updates when you ask. It never installs anything by itself.")
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: Theme.fontCaption
                color: root.updates.available ? Theme.accentText : Theme.text
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                LButton {
                    size: "small"
                    objectName: "updateCheck"
                    text: root.updates.checking ? qsTr("Checking…") : qsTr("Check now")
                    enabled: !root.updates.checking
                    onClicked: root.updates.check()
                }
                LButton {
                    size: "small"
                    objectName: "updateDownload"
                    visible: root.updates.available
                    text: qsTr("Download %1").arg(root.updates.latestVersion)
                    variant: "primary"
                    onClicked: root.updates.openDownload()
                }
                Item { Layout.fillWidth: true }
            }
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 1
                color: Theme.border
            }
            RowLayout {
                Layout.fillWidth: true
                LText {
                    Layout.fillWidth: true
                    text: qsTr("Check when Lumen starts")
                    font.pixelSize: Theme.fontCaption
                }
                LButton {
                    size: "small"
                    objectName: "updateAutomatic"
                    text: root.updates.automatic ? qsTr("On") : qsTr("Off")
                    variant: root.updates.automatic ? "primary" : "default"
                    onClicked: root.updates.automatic = !root.updates.automatic
                }
            }
            LText {
                Layout.fillWidth: true
                text: qsTr("A check asks GitHub, where Lumen is published, for the newest version. Nothing about you or this computer is sent.")
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: Theme.fontCaption
                color: Theme.textMuted
            }
            Rectangle {
                visible: root.diagnostics !== null
                Layout.fillWidth: true
                implicitHeight: 1
                color: Theme.border
            }
            RowLayout {
                visible: root.diagnostics !== null
                Layout.fillWidth: true
                LText {
                    Layout.fillWidth: true
                    text: qsTr("Something wrong? Save a report to send with your bug report.")
                    font.pixelSize: Theme.fontCaption
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
                LButton {
                    size: "small"
                    objectName: "copyDiagnostics"
                    text: qsTr("Copy diagnostics")
                    onClicked: root.diagnostics.save()
                }
            }
            LText {
                objectName: "diagnosticsStatus"
                visible: root.diagnostics !== null && root.diagnostics.status !== ""
                Layout.fillWidth: true
                text: root.diagnostics ? root.diagnostics.status : ""
                wrapMode: Text.WrapAnywhere
                elide: Text.ElideNone
                font.pixelSize: Theme.fontCaption
                color: Theme.textMuted
            }
        }
    }
}
