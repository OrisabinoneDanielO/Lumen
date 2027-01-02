import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Window

// Timecode cues (batch 20): the selected item's slides following a backing
// track. Choose the track, Record (send each slide live at its moment while
// the track plays here), nudge cues a frame at a time, then Play on the
// output: the render process plays the track and changes slides on the
// frame.
GlassPopup {
    id: root
    // A cue's menu: a frame earlier or later, and Remove in two clicks.
    function openCueMenu(row, x, y, keyboard) {
        const index = row.index
        rowMenu.popup(row, x, y, keyboard, [
            { name: "cueMenuEarlier", text: qsTr("One frame earlier"), run: () => root.cues.nudge(index, -1) },
            { name: "cueMenuLater", text: qsTr("One frame later"), run: () => root.cues.nudge(index, 1) },
            { name: "cueMenuRemove", text: qsTr("Remove"), danger: true, confirm: true,
              run: () => root.cues.removeCue(index) }
        ])
    }
    ContextMenu {
        id: rowMenu
        objectName: "cueMenu"
    }


    required property QtObject cues
    signal closeRequested()
    growFrom: Item.BottomRight

    width: Theme.popoverWide
    height: Math.min(column.implicitHeight + 2 * Theme.popoverPadding, 720, Window.height - 120)

    component Small: LButton {
        size: "small"
    }

    Flickable {
        anchors.fill: parent
        anchors.margins: Theme.popoverPadding
        contentHeight: column.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: column
            width: parent.width
            spacing: 8

            PopoverHeader {
                title: qsTr("CUES · %1").arg(root.cues.itemTitle.toUpperCase())
                onCloseRequested: root.closeRequested()
            }

            // What keeps time: a backing track played here, or MIDI
            // timecode from another device.
            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                LText {
                    Layout.fillWidth: true
                    text: qsTr("Follow")
                    font.pixelSize: Theme.fontCaption
                    color: Theme.textMuted
                }
                Small {
                    objectName: "cuesFollowTrack"
                    text: qsTr("Backing track")
                    variant: root.cues.followTimecode ? "default" : "primary"
                    onClicked: root.cues.followTimecode = false
                }
                Small {
                    objectName: "cuesFollowTimecode"
                    visible: root.cues.timecodeAvailable
                    text: qsTr("MIDI timecode")
                    variant: root.cues.followTimecode ? "primary" : "default"
                    onClicked: root.cues.followTimecode = true
                }
            }

            RowLayout {
                Layout.fillWidth: true
                visible: !root.cues.followTimecode
                LText {
                    Layout.fillWidth: true
                    text: root.cues.trackName !== "" ? qsTr("Backing track: %1").arg(root.cues.trackName)
                                                    : qsTr("No backing track (cues follow the clock)")
                    elide: Text.ElideMiddle
                    font.pixelSize: Theme.fontCaption
                }
                Small {
                    objectName: "cuesTrack"
                    text: qsTr("Choose track…")
                    onClicked: trackDialog.active = true
                }
            }

            RowLayout {
                Layout.fillWidth: true
                visible: !root.cues.followTimecode
                LText {
                    Layout.fillWidth: true
                    text: qsTr("Sound delay (ms), for a mixer or wireless that makes the audience hear the track late")
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    font.pixelSize: Theme.fontCaption
                    color: Theme.textMuted
                }
                SearchField {
                    objectName: "cuesSoundDelay"
                    inputName: "cuesSoundDelayInput"
                    Layout.preferredWidth: 70
                    placeholder: "0"
                    text: String(root.cues.soundDelayMs)
                    onAccepted: root.cues.soundDelayMs = parseInt(text) || 0
                    onInputFocusedChanged: if (!inputFocused) root.cues.soundDelayMs = parseInt(text) || 0
                }
            }

            GridLayout {
                Layout.fillWidth: true
                visible: root.cues.followTimecode
                columns: 2
                columnSpacing: 8
                rowSpacing: 4
                LText {
                    text: qsTr("Device")
                    font.pixelSize: Theme.fontCaption
                }
                SearchField {
                    id: deviceField
                    objectName: "cuesTimecodeDevice"
                    inputName: "cuesTimecodeDeviceInput"
                    Layout.fillWidth: true
                    placeholder: qsTr("Any MIDI input (or part of its name)")
                    text: root.cues.timecodeDevice
                    onAccepted: root.cues.timecodeDevice = text
                    onInputFocusedChanged: if (!inputFocused) root.cues.timecodeDevice = text
                }
                LText {
                    text: qsTr("Cue 0:00 at")
                    font.pixelSize: Theme.fontCaption
                }
                SearchField {
                    id: startField
                    objectName: "cuesTimecodeStart"
                    inputName: "cuesTimecodeStartInput"
                    Layout.fillWidth: true
                    placeholder: "01:00:00:00"
                    text: root.cues.timecodeStart
                    onAccepted: root.cues.timecodeStart = text
                    onInputFocusedChanged: if (!inputFocused) root.cues.timecodeStart = text
                }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Small {
                    objectName: "cuesRecord"
                    text: root.cues.recording ? qsTr("Stop recording") : qsTr("Record")
                    variant: root.cues.recording ? "warn" : "default"
                    onClicked: root.cues.recording ? root.cues.stopRecording() : root.cues.startRecording()
                }
                LText {
                    visible: root.cues.recording
                    text: root.cues.position
                    font.pixelSize: Theme.fontTitle
                    font.weight: Font.DemiBold
                    font.features: { "tnum": 1 }
                    color: Theme.accentText
                }
                Item { Layout.fillWidth: true }
                Small {
                    objectName: "cuesPlay"
                    text: qsTr("Play on output")
                    variant: "primary"
                    visible: !root.cues.playing
                    onClicked: root.cues.play()
                }
                Small {
                    objectName: "cuesStop"
                    text: qsTr("Stop")
                    visible: root.cues.playing
                    onClicked: root.cues.stop()
                }
            }
            LText {
                Layout.fillWidth: true
                visible: text !== ""
                text: root.cues.message
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontCaption
                color: Theme.accentText
            }

            Repeater {
                model: root.cues.cues
                delegate: Item {
                    id: cue
                    required property int index
                    required property string time
                    required property string label
                    required property string text
                    objectName: "cue-" + index
                    Layout.fillWidth: true
                    implicitHeight: rowLayout.implicitHeight
                    RowLayout {
                        id: rowLayout
                        anchors.left: parent.left
                        anchors.right: parent.right
                        spacing: 6
                        LText {
                            Layout.preferredWidth: 70
                            text: cue.time
                            font.features: { "tnum": 1 }
                            font.weight: Font.DemiBold
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            LText {
                                Layout.fillWidth: true
                                text: cue.label
                                font.pixelSize: Theme.fontCaption
                                color: Theme.textMuted
                            }
                            LText {
                                Layout.fillWidth: true
                                text: cue.text
                                font.pixelSize: Theme.fontCaption
                            }
                        }
                        Small {
                            objectName: "cueEarlier-" + cue.index
                            text: "−1f"
                            onClicked: root.cues.nudge(cue.index, -1)
                        }
                        Small {
                            objectName: "cueLater-" + cue.index
                            text: "+1f"
                            onClicked: root.cues.nudge(cue.index, 1)
                        }
                        RemoveButton {
                            objectName: "cueRemove-" + cue.index
                            onConfirmed: root.cues.removeCue(cue.index)
                        }
                    }
                    ContextArea {
                        onRequested: (x, y, keyboard) => root.openCueMenu(cue, x, y, keyboard)
                    }
                }
            }
            LText {
                Layout.fillWidth: true
                visible: root.cues.cues.count === 0 && !root.cues.recording
                text: qsTr("No cues yet. Press Record, then send each slide live (click it, or Space) when its moment comes in the track.")
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontCaption
                color: Theme.textMuted
            }
        }
    }

    Loader {
        id: trackDialog
        active: false
        sourceComponent: FileDialog {
            title: qsTr("Choose a backing track")
            nameFilters: [qsTr("Audio (*.mp3 *.m4a *.aac *.wav *.flac *.ogg *.opus)"), qsTr("All files (*)")]
            Component.onCompleted: open()
            onAccepted: {
                root.cues.setTrack(selectedFile)
                trackDialog.active = false
            }
            onRejected: trackDialog.active = false
        }
    }
}
