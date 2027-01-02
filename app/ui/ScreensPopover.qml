import QtQuick
import QtQuick.Layouts
import QtQuick.Window

// The screen setup: every connected screen shows its number in large type,
// and here the operator says which one is the main output, which the stage
// display, and which shows nothing. Opens by itself the first time a set of
// screens is connected; Plan ▾ → Screens… opens it later.
GlassPopup {
    id: root
    ContextMenu {
        id: rowMenu
        objectName: "screenSetMenu"
    }


    required property QtObject setup
    signal closeRequested()
    growFrom: Item.Center

    width: Theme.popoverWide
    height: Math.min(column.implicitHeight + 2 * Theme.popoverPadding, Window.height - 48)

    // Takes the keyboard while open: Escape or Return closes it, and no other
    // key reaches the live shortcuts.
    focus: true
    Component.onCompleted: forceActiveFocus()
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Escape || event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
            root.closeRequested()
        event.accepted = true
    }

    function roleColour(role) {
        return role === "main" ? Theme.live : role === "stage" ? Theme.next : role === "operator" ? Theme.ok : Theme.unknown
    }
    // The same as words (the accent's text shades read on the panels).
    function roleTextColour(role) {
        return role === "main" ? Theme.liveText : role === "stage" ? Theme.nextText : roleColour(role)
    }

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
            spacing: 10

            PopoverHeader {
                title: qsTr("SCREENS")
                onCloseRequested: root.closeRequested()
            }
            LText {
                Layout.fillWidth: true
                text: qsTr("Each screen now shows its number. Choose what each one shows; the outputs move as you choose, and Lumen remembers it for these screens.")
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: Theme.fontCaption
                color: Theme.textMuted
            }

            // An output is not where it was put (some desktops decide that).
            Rectangle {
                objectName: "screensPlacement"
                Layout.fillWidth: true
                visible: root.setup.placementWarning !== "" || (root.setup.onWayland && root.setup.viaXWayland)
                implicitHeight: placementColumn.implicitHeight + 16
                radius: 6
                color: Theme.warnBackground
                border.color: Theme.warnBorder
                ColumnLayout {
                    id: placementColumn
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 6
                    LText {
                        Layout.fillWidth: true
                        visible: root.setup.placementWarning !== ""
                        text: root.setup.placementWarning
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                        color: Theme.warnText
                        font.pixelSize: Theme.fontCaption
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: root.setup.onWayland
                        LText {
                            Layout.fillWidth: true
                            text: qsTr("Place outputs through XWayland (can put each output on its chosen screen on this desktop)")
                            wrapMode: Text.WordWrap
                            elide: Text.ElideNone
                            color: Theme.warnHint
                            font.pixelSize: Theme.fontCaption
                        }
                        LButton {
                            size: "small"
                            objectName: "screensXWayland"
                            text: root.setup.viaXWayland ? qsTr("On") : qsTr("Off")
                            variant: root.setup.viaXWayland ? "primary" : "default"
                            onClicked: root.setup.viaXWayland = !root.setup.viaXWayland
                        }
                    }
                }
            }

            // The arrangement, as in the system's display settings.
            Item {
                id: arrangement
                Layout.fillWidth: true
                Layout.preferredHeight: 130
                // As large as fits, centred.
                readonly property real scale: Math.min(width / Math.max(0.01, root.setup.spanX),
                                                       height / Math.max(0.01, root.setup.spanY))
                readonly property real offsetX: (width - root.setup.spanX * scale) / 2
                readonly property real offsetY: (height - root.setup.spanY * scale) / 2
                Repeater {
                    model: root.setup.screens
                    delegate: Rectangle {
                        required property int number
                        required property string role
                        required property real areaX
                        required property real areaY
                        required property real areaW
                        required property real areaH
                        objectName: "screenTile-" + number
                        x: arrangement.offsetX + areaX * arrangement.scale + 2
                        y: arrangement.offsetY + areaY * arrangement.scale + 2
                        width: Math.max(24, areaW * arrangement.scale - 4)
                        height: Math.max(16, areaH * arrangement.scale - 4)
                        radius: 4
                        color: Theme.raised
                        border.color: root.roleColour(role)
                        border.width: 2
                        LText {
                            anchors.centerIn: parent
                            text: parent.number
                            font.pixelSize: Math.max(12, parent.height * 0.45)
                            font.weight: Font.Bold
                            color: root.roleTextColour(parent.role)
                        }
                    }
                }
            }

            Repeater {
                model: root.setup.screens
                delegate: Rectangle {
                    id: row
                    required property int index
                    required property int number
                    required property string name
                    required property string size
                    required property string role
                    required property bool operator
                    required property real overscan
                    objectName: "screenRow-" + number
                    Layout.fillWidth: true
                    implicitHeight: row.operator ? 52 : 86
                    radius: 6
                    color: Theme.panel
                    border.color: Theme.border

                    RowLayout {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        height: 52
                        anchors.leftMargin: 10
                        anchors.rightMargin: 8
                        spacing: 10
                        LText {
                            text: row.number
                            font.pixelSize: 22
                            font.weight: Font.Bold
                            color: root.roleTextColour(row.role)
                            Layout.preferredWidth: 24
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            LText {
                                Layout.fillWidth: true
                                text: row.name
                                font.weight: Font.Medium
                                font.pixelSize: Theme.fontCaption
                            }
                            LText {
                                Layout.fillWidth: true
                                text: row.operator ? qsTr("%1 · this screen (the operator window)").arg(row.size) : row.size
                                font.pixelSize: Theme.fontCaption
                                color: Theme.textMuted
                            }
                        }
                        Row {
                            visible: !row.operator
                            spacing: 4
                            Repeater {
                                model: [
                                    { key: "main", label: qsTr("Main output") },
                                    { key: "stage", label: qsTr("Stage") },
                                    { key: "none", label: qsTr("Not used") }
                                ]
                                delegate: LButton {
                                    size: "small"
                                    required property var modelData
                                    objectName: "screenRole-" + row.number + "-" + modelData.key
                                    text: modelData.label
                                    variant: row.role === modelData.key ? "primary" : "default"
                                    onClicked: root.setup.setRole(row.index, modelData.key)
                                }
                            }
                        }
                    }
                    // Overscan margin: for a TV that cuts off the edges of the
                    // picture (better: turn on the TV's Just Scan or Screen Fit).
                    RowLayout {
                        visible: !row.operator
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        height: 34
                        anchors.leftMargin: 44
                        anchors.rightMargin: 8
                        anchors.bottomMargin: 4
                        spacing: 6
                        LText {
                            Layout.fillWidth: true
                            text: qsTr("Overscan margin (if the TV cuts off the edges)")
                            font.pixelSize: Theme.fontCaption
                            color: Theme.textMuted
                        }
                        LButton {
                            size: "small"
                            objectName: "screenOverscanLess-" + row.number
                            implicitWidth: 26
                            text: "−"
                            enabled: row.overscan > 0
                            tip: qsTr("Less")
                            onClicked: root.setup.setOverscan(row.index, row.overscan - 0.5)
                        }
                        LText {
                            objectName: "screenOverscan-" + row.number
                            Layout.preferredWidth: 40
                            horizontalAlignment: Text.AlignHCenter
                            text: qsTr("%1%").arg(row.overscan.toLocaleString(Qt.locale(), "f", row.overscan % 1 === 0 ? 0 : 1))
                            font.pixelSize: Theme.fontCaption
                        }
                        LButton {
                            size: "small"
                            objectName: "screenOverscanMore-" + row.number
                            implicitWidth: 26
                            text: "+"
                            enabled: row.overscan < 5
                            tip: qsTr("More")
                            onClicked: root.setup.setOverscan(row.index, row.overscan + 0.5)
                        }
                    }
                }
            }

            // Screen sets: save which screen the main output and the stage are
            // on under a name, and put them back in one click.
            SectionLabel { text: qsTr("SCREEN SETS") }
            Flow {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: root.setup.setNames
                    delegate: Row {
                        id: setChip
                        required property string modelData
                        spacing: 2
                        LButton {
                            size: "small"
                            objectName: "screenSet-" + setChip.modelData
                            text: setChip.modelData
                            onClicked: root.setup.recallSet(setChip.modelData)
                            ContextArea {
                                onRequested: (x, y, keyboard) => rowMenu.popup(parent, x, y, keyboard, [
                                    { name: "screenSetMenuUse", text: qsTr("Use"),
                                      run: () => root.setup.recallSet(setChip.modelData) },
                                    { name: "screenSetMenuRemove", text: qsTr("Remove"), danger: true, confirm: true,
                                      run: () => root.setup.deleteSet(setChip.modelData) }
                                ])
                            }
                        }
                        RemoveButton {
                            objectName: "screenSetDelete-" + setChip.modelData
                            label: "✕"
                            onConfirmed: root.setup.deleteSet(setChip.modelData)
                        }
                    }
                }
            }
            LText {
                Layout.fillWidth: true
                visible: root.setup.setNames.length === 0
                text: qsTr("No sets yet. Arrange the screens above, name the arrangement and save it, for example Sunday or Midweek.")
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: Theme.fontCaption
                color: Theme.textMuted
            }
            LText {
                objectName: "screenSetMessage"
                Layout.fillWidth: true
                visible: root.setup.setMessage !== ""
                text: root.setup.setMessage
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: Theme.fontCaption
                color: Theme.warnText
            }
            RowLayout {
                Layout.fillWidth: true
                SearchField {
                    id: setName
                    objectName: "screenSetNameField"
                    inputName: "screenSetName"
                    Layout.fillWidth: true
                    placeholder: qsTr("Name this arrangement, e.g. Sunday")
                    onAccepted: saveSet.clicked()
                }
                LButton {
                    id: saveSet
                    objectName: "screenSetSave"
                    text: qsTr("Save set")
                    onClicked: {
                        if (root.setup.saveSet(setName.text))
                            setName.text = ""
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Item { Layout.fillWidth: true }
                LButton {
                    objectName: "screensDone"
                    text: qsTr("Done")
                    variant: "primary"
                    onClicked: root.closeRequested()
                }
            }
        }
    }
}
