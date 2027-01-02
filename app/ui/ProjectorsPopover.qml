import QtQuick
import QtQuick.Layouts

// Projector control over the network (PJLink): the projectors Lumen knows,
// how each one is (on, off, warming up, cooling down, not reachable), and
// buttons to switch it on or off, pick its input and blank its picture.
// Opens from Plan ▾ → Projectors…; it asks the projectors every few seconds
// while it is open.
GlassPopup {
    id: root
    // A projector's menu: its buttons, and Remove in two clicks.
    function openProjectorMenu(row, x, y, keyboard) {
        const index = row.index
        const on = row.status === "on" || row.status === "warming"
        rowMenu.popup(row, x, y, keyboard, [
            { name: "projectorMenuPower", text: on ? qsTr("Power off") : qsTr("Power on"),
              run: () => root.projectors.togglePower(index) },
            { name: "projectorMenuBlank", text: row.blank ? qsTr("Show picture") : qsTr("Blank"),
              run: () => root.projectors.toggleBlank(index) },
            { name: "projectorMenuRemove", text: qsTr("Remove"), danger: true, confirm: true,
              run: () => { root.inputsFor = -1; root.projectors.removeProjector(index) } }
        ])
    }
    ContextMenu {
        id: rowMenu
        objectName: "projectorMenu"
    }


    required property QtObject projectors
    signal closeRequested()
    growFrom: Item.TopLeft

    // The projector whose inputs are listed, or -1.
    property int inputsFor: -1
    property bool adding: false

    width: Theme.popoverWide
    height: Math.min(column.implicitHeight + 24, roomBelow)

    Component.onCompleted: projectors.polling = true
    Component.onDestruction: projectors.polling = false

    function statusColour(status) {
        return status === "on" ? Theme.ok : status === "warming" || status === "cooling" ? Theme.next
             : status === "off" ? Theme.unknown : status === "unknown" ? Theme.unknown : Theme.warnText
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
        spacing: 8

        PopoverHeader {
            title: qsTr("PROJECTORS")
            onCloseRequested: root.closeRequested()
            LButton {
                size: "small"
                objectName: "projectorAdd"
                text: root.adding ? qsTr("Cancel") : qsTr("Add projector")
                onClicked: root.adding = !root.adding
            }
        }
        LText {
            Layout.fillWidth: true
            visible: root.projectors.projectors.count === 0 && !root.adding
            text: qsTr("No projectors yet. Add one by its IP address (it must support PJLink and be on the same network).")
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            font.pixelSize: Theme.fontCaption
            color: Theme.textMuted
        }

        // A new projector.
        ColumnLayout {
            objectName: "projectorForm"
            Layout.fillWidth: true
            visible: root.adding
            spacing: 6
            SearchField {
                id: nameField
                objectName: "projectorName"
                inputName: "projectorNameText"
                Layout.fillWidth: true
                placeholder: qsTr("Name (Main hall)")
            }
            SearchField {
                id: hostField
                objectName: "projectorHost"
                inputName: "projectorHostText"
                Layout.fillWidth: true
                placeholder: qsTr("IP address (192.168.1.20)")
            }
            SearchField {
                id: passwordField
                objectName: "projectorPassword"
                inputName: "projectorPasswordText"
                Layout.fillWidth: true
                placeholder: qsTr("Password (if it has one)")
            }
            RowLayout {
                Layout.fillWidth: true
                LText {
                    objectName: "projectorProblem"
                    Layout.fillWidth: true
                    text: root.projectors.message
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    font.pixelSize: Theme.fontCaption
                    color: Theme.warnText
                }
                LButton {
                    size: "small"
                    objectName: "projectorSave"
                    text: qsTr("Add")
                    variant: "primary"
                    onClicked: {
                        if (root.projectors.addProjector(nameField.text, hostField.text, passwordField.text)) {
                            nameField.text = hostField.text = passwordField.text = ""
                            root.adding = false
                        }
                    }
                }
            }
        }

        Repeater {
            model: root.projectors.projectors
            delegate: Item {
                id: row
                required property int index
                required property string name
                required property string host
                required property string status
                required property string statusText
                required property string detail
                required property bool blank
                required property var inputs
                required property string input
                Layout.fillWidth: true
                implicitHeight: rowLayout.implicitHeight
                ColumnLayout {
                    id: rowLayout
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 4

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        Rectangle {
                            width: 10
                            height: 10
                            radius: 5
                            color: root.statusColour(row.status)
                        }
                        LText {
                            Layout.fillWidth: true
                            text: row.name
                            font.pixelSize: Theme.fontBody
                            font.weight: Font.DemiBold
                        }
                        LText {
                            objectName: "projectorStatus-" + row.index
                            text: row.statusText
                            font.pixelSize: Theme.fontCaption
                            color: root.statusColour(row.status)
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 4
                        LText {
                            Layout.fillWidth: true
                            text: row.host
                            font.pixelSize: Theme.fontCaption
                            color: Theme.textMuted
                        }
                        LButton {
                            size: "small"
                            objectName: "projectorPower-" + row.index
                            text: row.status === "on" || row.status === "warming" ? qsTr("Power off") : qsTr("Power on")
                            variant: row.status === "on" || row.status === "warming" ? "default" : "primary"
                            onClicked: root.projectors.togglePower(row.index)
                        }
                        LButton {
                            size: "small"
                            objectName: "projectorInput-" + row.index
                            text: qsTr("Input")
                            variant: root.inputsFor === row.index ? "primary" : "default"
                            enabled: row.inputs.length > 0
                            onClicked: root.inputsFor = root.inputsFor === row.index ? -1 : row.index
                        }
                        LButton {
                            size: "small"
                            objectName: "projectorBlank-" + row.index
                            text: row.blank ? qsTr("Show picture") : qsTr("Blank")
                            variant: row.blank ? "primary" : "default"
                            onClicked: root.projectors.toggleBlank(row.index)
                        }
                        RemoveButton {
                            objectName: "projectorRemove-" + row.index
                            label: "✕"
                            onConfirmed: {
                                root.inputsFor = -1
                                root.projectors.removeProjector(row.index)
                            }
                        }
                    }
                    LText {
                        Layout.fillWidth: true
                        visible: row.detail !== ""
                        text: row.detail
                        font.pixelSize: Theme.fontCaption
                        color: Theme.warnText
                    }
                    Flow {
                        Layout.fillWidth: true
                        visible: root.inputsFor === row.index
                        spacing: 4
                        Repeater {
                            model: row.inputs
                            delegate: LButton {
                                size: "small"
                                required property var modelData
                                objectName: "projectorInputChoice-" + row.index + "-" + modelData.code
                                text: modelData.name
                                variant: row.input === modelData.code ? "primary" : "default"
                                onClicked: root.projectors.selectInput(row.index, modelData.code)
                            }
                        }
                    }
                }
                ContextArea {
                    onRequested: (x, y, keyboard) => root.openProjectorMenu(row, x, y, keyboard)
                }
            }
        }

        LText {
            Layout.fillWidth: true
            visible: root.projectors.message !== "" && !root.adding
            text: root.projectors.message
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            font.pixelSize: Theme.fontCaption
            color: Theme.warnText
        }

        SectionLabel { text: qsTr("WITH LUMEN") }
        Repeater {
            model: [{ key: "onAtStart", label: qsTr("Turn projectors on when Lumen starts") },
                    { key: "offAtClose", label: qsTr("Turn projectors off when Lumen closes") }]
            delegate: RowLayout {
                id: option
                required property var modelData
                Layout.fillWidth: true
                spacing: 6
                LText {
                    Layout.fillWidth: true
                    text: option.modelData.label
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    font.pixelSize: Theme.fontCaption
                }
                LButton {
                    size: "small"
                    objectName: "projectorOption-" + option.modelData.key
                    text: root.projectors[option.modelData.key] ? qsTr("On") : qsTr("Off")
                    variant: root.projectors[option.modelData.key] ? "primary" : "default"
                    onClicked: root.projectors[option.modelData.key] = !root.projectors[option.modelData.key]
                }
            }
        }
    }
    }
}
