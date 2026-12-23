import QtQuick
import QtQuick.Layouts

// The stage display (batch 13): turn it on or off, pick its layout, and send
// a message to the stage only ("Repeat the last verse"); the audience never
// sees it.
GlassPopup {
    id: root

    required property QtObject stage
    // The operator controller: the shown song's transposition and capo.
    property QtObject controller: null
    signal closeRequested()
    growFrom: Item.TopRight

    property bool editing: false

    width: 420
    // Scrolls when the layout editor makes it taller than the window.
    height: Math.min(column.implicitHeight + 24, roomBelow)

    Flickable {
        id: flick
        objectName: "stageScroll"
        anchors.fill: parent
        anchors.margins: 12
        contentWidth: width
        contentHeight: column.implicitHeight
        clip: true
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

    ColumnLayout {
        id: column
        width: flick.width
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            SectionLabel {
                Layout.fillWidth: true
                text: qsTr("STAGE DISPLAY")
            }
            LButton {
                objectName: "stageToggle"
                text: root.stage.connected ? qsTr("Turn off") : qsTr("Turn on")
                variant: root.stage.connected ? "default" : "primary"
                implicitHeight: 28
                radius: 6
                onClicked: root.stage.toggle()
            }
            LButton {
                text: "✕"
                variant: "ghost"
                implicitHeight: 28
                onClicked: root.closeRequested()
            }
        }
        LText {
            Layout.fillWidth: true
            text: root.stage.connected
                  ? qsTr("Showing on the stage screen (or in a window when there is no third screen).")
                  : qsTr("Off. Turn it on to show current and next slides, the time and messages to the stage.")
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            font.pixelSize: 11
            color: Theme.textMuted
        }

        SectionLabel { text: qsTr("LAYOUT") }
        Repeater {
            model: root.stage.layouts
            delegate: Rectangle {
                id: choice
                required property int index
                required property string name
                required property string description
                objectName: "stageLayout-" + index
                Layout.fillWidth: true
                implicitHeight: 40
                radius: 6
                color: index === root.stage.layout ? Theme.selected : choiceMouse.containsMouse ? Theme.raised : "transparent"
                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    spacing: 0
                    LText {
                        text: choice.name
                        font.weight: Font.Medium
                        font.pixelSize: 12
                    }
                    LText {
                        text: choice.description
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                }
                MouseArea {
                    id: choiceMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.stage.layout = choice.index
                }
            }
        }

        // Your own layout: which elements show, and where (in per cent of the
        // screen). Saved under a name and chosen from the list above.
        RowLayout {
            Layout.fillWidth: true
            LButton {
                objectName: "stageCustomise"
                text: root.editing ? qsTr("Close the layout editor") : qsTr("Make your own layout…")
                implicitHeight: 28
                radius: 6
                onClicked: {
                    root.editing = !root.editing
                    if (root.editing)
                        root.stage.startDraft()
                }
            }
            Item { Layout.fillWidth: true }
            LButton {
                objectName: "stageDeleteLayout"
                visible: root.stage.layoutIsCustom
                text: qsTr("Delete this layout")
                implicitHeight: 28
                radius: 6
                onClicked: root.stage.deleteLayout(root.stage.layout)
            }
        }
        ColumnLayout {
            visible: root.editing
            Layout.fillWidth: true
            spacing: 4
            LText {
                Layout.fillWidth: true
                text: qsTr("Choose what shows, and its place and size on the screen (per cent: left, top, width, height).")
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: 11
                color: Theme.textMuted
            }
            Repeater {
                model: root.stage.draft
                delegate: Rectangle {
                    id: element
                    required property string elementId
                    required property string name
                    required property bool on
                    required property int px
                    required property int py
                    required property int pw
                    required property int ph
                    objectName: "stageElement-" + elementId
                    Layout.fillWidth: true
                    implicitHeight: 34
                    radius: 6
                    color: Theme.panel
                    border.color: Theme.border
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 8
                        anchors.rightMargin: 6
                        spacing: 4
                        LButton {
                            objectName: "stageElementOn-" + element.elementId
                            text: element.on ? qsTr("On") : qsTr("Off")
                            variant: element.on ? "primary" : "default"
                            implicitHeight: 24
                            implicitWidth: 44
                            radius: 6
                            onClicked: root.stage.setDraftShown(element.elementId, !element.on)
                        }
                        LText {
                            Layout.fillWidth: true
                            text: element.name
                            font.pixelSize: 12
                        }
                        Repeater {
                            model: [ { key: "px" }, { key: "py" }, { key: "pw" }, { key: "ph" } ]
                            delegate: Row {
                                id: stepper
                                required property var modelData
                                readonly property int value: element[modelData.key]
                                function move(by) {
                                    const v = { px: element.px, py: element.py, pw: element.pw, ph: element.ph }
                                    v[modelData.key] += by
                                    root.stage.setDraftPlace(element.elementId, v.px, v.py, v.pw, v.ph)
                                }
                                spacing: 0
                                enabled: element.on
                                opacity: element.on ? 1 : 0.4
                                LButton {
                                    objectName: "stageLess-" + element.elementId + "-" + stepper.modelData.key
                                    text: "−"
                                    variant: "ghost"
                                    implicitHeight: 24
                                    implicitWidth: 18
                                    onClicked: stepper.move(-5)
                                }
                                LText {
                                    objectName: "stageValue-" + element.elementId + "-" + stepper.modelData.key
                                    width: 24
                                    horizontalAlignment: Text.AlignHCenter
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: stepper.value
                                    font.pixelSize: 11
                                }
                                LButton {
                                    objectName: "stageMore-" + element.elementId + "-" + stepper.modelData.key
                                    text: "+"
                                    variant: "ghost"
                                    implicitHeight: 24
                                    implicitWidth: 18
                                    onClicked: stepper.move(5)
                                }
                            }
                        }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                SearchField {
                    id: layoutName
                    objectName: "stageLayoutNameField"
                    inputName: "stageLayoutName"
                    Layout.fillWidth: true
                    placeholder: qsTr("Name this layout, e.g. Pastor")
                    onAccepted: saveLayout.clicked()
                }
                LButton {
                    id: saveLayout
                    objectName: "stageSaveLayout"
                    text: qsTr("Save layout")
                    variant: "primary"
                    implicitHeight: 30
                    radius: 6
                    onClicked: {
                        if (root.stage.saveDraft(layoutName.text))
                            layoutName.text = ""
                    }
                }
            }
        }

        // Chords for the band: above the words on Now and Next. The
        // audience's outputs never show them.
        SectionLabel { text: qsTr("CHORDS") }
        RowLayout {
            Layout.fillWidth: true
            LText {
                Layout.fillWidth: true
                text: qsTr("Show chords on stage")
                font.pixelSize: 12
            }
            LButton {
                objectName: "stageShowChords"
                text: root.stage.showChords ? qsTr("On") : qsTr("Off")
                variant: root.stage.showChords ? "primary" : "default"
                implicitHeight: 28
                radius: 6
                onClicked: root.stage.showChords = !root.stage.showChords
            }
        }
        Repeater {
            model: [ { name: "chordTranspose", label: qsTr("Transpose (semitones)"), min: -11, max: 11 },
                     { name: "chordCapo", label: qsTr("Capo (fret)"), min: 0, max: 9 } ]
            delegate: RowLayout {
                id: stepRow
                required property var modelData
                readonly property bool isCapo: modelData.name === "chordCapo"
                readonly property int value: !root.controller ? 0 : isCapo ? root.controller.shownCapo : root.controller.shownTranspose
                objectName: modelData.name
                Layout.fillWidth: true
                enabled: !!root.controller && root.controller.shownIsSong
                opacity: enabled ? 1 : 0.5
                function set(v) {
                    v = Math.max(modelData.min, Math.min(modelData.max, v))
                    if (isCapo)
                        root.controller.setShownCapo(v)
                    else
                        root.controller.setShownTranspose(v)
                }
                LText {
                    Layout.fillWidth: true
                    text: stepRow.modelData.label
                    font.pixelSize: 12
                }
                LButton {
                    objectName: stepRow.modelData.name + "Down"
                    text: "−"
                    implicitHeight: 28
                    implicitWidth: 28
                    radius: 6
                    Accessible.name: qsTr("Less")
                    onClicked: stepRow.set(stepRow.value - 1)
                }
                LText {
                    objectName: stepRow.modelData.name + "Value"
                    Layout.preferredWidth: 30
                    horizontalAlignment: Text.AlignHCenter
                    text: (!stepRow.isCapo && stepRow.value > 0 ? "+" : "") + stepRow.value
                    font.pixelSize: 12
                }
                LButton {
                    objectName: stepRow.modelData.name + "Up"
                    text: "+"
                    implicitHeight: 28
                    implicitWidth: 28
                    radius: 6
                    Accessible.name: qsTr("More")
                    onClicked: stepRow.set(stepRow.value + 1)
                }
            }
        }
        LText {
            Layout.fillWidth: true
            text: qsTr("Transpose and capo are kept with the song shown in the operator window. Chords are typed in Edit words, like [G]Amazing [C]grace.")
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            font.pixelSize: 11
            color: Theme.textMuted
        }

        SectionLabel { text: qsTr("PROPS") }
        RowLayout {
            Layout.fillWidth: true
            LText {
                Layout.fillWidth: true
                text: qsTr("Show props on stage")
                font.pixelSize: 12
            }
            LButton {
                objectName: "stageShowProps"
                text: root.stage.showProps ? qsTr("On") : qsTr("Off")
                variant: root.stage.showProps ? "primary" : "default"
                implicitHeight: 28
                radius: 6
                onClicked: root.stage.showProps = !root.stage.showProps
            }
        }
        LText {
            Layout.fillWidth: true
            text: qsTr("The corner countdown, with the same time as the main output.")
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            font.pixelSize: 11
            color: Theme.textMuted
        }
        RowLayout {
            Layout.fillWidth: true
            LText {
                Layout.fillWidth: true
                text: qsTr("Also the corner picture")
                font.pixelSize: 12
            }
            LButton {
                objectName: "stageShowBugs"
                text: root.stage.showBugs ? qsTr("On") : qsTr("Off")
                variant: root.stage.showBugs ? "primary" : "default"
                implicitHeight: 28
                radius: 6
                onClicked: root.stage.showBugs = !root.stage.showBugs
            }
        }

        SectionLabel { text: qsTr("MESSAGE TO THE STAGE") }
        LText {
            Layout.fillWidth: true
            visible: root.stage.message !== ""
            text: qsTr("On the stage: %1").arg(root.stage.message)
            font.pixelSize: 11
            color: Theme.liveText
        }
        SearchField {
            id: input
            objectName: "stageMessageInput"
            inputName: "stageMessageText"
            Layout.fillWidth: true
            placeholder: qsTr("e.g. Repeat the last verse")
            onAccepted: sendButton.clicked()
            onEscaped: root.closeRequested()
        }
        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }
            LButton {
                objectName: "stageMessageClear"
                text: qsTr("Clear")
                implicitHeight: 30
                radius: 6
                onClicked: root.stage.clearMessage()
            }
            LButton {
                id: sendButton
                objectName: "stageMessageSend"
                text: qsTr("Send to stage")
                variant: "primary"
                implicitHeight: 30
                radius: 6
                onClicked: {
                    if (root.stage.showMessage(input.text))
                        input.text = ""
                }
            }
        }
    }
    }
}
