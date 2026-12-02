import QtQuick
import QtQuick.Layouts

// Timers (batch 12): start, pause and reset each timer, show one in the
// Messages banner, and add or remove timers. The output counts on its own
// clock, so what is shown here and there agree without the UI driving it.
Rectangle {
    id: root

    required property QtObject timers
    required property QtObject controller
    signal closeRequested()

    property string newMode: "countdown"
    // Until a date: a preset ("newYear", "christmas") or a typed date.
    property string datePreset: "newYear"
    readonly property bool toDate: newMode === "countdownToDateTime"

    width: 420
    height: Math.min(column.implicitHeight + 24, 640)
    radius: 10
    color: Theme.window
    border.color: Theme.border

    component Small: LButton {
        implicitHeight: 28
        radius: 6
        fontSize: 11
    }

    Flickable {
        anchors.fill: parent
        anchors.margins: 12
        contentHeight: column.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: column
            width: parent.width
            spacing: 8

            RowLayout {
                Layout.fillWidth: true
                SectionLabel {
                    Layout.fillWidth: true
                    text: qsTr("TIMERS")
                }
                Small {
                    objectName: "timerHide"
                    text: qsTr("Off the stage")
                    onClicked: root.timers.hide()
                }
                Small {
                    text: "✕"
                    variant: "ghost"
                    onClicked: root.closeRequested()
                }
            }

            Repeater {
                model: root.timers.timers
                delegate: Rectangle {
                    id: row
                    required property int index
                    required property string name
                    required property string mode
                    required property string setting
                    required property string display
                    required property bool running
                    required property bool shown
                    objectName: "timerRow-" + index
                    Layout.fillWidth: true
                    implicitHeight: 64
                    radius: 8
                    color: shown ? Theme.selected : Theme.raised

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 8
                        spacing: 8
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 0
                            LText {
                                Layout.fillWidth: true
                                text: row.name
                                font.weight: Font.Medium
                            }
                            LText {
                                Layout.fillWidth: true
                                text: row.setting
                                font.pixelSize: 11
                                color: Theme.textMuted
                            }
                        }
                        LText {
                            objectName: "timerDisplay-" + row.index
                            text: row.display
                            font.pixelSize: 22
                            font.weight: Font.DemiBold
                            font.features: { "tnum": 1 }
                            color: row.running ? Theme.text : Theme.textMuted
                        }
                        Small {
                            objectName: "timerStart-" + row.index
                            visible: row.mode !== "countdownToTime" && row.mode !== "countdownToDateTime"
                            text: row.running ? qsTr("Pause") : qsTr("Start")
                            variant: row.running ? "default" : "primary"
                            onClicked: row.running ? root.timers.pause(row.index) : root.timers.start(row.index)
                        }
                        Small {
                            objectName: "timerReset-" + row.index
                            visible: row.mode !== "countdownToTime" && row.mode !== "countdownToDateTime"
                            text: qsTr("Reset")
                            onClicked: root.timers.reset(row.index)
                        }
                        Small {
                            objectName: "timerShow-" + row.index
                            // On the stage display, for the speaker; the
                            // audience never sees timers (countdown slides
                            // excepted).
                            text: qsTr("On stage")
                            variant: row.shown ? "primary" : "default"
                            onClicked: row.shown ? root.timers.hide() : root.timers.show(row.index)
                        }
                        RemoveButton {
                            objectName: "timerRemove-" + row.index
                            onConfirmed: root.timers.remove(row.index)
                        }
                    }
                }
            }

            // A new timer.
            SectionLabel {
                Layout.topMargin: 6
                text: qsTr("ADD A TIMER")
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: [
                        { mode: "countdown", label: qsTr("Countdown") },
                        { mode: "countdownToTime", label: qsTr("Until a time") },
                        { mode: "countdownToDateTime", label: qsTr("Until a date") },
                        { mode: "elapsed", label: qsTr("Count up") }
                    ]
                    delegate: Small {
                        required property var modelData
                        objectName: "timerMode-" + modelData.mode
                        text: modelData.label
                        variant: root.newMode === modelData.mode ? "primary" : "default"
                        onClicked: root.newMode = modelData.mode
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                SearchField {
                    id: nameField
                    objectName: "timerName"
                    inputName: "timerNameText"
                    Layout.fillWidth: true
                    placeholder: qsTr("Name, e.g. Announcements")
                    // Enter: on to the time, or (count up) add it.
                    onAccepted: valueField.visible ? valueField.focusInput()
                              : root.toDate ? dateTimeField.focusInput() : addButton.clicked()
                }
                SearchField {
                    id: valueField
                    objectName: "timerValue"
                    inputName: "timerValueText"
                    visible: root.newMode !== "elapsed" && !root.toDate
                    Layout.preferredWidth: 110
                    placeholder: root.newMode === "countdown" ? qsTr("Minutes") : qsTr("e.g. 10:30")
                    onAccepted: addButton.clicked()
                }
                Small {
                    id: addButton
                    objectName: "timerAdd"
                    text: qsTr("Add")
                    variant: "primary"
                    onClicked: {
                        const ok = root.toDate
                                 ? root.timers.addDateTime(nameField.text,
                                                           root.datePreset !== "" ? root.datePreset : dateField.text,
                                                           dateTimeField.text, finishField.text)
                                 : root.timers.add(nameField.text, root.newMode, valueField.text)
                        if (ok) {
                            nameField.text = ""
                            valueField.text = ""
                            dateField.text = ""
                            dateTimeField.text = ""
                            finishField.text = ""
                            addError.visible = false
                        } else {
                            addError.visible = true
                        }
                    }
                }
            }
            // Until a date: New Year, Christmas or a date typed (31/12/2026),
            // at a time (empty: midnight), and what to show once it is over.
            RowLayout {
                Layout.fillWidth: true
                visible: root.toDate
                spacing: 6
                Small {
                    objectName: "timerDate-newYear"
                    text: qsTr("New Year (1 Jan 00:00)")
                    variant: root.datePreset === "newYear" ? "primary" : "default"
                    onClicked: root.datePreset = "newYear"
                }
                Small {
                    objectName: "timerDate-christmas"
                    text: qsTr("Christmas (25 Dec 00:00)")
                    variant: root.datePreset === "christmas" ? "primary" : "default"
                    onClicked: root.datePreset = "christmas"
                }
            }
            RowLayout {
                Layout.fillWidth: true
                visible: root.toDate
                spacing: 6
                SearchField {
                    id: dateField
                    objectName: "timerDate"
                    inputName: "timerDateText"
                    Layout.fillWidth: true
                    placeholder: qsTr("or a date, e.g. 31/12/2026")
                    // Typing a date replaces the preset.
                    onTextChanged: if (text !== "") root.datePreset = ""
                    onAccepted: dateTimeField.focusInput()
                }
                SearchField {
                    id: dateTimeField
                    objectName: "timerDateTime"
                    inputName: "timerDateTimeText"
                    Layout.preferredWidth: 110
                    placeholder: qsTr("Time, e.g. 00:00")
                    onAccepted: finishField.focusInput()
                }
            }
            SearchField {
                id: finishField
                objectName: "timerFinish"
                inputName: "timerFinishText"
                visible: root.toDate
                Layout.fillWidth: true
                placeholder: qsTr("At zero show (optional), e.g. Happy New Year!")
                onAccepted: addButton.clicked()
            }
            LText {
                id: addError
                visible: false
                text: root.newMode === "countdown" ? qsTr("Give a name and the number of minutes.")
                    : root.toDate ? qsTr("Give a name and a date still to come, such as 31/12/2026.")
                                  : qsTr("Give a name and a time such as 10:30.")
                font.pixelSize: 11
                color: Theme.liveText
            }

            // Before the service, in one step: a countdown to the start time
            // over a looping video, with music, first in the plan.
            SectionLabel {
                Layout.topMargin: 10
                text: qsTr("BEFORE THE SERVICE")
            }
            // The library's videos and audio, to choose from.
            property var videos: []
            property var tracks: []
            function refreshMedia() {
                const v = [{ title: qsTr("No video"), path: "", poster: "" }]
                const t = [{ title: qsTr("No music"), path: "" }]
                const m = root.controller.media
                for (let i = 0; i < m.count; ++i) {
                    const row = m.get(i)
                    if (row.kind === "video")
                        v.push({ title: row.title, path: row.path, poster: String(row.thumbnail) })
                    else if (row.kind === "audio")
                        t.push({ title: row.title, path: row.path })
                }
                videos = v
                tracks = t
            }
            Component.onCompleted: refreshMedia()
            property int videoIndex: 0
            property int trackIndex: 0
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                LText {
                    text: qsTr("Starts at")
                    font.pixelSize: 12
                    color: Theme.textMuted
                }
                SearchField {
                    id: startField
                    objectName: "countdownStart"
                    Layout.preferredWidth: 90
                    placeholder: qsTr("10:00")
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: parent.parent.videos
                    delegate: Small {
                        required property var modelData
                        required property int index
                        objectName: "countdownVideo-" + index
                        text: modelData.title
                        variant: parent.parent.videoIndex === index ? "primary" : "default"
                        onClicked: parent.parent.videoIndex = index
                    }
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: parent.parent.tracks
                    delegate: Small {
                        required property var modelData
                        required property int index
                        objectName: "countdownMusic-" + index
                        text: modelData.title
                        variant: parent.parent.trackIndex === index ? "primary" : "default"
                        onClicked: parent.parent.trackIndex = index
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                LText {
                    id: countdownError
                    objectName: "countdownError"
                    Layout.fillWidth: true
                    visible: false
                    text: qsTr("Give the start time, such as 10:00.")
                    font.pixelSize: 11
                    color: Theme.liveText
                }
                Item { Layout.fillWidth: !countdownError.visible }
                Small {
                    objectName: "countdownAdd"
                    text: qsTr("Add to plan")
                    onClicked: parent.parent.makeCountdown(false)
                }
                Small {
                    objectName: "countdownShow"
                    text: qsTr("Show now")
                    variant: "primary"
                    onClicked: parent.parent.makeCountdown(true)
                }
            }
            function makeCountdown(show) {
                const video = videos[videoIndex] || { path: "", poster: "" }
                const track = tracks[trackIndex] || { path: "" }
                const ok = root.timers.addPreServiceCountdown(startField.text, video.path, video.poster, track.path, show)
                countdownError.visible = !ok
            }
        }
    }
}
