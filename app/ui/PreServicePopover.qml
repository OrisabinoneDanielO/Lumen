import QtQuick
import QtQuick.Layouts
import QtQuick.Window

// "Check before the service" (Plan menu): one list of what was checked, each
// with a tick, a warning or a cross and, if there is a problem, a plain-words
// fix. A row about a plan item selects that item when clicked. "Check again"
// runs it again. It scrolls (and stays inside the window) when the list is long.
GlassPopup {
    id: root

    required property QtObject check
    signal closeRequested()
    // A plan item's row was clicked.
    signal itemRequested(int index)
    growFrom: Item.TopRight

    objectName: "preServicePopover"
    width: Math.min(460, Window.width - 32)
    height: Math.min(column.implicitHeight + 24, 560, roomBelow)

    Component.onCompleted: check.run()

    function glyph(status) { return status === "ok" ? "✓" : status === "warn" ? "⚠" : "✗" }
    function colour(status) { return status === "ok" ? Theme.ok : status === "warn" ? Theme.warnHint : Theme.warnText } // a fail keeps the warning red (Live is green)

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 12
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            SectionLabel { text: qsTr("CHECK BEFORE THE SERVICE") }
            Item { Layout.fillWidth: true }
            LButton {
                objectName: "preServiceAgain"
                implicitHeight: 28
                radius: 6
                fontSize: 11
                text: qsTr("Check again")
                onClicked: root.check.run()
            }
            LButton {
                objectName: "preServiceClose"
                implicitHeight: 28
                implicitWidth: 28
                radius: 6
                fontSize: 13
                variant: "ghost"
                text: "×"
                Accessible.name: qsTr("Close")
                onClicked: root.closeRequested()
            }
        }

        LText {
            objectName: "preServiceSummary"
            Layout.fillWidth: true
            text: root.check.problems === 0 ? qsTr("Everything looks ready.")
                  : qsTr("%1 thing(s) to look at.").arg(root.check.problems)
            color: root.colour(root.check.overall)
            font.pixelSize: 12
            font.bold: true
        }

        Flickable {
            id: list
            objectName: "preServiceList"
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: Math.min(contentHeight, 440)
            Layout.minimumHeight: Math.min(contentHeight, 80)
            clip: true
            contentWidth: width
            contentHeight: rows.childrenRect.height
            boundsBehavior: Flickable.StopAtBounds

            Column {
            id: rows
            width: list.width
            spacing: 2
            Repeater {
            model: root.check.results

            delegate: Rectangle {
                id: row
                required property int index
                required property var modelData
                readonly property bool clickable: modelData.status !== "ok" && modelData.itemIndex >= 0
                objectName: "preServiceRow-" + index
                property string status: modelData.status
                property string rowId: modelData.id
                width: rows.width
                height: text.implicitHeight + 12
                radius: 6
                color: rowArea.containsMouse && clickable ? Theme.raised : "transparent"

                RowLayout {
                    id: text
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 6
                    spacing: 8
                    LText {
                        Layout.alignment: Qt.AlignTop
                        Layout.preferredWidth: 16
                        text: root.glyph(row.modelData.status)
                        color: root.colour(row.modelData.status)
                        font.pixelSize: 14
                        font.bold: true
                    }
                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 1
                        LText {
                            Layout.fillWidth: true
                            text: row.modelData.title
                            wrapMode: Text.WordWrap
                            elide: Text.ElideNone
                            font.pixelSize: 12
                        }
                        LText {
                            Layout.fillWidth: true
                            visible: row.modelData.detail !== ""
                            text: row.modelData.detail
                            wrapMode: Text.WordWrap
                            elide: Text.ElideNone
                            color: Theme.textMuted
                            font.pixelSize: 11
                        }
                    }
                }
                MouseArea {
                    id: rowArea
                    objectName: "preServiceRowClick-" + row.index
                    anchors.fill: parent
                    enabled: row.clickable
                    hoverEnabled: true
                    cursorShape: row.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: root.itemRequested(row.modelData.itemIndex)
                }
            }
            }
            }
        }
    }
}
