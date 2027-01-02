import QtQuick
import QtQuick.Layouts

// Centre region in Show mode: the selected item's title, arrangement and
// slide cards in play order. Clicking a card sends it live.
Item {
    id: root

    required property QtObject controller
    signal slideClicked(int index)
    signal cuesRequested() // batch 20: the Cues popover
    property bool cuesAvailable: false
    // The Layout button (top right): Main's Layout popover opens under it.
    signal layoutRequested()
    property bool layoutOpen: false
    readonly property Item layoutItem: layoutButton

    // A slide's menu: what clicking, the pencil and Copy would do.
    function openSlideMenu(card, x, y, keyboard) {
        const index = card.number - 1
        const text = card.slideText
        const show = controller.mode === "show"
        slideMenu.popup(card, x, y, keyboard, [
            { name: "slideShow", text: qsTr("Show live"), visible: show,
              run: () => { controller.activateSlide(index); root.slideClicked(index) } },
            { name: "slidePreview", text: qsTr("Preview"), visible: show,
              run: () => controller.previewSlideAt(index) },
            { name: "slideEdit", text: qsTr("Edit words…"), visible: card.editable,
              run: () => slideEditor.open(index) },
            { name: "slideCopy", text: qsTr("Copy text"), visible: text !== "",
              run: () => clipboard.put(text) }
        ])
    }
    // The menu of the slide Next would send, for the Menu key.
    function openChosenSlideMenu() {
        const index = Math.max(0, controller.previewSlide)
        const card = slideRepeater.itemAt(index)
        if (card)
            openSlideMenu(card, Math.min(24, card.width / 2), card.height / 2, true)
    }
    ContextMenu {
        id: slideMenu
        objectName: "slideMenu"
    }
    Clipboard { id: clipboard }

    // Glass (Plan ▾ → Appearance → Glass): behind everything in the panel.
    Loader {
        anchors.fill: parent
        z: -1
        active: Theme.glass
        sourceComponent: GlassPanel {}
    }

    LButton {
        id: layoutButton
        objectName: "layoutButton"
        z: 2
        anchors.top: parent.top
        anchors.topMargin: 12
        anchors.right: parent.right
        anchors.rightMargin: 20
        implicitWidth: 34
        implicitHeight: 28
        radius: 6
        variant: root.layoutOpen ? "primary" : "default"
        Accessible.name: qsTr("Layout")
        tip: qsTr("Layout")
        Accessible.description: qsTr("Show or hide panels, save and switch layouts.")
        onClicked: root.layoutRequested()
        // Three panels: a tall one, and two stacked.
        Rectangle { x: 9; y: 7; width: 6; height: 14; radius: 1; color: root.layoutOpen ? Theme.textOnAccent : Theme.textMuted }
        Rectangle { x: 18; y: 7; width: 7; height: 6; radius: 1; color: root.layoutOpen ? Theme.textOnAccent : Theme.textMuted }
        Rectangle { x: 18; y: 15; width: 7; height: 6; radius: 1; color: root.layoutOpen ? Theme.textOnAccent : Theme.textMuted }
    }

    Flickable {
        anchors.fill: parent
        anchors.leftMargin: 20
        anchors.rightMargin: 20
        anchors.topMargin: 16
        clip: true
        contentHeight: content.height + 16
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: content
            width: parent.width
            spacing: 14

            // The title on its own line; the item's controls under it, wrapping on
            // narrow windows (the title is never cut short by them).
            Column {
                width: parent.width
                visible: root.controller.itemTitle !== ""
                spacing: 8

                ColumnLayout {
                    width: parent.width - 44 // clear of the Layout button
                    spacing: 4
                    LText {
                        Layout.fillWidth: true
                        text: root.controller.itemTitle
                        font.pixelSize: 22
                        font.bold: true
                    }
                    LText {
                        Layout.fillWidth: true
                        visible: text !== ""
                        text: root.controller.itemDetail
                        color: Theme.textMuted
                    }
                }
                Flow {
                    width: parent.width
                    spacing: 8


                // The item's own background (dropped on it): taken off again here.
                LButton {
                    objectName: "clearItemBackground"
                    Layout.alignment: Qt.AlignBottom
                    visible: root.controller.itemHasOwnBackground
                    text: qsTr("Remove background")
                    implicitHeight: 28
                    radius: 6
                    fontSize: 11
                    onClicked: root.controller.clearItemBackground()
                }

                // Tile size, so long lyrics can be read (EasyWorship-style S/M/L/XL).
                Capsule {
                    objectName: "tileSizeRow"
                    Layout.alignment: Qt.AlignBottom
                    spacing: 4
                    padding: 3
                    Repeater {
                        model: [{ w: 150, t: qsTr("S") }, { w: 200, t: qsTr("M") },
                                { w: 290, t: qsTr("L") }, { w: 420, t: qsTr("XL") }]
                        delegate: LButton {
                            required property var modelData
                            objectName: "tileSize-" + modelData.t
                            text: modelData.t
                            variant: root.controller.slideTileWidth === modelData.w ? "primary" : "default"
                            capsule: true
                            implicitHeight: 28
                            solidRadius: 6
                            fontSize: 11
                            onClicked: root.controller.slideTileWidth = modelData.w
                        }
                    }
                }

                // Announcements and the like: each slide stays up this long,
                // then the next, round and round, once it is live.
                Row {
                    objectName: "autoAdvanceRow"
                    Layout.alignment: Qt.AlignBottom
                    visible: root.controller.canAutoAdvance && !root.controller.shownIsSong
                    spacing: 4
                    LText {
                        height: 28
                        verticalAlignment: Text.AlignVCenter
                        rightPadding: 2
                        text: qsTr("Auto")
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                    Repeater {
                        model: [0, 5, 8, 10, 15, 30]
                        delegate: LButton {
                            required property int modelData
                            objectName: "autoAdvance-" + modelData
                            text: modelData === 0 ? qsTr("Off") : qsTr("%1 s").arg(modelData)
                            variant: root.controller.shownAutoAdvance === modelData ? "primary" : "default"
                            implicitHeight: 28
                            radius: 6
                            fontSize: 11
                            onClicked: root.controller.setShownAutoAdvance(modelData)
                        }
                    }
                }

                // The loop: start or stop it, when it stops by itself ("Stop
                // at" a time of day) and what it leaves behind.
                Row {
                    objectName: "loopRow"
                    Layout.alignment: Qt.AlignBottom
                    visible: root.controller.canAutoAdvance && !root.controller.shownIsSong
                    spacing: 4
                    LButton {
                        objectName: "loopToggle"
                        text: root.controller.loopRunning ? qsTr("Stop loop") : qsTr("Start loop")
                        variant: root.controller.loopRunning ? "primary" : "default"
                        implicitHeight: 28
                        radius: 6
                        fontSize: 11
                        onClicked: root.controller.loopRunning ? root.controller.stopLoop() : root.controller.startLoop()
                    }
                    LText {
                        height: 28
                        verticalAlignment: Text.AlignVCenter
                        leftPadding: 4
                        rightPadding: 2
                        text: qsTr("Stop at")
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                    SearchField {
                        id: loopStopField
                        objectName: "loopStopAt"
                        inputName: "loopStopAtText"
                        width: 64
                        height: 28
                        placeholder: qsTr("12:30")
                        // Kept with the item when Return is pressed or the box is left.
                        onEditingFinished: if (!root.controller.setShownLoopStopAt(text)) text = root.controller.shownLoopStopAt
                        Binding on text {
                            value: root.controller.shownLoopStopAt
                            when: !loopStopField.inputFocused
                        }
                    }
                    LButton {
                        objectName: "loopEnd"
                        text: root.controller.shownLoopEnd === "clear" ? qsTr("Then clear") : qsTr("Then keep slide")
                        implicitHeight: 28
                        radius: 6
                        fontSize: 11
                        onClicked: root.controller.setShownLoopEnd(root.controller.shownLoopEnd === "clear" ? "last" : "clear")
                    }
                }

                // A song: its key for the band, moved up or down a semitone
                // (the stage display's Chords layout follows; the audience
                // never sees chords).
                Row {
                    objectName: "transposeRow"
                    Layout.alignment: Qt.AlignBottom
                    visible: root.controller.shownIsSong
                    spacing: 4
                    LText {
                        objectName: "shownKey"
                        height: 28
                        verticalAlignment: Text.AlignVCenter
                        rightPadding: 4
                        text: root.controller.shownKey !== ""
                              ? qsTr("Key %1").arg(root.controller.shownKey)
                                + (root.controller.shownTranspose !== 0
                                   ? " (" + (root.controller.shownTranspose > 0 ? "+" : "") + root.controller.shownTranspose + ")" : "")
                              : root.controller.shownTranspose !== 0
                                ? qsTr("Transpose %1").arg((root.controller.shownTranspose > 0 ? "+" : "") + root.controller.shownTranspose)
                                : qsTr("Transpose")
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                    LButton {
                        objectName: "transposeDown"
                        text: "-"
                        implicitHeight: 28
                        radius: 6
                        fontSize: 12
                        Accessible.name: qsTr("Down a semitone")
                        tip: qsTr("Down a semitone")
                        onClicked: root.controller.transposeShown(-1)
                    }
                    LButton {
                        objectName: "transposeUp"
                        text: "+"
                        implicitHeight: 28
                        radius: 6
                        fontSize: 12
                        Accessible.name: qsTr("Up a semitone")
                        tip: qsTr("Up a semitone")
                        onClicked: root.controller.transposeShown(1)
                    }
                }

                // A video: play it once and stop on its last frame, or loop
                // until it is cleared (kept with the video).
                Row {
                    Layout.alignment: Qt.AlignBottom
                    visible: root.controller.shownIsVideo
                    spacing: 4
                    LText {
                        height: 28
                        verticalAlignment: Text.AlignVCenter
                        rightPadding: 2
                        text: qsTr("When it ends:")
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                    LButton {
                        objectName: "videoOnce"
                        text: qsTr("Play once")
                        variant: root.controller.shownVideoLoops ? "default" : "primary"
                        implicitHeight: 28
                        radius: 6
                        fontSize: 11
                        onClicked: root.controller.shownVideoLoops = false
                    }
                    LButton {
                        objectName: "videoLoop"
                        text: qsTr("Loop")
                        variant: root.controller.shownVideoLoops ? "primary" : "default"
                        implicitHeight: 28
                        radius: 6
                        fontSize: 11
                        onClicked: root.controller.shownVideoLoops = true
                    }
                }
                // A picture or video: how it fills the screen (kept with it).
                Row {
                    objectName: "mediaSize"
                    Layout.alignment: Qt.AlignBottom
                    visible: root.controller.shownMediaFit !== ""
                    spacing: 4
                    LText {
                        height: 28
                        verticalAlignment: Text.AlignVCenter
                        rightPadding: 2
                        text: qsTr("Size:")
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                    Repeater {
                        model: [{ key: "fit", name: qsTr("Fit"), tip: qsTr("All of it, with bars if the shape differs") },
                                { key: "fill", name: qsTr("Fill"), tip: qsTr("Covers the screen; the edges may be cut off") },
                                { key: "stretch", name: qsTr("Stretch"), tip: qsTr("Covers the screen, stretched to its shape") }]
                        LButton {
                            required property var modelData
                            objectName: "mediaSize-" + modelData.key
                            text: modelData.name
                            Accessible.description: modelData.tip
                            variant: root.controller.shownMediaFit === modelData.key ? "primary" : "default"
                            implicitHeight: 28
                            radius: 6
                            fontSize: 11
                            onClicked: root.controller.shownMediaFit = modelData.key
                        }
                    }
                }
                // Where it starts and ends (kept with the video): Enter or
                // leaving the box sets them.
                Row {
                    Layout.alignment: Qt.AlignBottom
                    visible: root.controller.shownIsVideo && !root.controller.shownIsAudio
                    spacing: 4
                    component TimeBox: Rectangle {
                        id: box
                        property alias text: field.text
                        property string placeholder
                        signal done()
                        width: 64
                        height: 28
                        radius: 6
                        color: Theme.window
                        border.color: field.activeFocus ? Theme.next : Theme.border
                        TextInput {
                            id: field
                            anchors.fill: parent
                            anchors.leftMargin: 8
                            anchors.rightMargin: 8
                            verticalAlignment: TextInput.AlignVCenter
                            color: Theme.text
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            selectByMouse: true
                            onAccepted: { box.done(); focus = false }
                            onActiveFocusChanged: if (!activeFocus) box.done()
                        }
                        LText {
                            anchors.left: parent.left
                            anchors.leftMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            visible: field.text === "" && !field.activeFocus
                            text: box.placeholder
                            font.pixelSize: 12
                            color: Theme.textMuted
                        }
                    }
                    LText {
                        height: 28
                        verticalAlignment: Text.AlignVCenter
                        text: qsTr("Start")
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                    TimeBox {
                        id: startBox
                        objectName: "videoStart"
                        text: root.controller.shownVideoStart
                        placeholder: "0:00"
                        onDone: if (text !== root.controller.shownVideoStart) root.controller.setShownVideoTrim(startBox.text, endBox.text)
                    }
                    LText {
                        height: 28
                        verticalAlignment: Text.AlignVCenter
                        text: qsTr("End")
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                    TimeBox {
                        id: endBox
                        objectName: "videoEnd"
                        text: root.controller.shownVideoEnd
                        placeholder: qsTr("end")
                        onDone: if (text !== root.controller.shownVideoEnd) root.controller.setShownVideoTrim(startBox.text, endBox.text)
                    }
                }

                LButton {
                    objectName: "cuesButton"
                    Layout.alignment: Qt.AlignBottom
                    visible: root.cuesAvailable
                    text: qsTr("Cues")
                    implicitHeight: 28
                    radius: 6
                    fontSize: 11
                    onClicked: root.cuesRequested()
                }

                Row {
                    Layout.alignment: Qt.AlignBottom
                    spacing: 6
                    visible: root.controller.arrangement.length > 0

                    LText {
                        anchors.verticalCenter: parent.verticalCenter
                        rightPadding: 4
                        text: qsTr("Arrangement")
                        font.pixelSize: 12
                        color: Theme.textMuted
                    }
                    Repeater {
                        model: root.controller.arrangement
                        delegate: Rectangle {
                            id: chip
                            required property var modelData
                            width: chipLabel.implicitWidth + 20
                            height: 24
                            radius: 6
                            color: modelData.background
                            LText {
                                id: chipLabel
                                anchors.centerIn: parent
                                text: chip.modelData.label
                                color: chip.modelData.foreground
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                            }
                        }
                    }
                }
                }
            }

            Grid {
                id: grid
                width: parent.width
                spacing: 14
                columns: Math.max(1, Math.floor((width + spacing) / (root.controller.slideTileWidth + spacing)))

                Repeater {
                    id: slideRepeater
                    model: root.controller.slides
                    delegate: SlideThumb {
                        required property int index
                        required property string group
                        required property color colour
                        required property string text
                        required property var model // for its "elements" role (the card's own property)

                        objectName: "slide-" + index
                        width: (grid.width - (grid.columns - 1) * grid.spacing) / grid.columns
                        number: index + 1
                        groupLabel: group
                        groupColor: colour
                        slideText: text
                        elements: model.elements
                        status: index === root.controller.liveSlide ? "live"
                              : index === root.controller.previewSlide ? "next" : ""
                        editable: root.controller.slideTextForEdit(index) !== ""
                        onClicked: {
                            root.controller.activateSlide(index)
                            root.slideClicked(index)
                        }
                        onEditRequested: slideEditor.open(index)
                        onContextRequested: (x, y, keyboard) => root.openSlideMenu(this, x, y, keyboard)
                    }
                }
            }
        }
    }

    // A library picture or video dropped on the slides: this song's own
    // background, kept with it.
    BackgroundDrop {
        objectName: "gridBackgroundDrop"
        enabled: root.controller.slides.count > 0
        hint: qsTr("Drop to use as this item's background")
        onMediaDropped: row => root.controller.setItemBackground(row)
    }

    // Quick fix of one slide's words, over the grid (Escape cancels,
    // Ctrl+Enter saves). Live slides change at once.
    Rectangle {
        id: slideEditor
        objectName: "slideEditor"
        property int index: -1
        function open(i) {
            index = i
            editText.text = root.controller.slideTextForEdit(i)
            visible = true
            editText.forceActiveFocus()
            editText.cursorPosition = editText.length
        }
        function save() {
            if (root.controller.editSlideText(index, editText.text))
                visible = false
        }
        visible: false
        z: 100
        anchors.centerIn: parent
        width: Math.min(parent.width - 40, 520)
        height: editColumn.implicitHeight + 28
        radius: 10
        color: Theme.raised
        border.color: Theme.next
        border.width: 2
        Keys.onEscapePressed: visible = false
        ColumnLayout {
            id: editColumn
            anchors.fill: parent
            anchors.margins: 14
            spacing: 8
            SectionLabel { text: qsTr("EDIT SLIDE %1").arg(slideEditor.index + 1) }
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: Math.max(90, editText.contentHeight + 16)
                radius: 6
                color: Theme.window
                border.color: Theme.border
                TextEdit {
                    id: editText
                    objectName: "slideEditText"
                    anchors.fill: parent
                    anchors.margins: 8
                    color: Theme.text
                    font.family: Theme.fontFamily
                    font.pixelSize: 14
                    wrapMode: TextEdit.Wrap
                    selectByMouse: true
                    Keys.onEscapePressed: slideEditor.visible = false
                    Keys.onPressed: event => {
                        if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && (event.modifiers & Qt.ControlModifier)) {
                            slideEditor.save()
                            event.accepted = true
                        }
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                LText {
                    Layout.fillWidth: true
                    text: qsTr("Saved with the song. Ctrl+Enter saves.")
                    font.pixelSize: 11
                    color: Theme.textMuted
                    wrapMode: Text.WordWrap
                }
                LButton {
                    objectName: "slideEditCancel"
                    text: qsTr("Cancel")
                    implicitHeight: 30
                    radius: 6
                    onClicked: slideEditor.visible = false
                }
                LButton {
                    objectName: "slideEditSave"
                    text: qsTr("Save")
                    variant: "primary"
                    implicitHeight: 30
                    radius: 6
                    onClicked: slideEditor.save()
                }
            }
        }
    }

    LText {
        anchors.centerIn: parent
        visible: root.controller.slides.count === 0
        text: root.controller.itemTitle === "" ? qsTr("Select an item in the service plan to see its slides.")
                                                : qsTr("This item has no slides.")
        color: Theme.textMuted
    }
}
