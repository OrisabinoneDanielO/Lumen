import QtQuick
import QtQuick.Layouts
import QtQuick.Window

// Settings (Ctrl+, or Plan ▾ → Settings… → All settings…): the settings that
// are spread over the menus and popovers, in one window. It holds no settings
// of its own: each control sets the same property as the menu or popover it
// comes from, or opens that popover in the operator window.
Window {
    id: root

    // The operator window: its controllers, and what opens its popovers.
    required property var host

    title: qsTr("Settings · Lumen Presenter")
    width: 760
    height: 560
    minimumWidth: 560
    minimumHeight: 400
    visible: false
    color: Theme.panel

    property string section: "general"
    readonly property var sections: [
        { id: "general", name: qsTr("General and language") },
        { id: "appearance", name: qsTr("Appearance") },
        { id: "outputs", name: qsTr("Outputs and screens") },
        { id: "stage", name: qsTr("Stage") },
        { id: "slides", name: qsTr("Slides and transitions") },
        { id: "scripture", name: qsTr("Scripture") },
        { id: "songs", name: qsTr("Songs") },
        { id: "network", name: qsTr("Network and remote") },
        { id: "backups", name: qsTr("Backups and updates") },
        { id: "advanced", name: qsTr("Advanced") }
    ]
    readonly property QtObject controller: host.controller

    function open(name) {
        if (name !== undefined && name !== "")
            section = name
        show()
        raise()
        requestActivate()
        content.forceActiveFocus()
    }
    onSectionChanged: flick.contentY = 0

    // Something the operator window does (a popover, a menu page): this
    // window gets out of the way first.
    function inOperator(action) {
        close()
        host.requestActivate()
        action()
    }

    Shortcut {
        sequences: ["Escape", "Ctrl+,"]
        onActivated: root.close()
    }

    // A labelled group: what it is, a line about it, and its controls.
    component Setting: ColumnLayout {
        id: setting
        property string label
        property string detail
        default property alias controls: flow.data
        Layout.fillWidth: true
        spacing: 4
        LText {
            Layout.fillWidth: true
            visible: text !== ""
            text: setting.label
            font.weight: Font.Medium
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        LText {
            Layout.fillWidth: true
            visible: text !== ""
            text: setting.detail
            font.pixelSize: Theme.fontCaption
            color: Theme.textMuted
            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            elide: Text.ElideNone
        }
        Flow {
            id: flow
            Layout.fillWidth: true
            spacing: Theme.space1
        }
    }
    // One of several choices (the chosen one is filled).
    component Pick: LButton {
        property bool on: false
        size: "small"
        variant: on ? "primary" : "default"
        Accessible.checkable: true
        Accessible.checked: on
    }
    component Toggle: Pick {
        text: on ? qsTr("On") : qsTr("Off")
    }

    RowLayout {
        id: content
        anchors.fill: parent
        spacing: 0
        focus: true

        Rectangle {
            Layout.fillHeight: true
            Layout.preferredWidth: 200
            color: Theme.window
            Flickable {
                anchors.fill: parent
                anchors.margins: 8
                contentHeight: sectionColumn.height
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                Column {
                    id: sectionColumn
                    width: parent.width
                    spacing: 2
                    Repeater {
                        model: root.sections
                        delegate: Rectangle {
                            id: tab
                            required property var modelData
                            objectName: "settingsSection-" + modelData.id
                            width: sectionColumn.width
                            height: Math.max(32, tabText.implicitHeight + 12)
                            radius: 6
                            color: root.section === modelData.id ? Theme.rowSelected
                                   : tabMouse.containsMouse ? Theme.raised : "transparent"
                            activeFocusOnTab: true
                            Accessible.role: Accessible.PageTab
                            Accessible.name: modelData.name
                            Accessible.onPressAction: root.section = modelData.id
                            Keys.onReturnPressed: root.section = modelData.id
                            Keys.onEnterPressed: root.section = modelData.id
                            border.width: activeFocus ? Theme.focusRingWidth : 0
                            border.color: Theme.focusRing
                            LText {
                                id: tabText
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.margins: 10
                                anchors.verticalCenter: parent.verticalCenter
                                text: tab.modelData.name
                                wrapMode: Text.WordWrap
                                elide: Text.ElideNone
                                color: root.section === tab.modelData.id ? Theme.chosenText : Theme.text
                            }
                            MouseArea {
                                id: tabMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: root.section = tab.modelData.id
                            }
                        }
                    }
                }
            }
        }

        Flickable {
            id: flick
            objectName: "settingsPage"
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: width
            contentHeight: page.height + 32
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Loader {
                id: page
                x: 20
                y: 16
                width: flick.width - 40
                sourceComponent: {
                    switch (root.section) {
                    case "appearance": return appearancePage
                    case "outputs": return outputsPage
                    case "stage": return stagePage
                    case "slides": return slidesPage
                    case "scripture": return scripturePage
                    case "songs": return songsPage
                    case "network": return networkPage
                    case "backups": return backupsPage
                    case "advanced": return advancedPage
                    default: return generalPage
                    }
                }
            }
        }
    }

    Component {
        id: generalPage
        ColumnLayout {
            objectName: "settingsPage-general"
            spacing: 16
            Setting {
                label: qsTr("Language")
                visible: root.host.language !== null
                Repeater {
                    model: root.host.language ? root.host.language.languages : []
                    delegate: Pick {
                        required property var modelData
                        objectName: "settings-language-" + modelData.code
                        text: modelData.name
                        on: modelData.code === root.host.language.current
                        onClicked: root.host.language.choose(modelData.code)
                    }
                }
            }
            Setting {
                label: qsTr("Audio player")
                detail: qsTr("Music before and after the service")
                visible: root.host.audioPlayer !== null
                Toggle {
                    objectName: "settings-audioPlayer"
                    on: root.host.audioPlayer !== null && root.host.audioPlayer.enabled
                    onClicked: root.host.audioPlayer.enabled = !root.host.audioPlayer.enabled
                }
            }
        }
    }

    Component {
        id: appearancePage
        ColumnLayout {
            id: look
            objectName: "settingsPage-appearance"
            spacing: 16
            readonly property QtObject appearance: root.host.appearance
            Setting {
                label: qsTr("Light or dark")
                Repeater {
                    model: [{ mode: "system", label: qsTr("System") }, { mode: "light", label: qsTr("Light") },
                            { mode: "dark", label: qsTr("Dark") }]
                    delegate: Pick {
                        required property var modelData
                        objectName: "settings-mode-" + modelData.mode
                        text: modelData.label
                        on: Theme.mode === modelData.mode
                        onClicked: root.host.chooseLook("mode", modelData.mode)
                    }
                }
            }
            Setting {
                label: qsTr("Glass")
                detail: Theme.glassOffReason === "renderer" ? qsTr("Off: basic graphics")
                      : Theme.glassOffReason === "transparency" ? qsTr("Off: less transparency set")
                      : Theme.glassOffReason === "contrast" ? qsTr("Off: high contrast")
                      : Theme.glassOffReason === "slow" ? qsTr("Off: this computer is slow to draw it") : ""
                Toggle {
                    objectName: "settings-glass"
                    on: Theme.glassWanted
                    onClicked: root.host.chooseLook("glass", !Theme.glassWanted)
                }
            }
            Repeater {
                model: look.appearance ? [{ key: "motion", label: qsTr("Reduce motion"),
                                            choice: look.appearance.reduceMotionChoice },
                                          { key: "contrast", label: qsTr("High contrast"),
                                            choice: look.appearance.highContrastChoice }] : []
                delegate: Setting {
                    id: choiceSetting
                    required property var modelData
                    label: modelData.label
                    Repeater {
                        model: [{ v: "system", label: qsTr("As the computer is set") }, { v: "on", label: qsTr("On") },
                                { v: "off", label: qsTr("Off") }]
                        delegate: Pick {
                            required property var modelData
                            objectName: "settings-" + choiceSetting.modelData.key + "-" + modelData.v
                            text: modelData.label
                            on: choiceSetting.modelData.choice === modelData.v
                            onClicked: root.host.chooseLook(choiceSetting.modelData.key, modelData.v)
                        }
                    }
                }
            }
            Setting {
                label: qsTr("Panels")
                Repeater {
                    model: root.host.layoutPresets
                    delegate: Pick {
                        required property var modelData
                        objectName: "settings-layout-" + modelData.id
                        text: modelData.name
                        onClicked: root.host.applyPreset(modelData.id)
                    }
                }
            }
        }
    }

    Component {
        id: outputsPage
        ColumnLayout {
            objectName: "settingsPage-outputs"
            spacing: 16
            Setting {
                label: qsTr("Main output")
                detail: root.controller.outputConnected ? qsTr("On") : qsTr("Off")
                Pick {
                    objectName: "settings-output"
                    text: root.controller.outputConnected ? qsTr("Turn off") : qsTr("Turn on")
                    // Turning it off asks first, as on the toolbar.
                    onClicked: root.controller.outputConnected ? root.inOperator(() => root.host.askOutputOff())
                                                               : root.controller.toggleOutput()
                }
            }
            Setting {
                label: qsTr("Screens")
                detail: qsTr("Which screen is the main output and which the stage display.")
                visible: root.host.screenSetup !== null
                Pick {
                    objectName: "settings-screens"
                    text: qsTr("Screens…")
                    onClicked: root.inOperator(() => root.host.screenSetup.openSetup())
                }
            }
            Setting {
                label: qsTr("Projectors")
                visible: root.host.projectorController !== null
                Pick {
                    objectName: "settings-projectors"
                    text: qsTr("Projectors…")
                    onClicked: root.inOperator(() => root.host.openTool("projectors"))
                }
            }
            Setting {
                label: qsTr("Stream")
                visible: root.host.streamController !== null
                Pick {
                    objectName: "settings-stream"
                    text: qsTr("Stream settings…")
                    onClicked: root.inOperator(() => root.host.openTool("stream"))
                }
            }
        }
    }

    Component {
        id: stagePage
        ColumnLayout {
            id: stageColumn
            objectName: "settingsPage-stage"
            spacing: 16
            readonly property QtObject stage: root.host.stageController
            Setting {
                label: qsTr("Stage display")
                visible: stageColumn.stage !== null
                detail: stageColumn.stage && stageColumn.stage.connected ? qsTr("On") : qsTr("Off")
                Pick {
                    objectName: "settings-stageToggle"
                    text: stageColumn.stage && stageColumn.stage.connected ? qsTr("Turn off") : qsTr("Turn on")
                    onClicked: stageColumn.stage.toggle()
                }
                Pick {
                    objectName: "settings-stage"
                    text: qsTr("Layout and messages…")
                    onClicked: root.inOperator(() => root.host.openTool("stage"))
                }
            }
            Setting {
                label: qsTr("Chords on the stage display")
                visible: stageColumn.stage !== null
                Toggle {
                    objectName: "settings-stageChords"
                    on: stageColumn.stage !== null && stageColumn.stage.showChords
                    onClicked: stageColumn.stage.showChords = !stageColumn.stage.showChords
                }
            }
        }
    }

    Component {
        id: slidesPage
        ColumnLayout {
            objectName: "settingsPage-slides"
            spacing: 16
            Setting {
                label: qsTr("Transition")
                Repeater {
                    model: root.controller.transitions
                    delegate: Pick {
                        required property var modelData
                        objectName: "settings-transition-" + modelData.key
                        text: modelData.name
                        on: root.controller.transition === modelData.key
                        onClicked: root.controller.transition = modelData.key
                    }
                }
            }
            Setting {
                label: qsTr("Transition time")
                Repeater {
                    model: [250, 500, 1000, 2000]
                    delegate: Pick {
                        required property int modelData
                        objectName: "settings-transitionMs-" + modelData
                        text: qsTr("%1 s").arg(Number(modelData / 1000).toLocaleString(Qt.locale(), "g", 3))
                        on: root.controller.transitionMs === modelData
                        onClicked: root.controller.transitionMs = modelData
                    }
                }
            }
            Setting {
                label: qsTr("Moving video in Preview and Live")
                detail: qsTr("Off shows a still frame.")
                Toggle {
                    objectName: "settings-videoPreview"
                    on: root.controller.liveVideoPreview
                    onClicked: root.controller.liveVideoPreview = !root.controller.liveVideoPreview
                }
            }
            Setting {
                label: qsTr("Themes")
                visible: root.host.themes !== null
                Pick {
                    objectName: "settings-themes"
                    text: qsTr("Edit themes…")
                    onClicked: root.inOperator(() => root.host.openTool("themes"))
                }
            }
        }
    }

    Component {
        id: scripturePage
        ColumnLayout {
            id: bible
            objectName: "settingsPage-scripture"
            spacing: 16
            readonly property QtObject scripture: root.host.scripture
            readonly property bool ready: scripture !== null && scripture.available
            LText {
                visible: !bible.ready
                text: qsTr("No Bibles are installed.")
            }
            Setting {
                label: qsTr("Translation")
                visible: bible.ready
                Repeater {
                    model: bible.ready ? bible.scripture.translations : []
                    delegate: Pick {
                        required property var modelData
                        required property int index
                        objectName: "settings-translation-" + index
                        text: modelData.abbreviation
                        tip: modelData.title
                        on: bible.scripture.translation === index
                        onClicked: bible.scripture.translation = index
                    }
                }
            }
            Setting {
                label: qsTr("Verses per slide")
                visible: bible.ready
                Repeater {
                    model: [{ n: 0, label: qsTr("As many as fit") }, { n: 1, label: "1" }, { n: 2, label: "2" }]
                    delegate: Pick {
                        required property var modelData
                        objectName: "settings-verses-" + modelData.n
                        text: modelData.label
                        on: bible.scripture.versesPerSlide === modelData.n
                        onClicked: bible.scripture.versesPerSlide = modelData.n
                    }
                }
            }
            Setting {
                label: qsTr("Where the reference goes")
                visible: bible.ready
                Repeater {
                    model: [{ v: "below", label: qsTr("Below") }, { v: "above", label: qsTr("Above") },
                            { v: "lowerThird", label: qsTr("Lower third") }]
                    delegate: Pick {
                        required property var modelData
                        objectName: "settings-reference-" + modelData.v
                        text: modelData.label
                        on: bible.scripture.referencePosition === modelData.v
                        onClicked: bible.scripture.referencePosition = modelData.v
                    }
                }
            }
            Setting {
                label: qsTr("Copyright line")
                detail: qsTr("Bibles whose licence asks for credit always keep theirs.")
                visible: bible.ready
                Toggle {
                    objectName: "settings-copyright"
                    on: bible.ready && bible.scripture.showCopyright
                    onClicked: bible.scripture.showCopyright = !bible.scripture.showCopyright
                }
            }
            Setting {
                label: qsTr("Keep reading")
                detail: qsTr("Next on a passage's last slide goes on to the following verse.")
                visible: bible.ready
                Toggle {
                    objectName: "settings-keepReading"
                    on: bible.ready && bible.scripture.keepReading
                    onClicked: bible.scripture.keepReading = !bible.scripture.keepReading
                }
            }
        }
    }

    Component {
        id: songsPage
        ColumnLayout {
            id: songs
            objectName: "settingsPage-songs"
            spacing: 16
            readonly property QtObject editor: root.host.editorController
            Setting {
                label: qsTr("Slide size")
                detail: qsTr("How much goes on each slide")
                visible: songs.editor !== null
                Repeater {
                    model: [{ lines: 2, name: qsTr("2 lines") }, { lines: 4, name: qsTr("4 lines") },
                            { lines: 0, name: qsTr("Fit screen") }]
                    delegate: Pick {
                        required property var modelData
                        objectName: "settings-lines-" + modelData.lines
                        text: modelData.name
                        on: songs.editor !== null && songs.editor.linesPerSlide === modelData.lines
                        onClicked: songs.editor.linesPerSlide = modelData.lines
                    }
                }
            }
            Setting {
                label: qsTr("Song usage")
                detail: qsTr("The songs shown live, for CCLI reporting.")
                Pick {
                    objectName: "settings-usage"
                    text: qsTr("Export song usage…")
                    onClicked: root.inOperator(() => root.host.openPlanPage("usage"))
                }
            }
        }
    }

    Component {
        id: networkPage
        ColumnLayout {
            id: net
            objectName: "settingsPage-network"
            spacing: 16
            Setting {
                label: qsTr("Phone and tablet remote")
                visible: root.host.remote !== null
                detail: root.host.remote && root.host.remote.enabled ? root.host.remote.addresses.join("  ") : ""
                Toggle {
                    objectName: "settings-remote"
                    on: root.host.remote !== null && root.host.remote.enabled
                    onClicked: root.host.remote.enabled = !root.host.remote.enabled
                }
            }
            Setting {
                label: qsTr("OSC")
                visible: root.host.osc !== null
                Toggle {
                    objectName: "settings-osc"
                    on: root.host.osc !== null && root.host.osc.enabled
                    onClicked: root.host.osc.enabled = !root.host.osc.enabled
                }
            }
            Setting {
                label: qsTr("MIDI")
                visible: root.host.midi !== null && root.host.midi.available
                Toggle {
                    objectName: "settings-midi"
                    on: root.host.midi !== null && root.host.midi.enabled
                    onClicked: root.host.midi.enabled = !root.host.midi.enabled
                }
            }
            Setting {
                visible: root.host.remote !== null
                Pick {
                    objectName: "settings-remotePanel"
                    text: qsTr("Remote control and MIDI…")
                    onClicked: root.inOperator(() => root.host.openTool("remote"))
                }
            }
            Setting {
                label: qsTr("Sharing with other computers")
                visible: root.host.sharing !== null
                Toggle {
                    objectName: "settings-sharing"
                    on: root.host.sharing !== null && root.host.sharing.enabled
                    onClicked: root.host.sharing.enabled = !root.host.sharing.enabled
                }
                Pick {
                    objectName: "settings-share"
                    text: qsTr("Share with other computers…")
                    onClicked: root.inOperator(() => root.host.openTool("share"))
                }
            }
        }
    }

    Component {
        id: backupsPage
        ColumnLayout {
            objectName: "settingsPage-backups"
            spacing: 16
            Setting {
                label: qsTr("Automatic backups")
                visible: root.controller.backupsAvailable
                detail: root.controller.lastBackup
                        + (root.controller.backupWarning !== "" ? "\n" + root.controller.backupWarning : "")
                Repeater {
                    model: [{ v: "daily", label: qsTr("Daily") }, { v: "weekly", label: qsTr("Weekly") },
                            { v: "off", label: qsTr("Off") }]
                    delegate: Pick {
                        required property var modelData
                        objectName: "settings-backup-" + modelData.v
                        text: modelData.label
                        on: root.controller.backupInterval === modelData.v
                        onClicked: root.controller.backupInterval = modelData.v
                    }
                }
                Pick {
                    objectName: "settings-backupNow"
                    text: qsTr("Back up now")
                    onClicked: root.controller.backUpNow()
                }
                Pick {
                    objectName: "settings-restore"
                    text: qsTr("Restore from a backup…")
                    onClicked: root.inOperator(() => root.host.openPlanPage("restore"))
                }
            }
            Setting {
                label: qsTr("Include media files in backups")
                detail: qsTr("Uses more space")
                visible: root.controller.backupsAvailable
                Toggle {
                    objectName: "settings-backupMedia"
                    on: root.controller.backupIncludeMedia
                    onClicked: root.controller.backupIncludeMedia = !root.controller.backupIncludeMedia
                }
            }
            Setting {
                label: qsTr("Also copy backups to a folder")
                detail: root.controller.backupFolder !== "" ? root.controller.backupFolder : qsTr("Not set")
                visible: root.controller.backupsAvailable
                Pick {
                    objectName: "settings-backupFolder"
                    text: qsTr("Choose a folder…")
                    onClicked: root.inOperator(() => root.host.chooseBackupFolder())
                }
                Pick {
                    visible: root.controller.backupFolder !== ""
                    text: qsTr("Stop copying backups to that folder")
                    onClicked: root.controller.backupFolder = ""
                }
            }
            Setting {
                label: qsTr("Check for updates when Lumen starts")
                visible: root.host.updates !== null
                detail: root.host.updates ? root.host.updates.status : ""
                Toggle {
                    objectName: "settings-updateAutomatic"
                    on: root.host.updates !== null && root.host.updates.automatic
                    onClicked: root.host.updates.automatic = !root.host.updates.automatic
                }
                Pick {
                    objectName: "settings-updates"
                    text: qsTr("Check for updates…")
                    onClicked: root.inOperator(() => root.host.openTool("updates"))
                }
            }
        }
    }

    Component {
        id: advancedPage
        ColumnLayout {
            objectName: "settingsPage-advanced"
            spacing: 16
            Setting {
                label: qsTr("Show advanced options")
                detail: qsTr("Experimental settings, each off until you turn it on.")
                visible: root.host.extras !== null
                Toggle {
                    objectName: "settings-showAdvanced"
                    on: root.host.extras !== null && root.host.extras.showAdvanced
                    onClicked: root.host.extras.showAdvanced = !root.host.extras.showAdvanced
                }
            }
            Repeater {
                model: root.host.extras ? root.host.extras.advancedOptions : []
                delegate: Setting {
                    id: option
                    required property var modelData
                    label: modelData.label
                    detail: modelData.detail
                    Toggle {
                        objectName: "settings-" + option.modelData.key
                        on: option.modelData.on
                        onClicked: root.host.extras.setAdvancedOption(option.modelData.key, !option.modelData.on)
                    }
                }
            }
            LText {
                Layout.fillWidth: true
                visible: root.host.extras !== null && root.host.extras.showAdvanced
                text: qsTr("Advanced options apply the next time Lumen starts.")
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: Theme.fontCaption
                color: Theme.textMuted
            }
        }
    }
}
