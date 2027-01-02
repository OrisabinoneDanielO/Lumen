import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import Lumen.Slides

// Edit mode (batch 16), after design/mockups/Editor.html: the slide editor.
// It works on a draft of the selected item; nothing is stored, and nothing
// reaches the screen, until Save. Slides presentations take text boxes,
// shapes, pictures, videos, clocks and countdowns, placed on the canvas by
// dragging (the corner handle resizes) and styled on the right. Songs are
// edited as lyrics: a blank line starts a slide, [Verse 2] starts a group.
// Shown only with experimental/editor on.
Rectangle {
    id: root

    // A small ‹ › × button on an arrangement chip.
    component ChipButton: LText {
        id: chipButton
        signal activated()
        property string tip
        width: 16
        height: 28
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        color: Theme.textMuted
        font.pixelSize: 12
        MouseArea {
            id: chipArea
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            hoverEnabled: true
            onClicked: chipButton.activated()
        }
        Loader {
            active: chipButton.tip !== "" && chipArea.containsMouse
            anchors.fill: parent
            sourceComponent: LToolTip { text: chipButton.tip }
        }
    }

    required property QtObject controller
    property QtObject editor: null
    property QtObject timers: null // for countdown elements

    readonly property bool ready: editor !== null && editor.open
    // A slide of the strip (it is chosen first): the buttons beside it.
    function openSlideMenu(card, x, y, keyboard) {
        slideMenu.popup(card, x, y, keyboard, [
            { name: "editorMenuAdd", text: qsTr("+ Slide"), run: () => root.editor.addSlide() },
            { name: "editorMenuDuplicate", text: qsTr("Duplicate"), run: () => root.editor.duplicateSlide() },
            { name: "editorMenuDelete", text: qsTr("Delete"), danger: true, confirm: true,
              run: () => root.editor.removeSlide() }
        ])
    }
    ContextMenu {
        id: slideMenu
        objectName: "editorSlideMenu"
    }
    readonly property var element: ready ? editor.selected : ({})
    readonly property bool hasElement: ready && editor.element >= 0
    readonly property var style: hasElement && element.style ? element.style : ({})
    readonly property string type: hasElement ? (element.type || "") : ""
    readonly property bool textLike: type === "text" || type === "clock" || type === "timer"
    // The draft follows the item chosen (in the plan or the library). With
    // unsaved changes to another item, it asks: save, discard, or keep
    // editing; it never drops them unasked.
    readonly property string chosenId: controller.selectedPresentationId
    property bool otherChosen: false

    function openDraft() {
        if (!editor || !visible)
            return
        if (!editor.dirty) {
            editor.openSelected()
            otherChosen = false
        } else {
            otherChosen = editor.presentationId !== chosenId && chosenId !== ""
        }
    }
    onVisibleChanged: openDraft()
    onChosenIdChanged: openDraft()

    // With glass (Plan ▾ → Appearance → Glass) the editor is one glass panel
    // in the slides' place (its top bar, lyrics and style columns clear over
    // it); the canvas, slide cards and text wells stay solid.
    color: Theme.glass ? Theme.clear : Theme.window
    clip: true
    Loader {
        anchors.fill: parent
        z: -1
        active: Theme.glass && root.visible
        sourceComponent: GlassPanel {}
    }

    GlassPopup {
        objectName: "editorUnsaved"
        visible: root.otherChosen && root.editor !== null && root.editor.dirty
        z: 40
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 12
        width: Math.min(parent.width - 32, unsavedRow.implicitWidth + 32)
        height: unsavedRow.implicitHeight + 20
        border.color: Theme.warnBorder
        RowLayout {
            id: unsavedRow
            anchors.centerIn: parent
            spacing: 8
            LText {
                text: qsTr("Unsaved changes to \"%1\".").arg(root.editor ? root.editor.title : "")
                font.pixelSize: 12
            }
            LButton {
                objectName: "editorUnsavedSave"
                text: qsTr("Save, then edit the new item")
                variant: "primary"
                implicitHeight: 28
                radius: 6
                onClicked: {
                    root.editor.save()
                    root.openDraft()
                }
            }
            LButton {
                objectName: "editorUnsavedDiscard"
                text: qsTr("Discard")
                variant: "warn"
                implicitHeight: 28
                radius: 6
                onClicked: {
                    root.editor.openPresentation(root.editor.presentationId) // back as saved
                    root.openDraft()
                }
            }
            LButton {
                objectName: "editorUnsavedKeep"
                text: qsTr("Keep editing")
                implicitHeight: 28
                radius: 6
                onClicked: root.otherChosen = false
            }
        }
    }

    component Small: LButton {
        implicitHeight: 28
        radius: 6
        fontSize: 11
    }
    component Choice: LButton {
        property bool chosen: false
        implicitHeight: 28
        radius: 6
        fontSize: 11
        variant: chosen ? "primary" : "default"
    }
    component Swatches: ColourSwatches {}

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // ---- top: title, state, Cancel and Save ----
        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 52
            color: Theme.panelFill
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                spacing: 10
                SearchField {
                    id: titleField
                    objectName: "editorTitle"
                    inputName: "editorTitleText"
                    Layout.preferredWidth: 260
                    visible: root.ready
                    text: root.ready ? root.editor.title : ""
                    placeholder: qsTr("Title")
                    onAccepted: root.editor.title = text
                }
                LText {
                    objectName: "editorState"
                    Layout.fillWidth: true
                    text: !root.ready ? qsTr("Select an item in the plan to edit it.")
                          : root.editor.message !== "" && !root.editor.dirty ? root.editor.message
                          : root.editor.dirty ? qsTr("Unsaved changes. Nothing reaches the screen until you save.")
                          : qsTr("Nothing here reaches the screen until you save.")
                    color: root.ready && root.editor.dirty ? Theme.accentText : Theme.textMuted
                    font.pixelSize: 12
                }
                Small {
                    objectName: "editorNew"
                    tip: qsTr("Start a new set of slides")
                    text: qsTr("New slides")
                    visible: root.editor !== null
                    onClicked: root.editor.newPresentation(qsTr("New slides"))
                }
                Small {
                    objectName: "editorCancel"
                    tip: qsTr("Throw away the changes since the last save")
                    text: qsTr("Cancel")
                    enabled: root.ready && root.editor.dirty
                    opacity: enabled ? 1 : 0.5
                    onClicked: root.editor.cancel()
                }
                Small {
                    objectName: "editorSave"
                    tip: qsTr("Save the slides so they can go on the screen")
                    text: qsTr("Save")
                    variant: "primary"
                    enabled: root.ready && (root.editor.dirty || titleField.text !== root.editor.title)
                    opacity: enabled ? 1 : 0.5
                    onClicked: {
                        if (titleField.text !== "" && titleField.text !== root.editor.title)
                            root.editor.title = titleField.text
                        root.editor.save()
                    }
                }
            }
            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: 1
                color: Theme.border
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            // ---- left: lyrics (songs) ----
            Rectangle {
                visible: root.ready && root.editor.isSong
                Layout.preferredWidth: 280
                Layout.fillHeight: true
                color: Theme.panelFill
                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 14
                    spacing: 8
                    SectionLabel { text: qsTr("LYRICS") }
                    LText {
                        Layout.fillWidth: true
                        text: qsTr("Type or paste lyrics. A blank line starts a new slide; a line like [Verse 2] starts a new group.")
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                    // Name the part the cursor is in: "[Verse 2]" (the next
                    // number), "[Chorus]"...; a part already labelled is relabelled.
                    Flow {
                        objectName: "sectionButtons"
                        Layout.fillWidth: true
                        spacing: 4
                        Repeater {
                            model: [{ k: "Verse", t: qsTr("Verse"), n: true }, { k: "Chorus", t: qsTr("Chorus"), n: false },
                                    { k: "Pre-chorus", t: qsTr("Pre-chorus"), n: false }, { k: "Bridge", t: qsTr("Bridge"), n: false },
                                    { k: "Tag", t: qsTr("Tag"), n: false }, { k: "Ending", t: qsTr("Ending"), n: false }]
                            delegate: LButton {
                                required property var modelData
                                objectName: "insertSection-" + modelData.k
                                tip: qsTr("Name the part at the cursor: %1").arg(modelData.t)
                                text: "+ " + modelData.t
                                implicitHeight: 24
                                radius: 6
                                fontSize: 11
                                onClicked: {
                                    // The part the cursor is in: from the blank line before it.
                                    const text = lyrics.text
                                    const pos = lyrics.cursorPosition
                                    const gap = text.lastIndexOf("\n\n", Math.max(0, pos - 1))
                                    const start = gap < 0 ? 0 : gap + 2
                                    let label = modelData.k
                                    if (modelData.n) {
                                        const found = text.slice(0, start).match(/^\[Verse[^\]]*\]/gim)
                                        label += " " + ((found ? found.length : 0) + 1)
                                    }
                                    const header = "[" + label + "]"
                                    const lineEnd = text.indexOf("\n", start)
                                    const firstLine = text.slice(start, lineEnd < 0 ? text.length : lineEnd)
                                    lyrics.forceActiveFocus()
                                    if (/^\[[^\]]*\]\s*$/.test(firstLine)) {
                                        // Already labelled: relabel it.
                                        lyrics.remove(start, start + firstLine.length)
                                        lyrics.insert(start, header)
                                    } else {
                                        lyrics.insert(start, header + "\n")
                                    }
                                    lyrics.cursorPosition = start + header.length
                                }
                            }
                        }
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        radius: 6
                        color: Theme.window
                        border.color: lyrics.activeFocus ? Theme.next : Theme.border
                        Flickable {
                            id: lyricsFlick
                            anchors.fill: parent
                            anchors.margins: 8
                            contentHeight: lyrics.contentHeight
                            clip: true
                            TextEdit {
                                id: lyrics
                                objectName: "editorLyrics"
                                width: lyricsFlick.width
                                text: root.ready ? root.editor.lyrics : ""
                                color: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                wrapMode: TextEdit.Wrap
                                selectByMouse: true
                                onTextChanged: if (root.ready && activeFocus) root.editor.lyrics = text
                            }
                        }
                    }
                    // How much goes on a slide: Auto-split, saving and new
                    // imports follow it.
                    Flow {
                        objectName: "slideSizeRow"
                        Layout.fillWidth: true
                        spacing: 4
                        LText {
                            height: 26
                            verticalAlignment: Text.AlignVCenter
                            rightPadding: 4
                            text: qsTr("Slide size")
                            font.pixelSize: 11
                            color: Theme.textMuted
                        }
                        Repeater {
                            model: [{ n: 2, t: qsTr("2 lines") }, { n: 4, t: qsTr("4 lines") }, { n: 0, t: qsTr("Fit screen") }]
                            delegate: LButton {
                                required property var modelData
                                objectName: "slideSize-" + modelData.n
                                tip: qsTr("How much goes on each slide")
                                text: modelData.t
                                variant: root.ready && root.editor.linesPerSlide === modelData.n ? "primary" : "default"
                                implicitHeight: 26
                                radius: 6
                                fontSize: 11
                                onClicked: root.editor.linesPerSlide = modelData.n
                            }
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        LButton {
                            objectName: "autoSplit"
                            tip: qsTr("Split the words into slides again")
                            Layout.fillWidth: true
                            implicitHeight: 32
                            radius: 6
                            text: qsTr("Auto-split slides")
                            onClicked: root.editor.autoSplit()
                        }
                        LButton {
                            objectName: "editArrangement"
                            tip: qsTr("Choose the order the parts play in")
                            Layout.fillWidth: true
                            implicitHeight: 32
                            radius: 6
                            text: qsTr("Edit arrangement")
                            variant: arrangementBox.visible ? "primary" : "default"
                            onClicked: arrangementBox.visible = !arrangementBox.visible
                        }
                    }
                    // The play order: groups as chips, repeats allowed.
                    ColumnLayout {
                        id: arrangementBox
                        objectName: "arrangementBox"
                        visible: false
                        Layout.fillWidth: true
                        spacing: 6
                        SectionLabel {
                            text: root.ready && root.editor.arrangementCustom ? qsTr("PLAY ORDER") : qsTr("PLAY ORDER · AS WRITTEN")
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 4
                            Repeater {
                                model: root.ready ? root.editor.arrangement : []
                                delegate: Rectangle {
                                    id: orderChip
                                    required property string modelData
                                    required property int index
                                    objectName: "order-" + index
                                    width: orderRow.implicitWidth + 16
                                    height: 28
                                    radius: 6
                                    color: Theme.raised
                                    border.color: Theme.border
                                    Accessible.role: Accessible.ListItem
                                    Accessible.name: modelData
                                    Row {
                                        id: orderRow
                                        anchors.centerIn: parent
                                        spacing: 2
                                        ChipButton {
                                            objectName: "orderEarlier-" + orderChip.index
                                            visible: orderChip.index > 0
                                            text: "‹"
                                            Accessible.name: qsTr("Earlier")
                                            tip: qsTr("Move earlier in the play order")
                                            onActivated: root.editor.moveInArrangement(orderChip.index, orderChip.index - 1)
                                        }
                                        LText {
                                            height: 28
                                            verticalAlignment: Text.AlignVCenter
                                            text: orderChip.modelData
                                            font.pixelSize: 12
                                        }
                                        ChipButton {
                                            objectName: "orderLater-" + orderChip.index
                                            visible: orderChip.index < root.editor.arrangement.length - 1
                                            text: "›"
                                            Accessible.name: qsTr("Later")
                                            tip: qsTr("Move later in the play order")
                                            onActivated: root.editor.moveInArrangement(orderChip.index, orderChip.index + 1)
                                        }
                                        ChipButton {
                                            objectName: "orderRemove-" + orderChip.index
                                            visible: root.editor.arrangement.length > 1
                                            text: "×"
                                            Accessible.name: qsTr("Remove")
                                            tip: qsTr("Take out of the play order")
                                            onActivated: root.editor.removeFromArrangement(orderChip.index)
                                        }
                                    }
                                }
                            }
                        }
                        LText {
                            text: qsTr("Add a group:")
                            font.pixelSize: 11
                            color: Theme.textMuted
                        }
                        Flow {
                            Layout.fillWidth: true
                            spacing: 4
                            Repeater {
                                model: root.ready ? root.editor.groupLabels : []
                                delegate: LButton {
                                    required property string modelData
                                    objectName: "orderAdd-" + modelData
                                    tip: qsTr("Add %1 to the play order").arg(modelData)
                                    implicitHeight: 28
                                    radius: 6
                                    text: "+ " + modelData
                                    variant: "ghost"
                                    onClicked: root.editor.addToArrangement(modelData)
                                }
                            }
                        }
                        LButton {
                            objectName: "orderReset"
                            tip: qsTr("Play the parts in the order they are written")
                            implicitHeight: 28
                            radius: 6
                            text: qsTr("As written")
                            enabled: root.ready && root.editor.arrangementCustom
                            onClicked: root.editor.resetArrangement()
                        }
                    }
                }
                Rectangle {
                    anchors.right: parent.right
                    width: 1
                    height: parent.height
                    color: Theme.border
                }
            }

            // ---- centre: insert, canvas, slides ----
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.margins: 16
                spacing: 12

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    LText {
                        text: qsTr("Insert")
                        font.pixelSize: 12
                        color: Theme.textMuted
                    }
                    Repeater {
                        model: [
                            { type: "text", label: qsTr("Text box"), tip: qsTr("Add a box of words") },
                            { type: "shape", label: qsTr("Shape"), tip: qsTr("Add a coloured shape") },
                            { type: "image", label: qsTr("Image"), tip: qsTr("Add a picture from a file") },
                            { type: "video", label: qsTr("Video"), tip: qsTr("Add a video from a file") },
                            { type: "clock", label: qsTr("Clock"), tip: qsTr("Add a clock") },
                            { type: "timer", label: qsTr("Countdown"), tip: qsTr("Add a countdown") }
                        ]
                        delegate: LButton {
                            required property var modelData
                            objectName: "editorInsert-" + modelData.type
                            tip: modelData.tip
                            text: modelData.label
                            implicitHeight: 32
                            enabled: root.ready && root.editor.canInsert
                            opacity: enabled ? 1 : 0.5
                            onClicked: {
                                if (modelData.type === "image" || modelData.type === "video") {
                                    mediaDialog.insertType = modelData.type
                                    mediaDialog.active = true
                                } else {
                                    root.editor.addElement(modelData.type)
                                }
                            }
                        }
                    }
                    // Gives way first when the window is narrow.
                    LText {
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.preferredWidth: 0
                        horizontalAlignment: Text.AlignRight
                        text: "1920 × 1080"
                        font.pixelSize: 12
                        color: Theme.textMuted
                    }
                }

                // Canvas: the slide being edited, with the title-safe area.
                Item {
                    Layout.fillWidth: true
                    Layout.fillHeight: true

                    Rectangle {
                        id: canvas
                        objectName: "editorCanvas"
                        anchors.centerIn: parent
                        width: Math.min(parent.width, parent.height * 16 / 9)
                        height: width * 9 / 16
                        color: Theme.slideBackground
                        border.color: Theme.border
                        clip: true
                        readonly property real scale: width / 1920

                        // A click on empty canvas drops the selection.
                        MouseArea {
                            anchors.fill: parent
                            onClicked: if (root.ready) root.editor.element = -1
                        }

                        ComposedSlide {
                            anchors.fill: parent
                            visible: root.ready && root.editor.canInsert
                            elements: root.ready ? root.editor.elements : []
                            playVideo: false
                            Timer {
                                interval: 500
                                repeat: true
                                running: root.visible
                                onTriggered: parent.wallMs = Date.now()
                            }
                        }
                        // Songs and other items: their text as it reads.
                        LText {
                            anchors.fill: parent
                            anchors.margins: parent.width * 0.08
                            visible: !(root.ready && root.editor.canInsert)
                            text: root.ready && root.editor.slides.count > root.editor.slide
                                  ? root.editor.slides.get(root.editor.slide).text : ""
                            color: Theme.slideText
                            font.pixelSize: Math.max(12, canvas.height * 0.07)
                            font.weight: Font.DemiBold
                            wrapMode: Text.WordWrap
                            elide: Text.ElideNone
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: parent.width * 0.05
                            color: "transparent"
                            border.color: Theme.slideGuide
                            border.width: 1
                        }

                        // Snap guides while dragging.
                        Repeater {
                            model: root.ready ? root.editor.guides : []
                            delegate: Rectangle {
                                required property var modelData
                                objectName: "editorGuide"
                                color: Theme.next
                                x: modelData.x !== undefined ? modelData.x * canvas.scale : 0
                                y: modelData.y !== undefined ? modelData.y * canvas.scale : 0
                                width: modelData.x !== undefined ? 1 : canvas.width
                                height: modelData.y !== undefined ? 1 : canvas.height
                            }
                        }

                        // Handles: select, drag to move, corner to resize.
                        Repeater {
                            model: root.ready && root.editor.canInsert ? root.editor.elements : []
                            delegate: Item {
                                id: box
                                required property var modelData
                                required property int index
                                readonly property bool chosen: root.editor.element === index
                                objectName: "editorElement-" + index
                                x: modelData.frame[0] * canvas.scale
                                y: modelData.frame[1] * canvas.scale
                                width: modelData.frame[2] * canvas.scale
                                height: modelData.frame[3] * canvas.scale

                                Rectangle {
                                    anchors.fill: parent
                                    color: "transparent"
                                    border.width: box.chosen ? 2 : 1
                                    border.color: box.chosen ? Theme.next : Theme.slideHandle
                                }
                                MouseArea {
                                    id: mover
                                    anchors.fill: parent
                                    cursorShape: Qt.SizeAllCursor
                                    property point start
                                    property var frame
                                    onPressed: mouse => {
                                        root.editor.element = box.index
                                        start = mapToItem(canvas, mouse.x, mouse.y)
                                        frame = box.modelData.frame
                                    }
                                    onPositionChanged: mouse => {
                                        const now = mapToItem(canvas, mouse.x, mouse.y)
                                        // Pulled to the centre lines and edges (Alt: free).
                                        const f = (mouse.modifiers & Qt.AltModifier)
                                            ? ({x: frame[0] + (now.x - start.x) / canvas.scale, y: frame[1] + (now.y - start.y) / canvas.scale, width: frame[2], height: frame[3]})
                                            : root.editor.snap(frame[0] + (now.x - start.x) / canvas.scale,
                                                               frame[1] + (now.y - start.y) / canvas.scale, frame[2], frame[3], false)
                                        root.editor.setFrame(box.index, f.x, f.y, f.width, f.height)
                                    }
                                    onReleased: root.editor.endGesture()
                                }
                                Rectangle {
                                    objectName: "editorHandle-" + box.index
                                    visible: box.chosen
                                    width: 12
                                    height: 12
                                    radius: 2
                                    x: parent.width - 6
                                    y: parent.height - 6
                                    color: Theme.next
                                    MouseArea {
                                        anchors.fill: parent
                                        anchors.margins: -4
                                        cursorShape: Qt.SizeFDiagCursor
                                        property point start
                                        property var frame
                                        onPressed: mouse => {
                                            start = mapToItem(canvas, mouse.x, mouse.y)
                                            frame = box.modelData.frame
                                        }
                                        onPositionChanged: mouse => {
                                            const now = mapToItem(canvas, mouse.x, mouse.y)
                                            const f = root.editor.snap(frame[0], frame[1],
                                                                       frame[2] + (now.x - start.x) / canvas.scale,
                                                                       frame[3] + (now.y - start.y) / canvas.scale, true)
                                            root.editor.setFrame(box.index, frame[0], frame[1], f.width, f.height)
                                        }
                                        onReleased: root.editor.endGesture()
                                    }
                                }
                            }
                        }
                    }
                }

                // Slide strip, with adding and removing slides.
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Flickable {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 104
                        clip: true
                        contentWidth: strip.width
                        flickableDirection: Flickable.HorizontalFlick
                        boundsBehavior: Flickable.StopAtBounds

                        Row {
                            id: strip
                            spacing: 8

                            Repeater {
                                model: root.editor !== null ? root.editor.slides : root.controller.slides
                                delegate: Rectangle {
                                    id: card
                                    required property int index
                                    required property string group
                                    required property string text
                                    readonly property bool chosen: root.editor !== null ? index === root.editor.slide
                                                                                        : index === root.controller.selectedSlide

                                    objectName: "editorSlide-" + index
                                    width: 150
                                    height: 100
                                    radius: 8
                                    color: Theme.panel
                                    border.width: 2
                                    border.color: chosen ? Theme.next : Theme.border
                                    Accessible.role: Accessible.Button
                                    Accessible.name: qsTr("Slide %1, %2").arg(index + 1).arg(group)

                                    LText {
                                        x: 8
                                        y: 6
                                        text: card.group + " · " + (card.index + 1)
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                    }
                                    Rectangle {
                                        x: 6
                                        y: 26
                                        width: parent.width - 12
                                        height: parent.height - 32
                                        radius: 4
                                        color: Theme.slideBackground
                                        clip: true
                                        ComposedSlide {
                                            anchors.fill: parent
                                            visible: root.editor !== null && root.editor.canInsert
                                            elements: visible ? root.editor.slides.get(card.index).elements : []
                                            playVideo: false
                                        }
                                        LText {
                                            anchors.fill: parent
                                            anchors.margins: 4
                                            visible: !(root.editor !== null && root.editor.canInsert)
                                            text: card.text
                                            color: Theme.slideText
                                            font.pixelSize: 8
                                            wrapMode: Text.WordWrap
                                            horizontalAlignment: Text.AlignHCenter
                                            verticalAlignment: Text.AlignVCenter
                                        }
                                    }
                                    function choose() {
                                        if (root.editor !== null)
                                            root.editor.slide = card.index
                                        root.controller.activateSlide(card.index)
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: card.choose()
                                    }
                                    ContextArea {
                                        enabled: root.ready && root.editor.canInsert
                                        onRequested: (x, y, keyboard) => {
                                            card.choose()
                                            root.openSlideMenu(card, x, y, keyboard)
                                        }
                                    }
                                }
                            }
                        }
                    }
                    ColumnLayout {
                        visible: root.ready && root.editor.canInsert
                        spacing: 6
                        Small {
                            objectName: "editorAddSlide"
                            tip: qsTr("Add a new slide")
                            text: qsTr("+ Slide")
                            onClicked: root.editor.addSlide()
                        }
                        Small {
                            objectName: "editorDuplicateSlide"
                            tip: qsTr("Copy this slide")
                            text: qsTr("Duplicate")
                            onClicked: root.editor.duplicateSlide()
                        }
                        Small {
                            objectName: "editorRemoveSlide"
                            tip: qsTr("Delete this slide")
                            text: qsTr("Delete")
                            onClicked: root.editor.removeSlide()
                        }
                    }
                }
            }

            // ---- right: theme, element style, background, transition ----
            Rectangle {
                Layout.preferredWidth: 300
                Layout.fillHeight: true
                color: Theme.panelFill

                Rectangle {
                    width: 1
                    height: parent.height
                    color: Theme.border
                }

                Flickable {
                    anchors.fill: parent
                    anchors.leftMargin: 17
                    anchors.rightMargin: 16
                    anchors.topMargin: 16
                    contentHeight: panel.implicitHeight + 24
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds

                    Column {
                        id: panel
                        width: parent.width
                        spacing: 10
                        enabled: root.ready
                        opacity: root.ready ? 1 : 0.5

                        SectionLabel { text: qsTr("THEME") }
                        Flow {
                            width: parent.width
                            spacing: 6
                            Choice {
                                objectName: "editorTheme-none"
                                text: qsTr("None")
                                chosen: root.ready && root.editor.theme < 0
                                onClicked: root.editor.setTheme(-1)
                            }
                            Repeater {
                                model: root.editor !== null ? root.editor.themes : null
                                delegate: Choice {
                                    required property int index
                                    required property string name
                                    objectName: "editorTheme-" + index
                                    text: name
                                    chosen: root.ready && root.editor.theme === index
                                    onClicked: root.editor.setTheme(index)
                                }
                            }
                        }

                        // The selected element.
                        SectionLabel {
                            visible: root.hasElement
                            text: root.type === "text" ? qsTr("TEXT") : root.type === "shape" ? qsTr("SHAPE")
                                : root.type === "image" ? qsTr("PICTURE") : root.type === "video" ? qsTr("VIDEO")
                                : root.type === "clock" ? qsTr("CLOCK") : qsTr("COUNTDOWN")
                        }
                        LText {
                            width: parent.width
                            visible: root.ready && root.editor.canInsert && !root.hasElement
                            text: qsTr("Click an element on the slide to style it, or insert one.")
                            wrapMode: Text.WordWrap
                            font.pixelSize: 11
                            color: Theme.textMuted
                        }
                        Rectangle {
                            visible: root.type === "text"
                            width: parent.width
                            height: 80
                            radius: 6
                            color: Theme.window
                            border.color: elementText.activeFocus ? Theme.next : Theme.border
                            TextEdit {
                                id: elementText
                                objectName: "editorText"
                                anchors.fill: parent
                                anchors.margins: 8
                                text: root.type === "text" ? root.element.text : ""
                                color: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                wrapMode: TextEdit.Wrap
                                selectByMouse: true
                                onTextChanged: if (activeFocus) root.editor.setText(text)
                            }
                        }
                        Flow {
                            visible: root.textLike
                            width: parent.width
                            spacing: 6
                            Repeater {
                                model: ["Noto Sans", "Noto Serif", "Inter"]
                                delegate: Choice {
                                    required property string modelData
                                    objectName: "editorFont-" + modelData
                                    text: modelData
                                    chosen: (root.style.font || "Noto Sans") === modelData
                                    onClicked: root.editor.setStyle("font", modelData)
                                }
                            }
                        }
                        Row {
                            visible: root.textLike
                            spacing: 6
                            Small {
                                objectName: "editorSizeDown"
                                tip: qsTr("Smaller text")
                                text: "−"
                                onClicked: root.editor.setStyle("size", Math.max(12, (root.style.size || 64) - 4))
                            }
                            LText {
                                objectName: "editorSize"
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("%1 px").arg(root.style.size || 64)
                                font.pixelSize: 12
                            }
                            Small {
                                objectName: "editorSizeUp"
                                tip: qsTr("Bigger text")
                                text: "+"
                                onClicked: root.editor.setStyle("size", Math.min(400, (root.style.size || 64) + 4))
                            }
                        }
                        Row {
                            visible: root.textLike
                            spacing: 6
                            Repeater {
                                model: [{ v: "left", l: qsTr("Left"), tip: qsTr("Line the words up on the left") }, { v: "center", l: qsTr("Centre"), tip: qsTr("Centre the words") }, { v: "right", l: qsTr("Right"), tip: qsTr("Line the words up on the right") }]
                                delegate: Choice {
                                    required property var modelData
                                    objectName: "editorAlign-" + modelData.v
                                    tip: modelData.tip
                                    text: modelData.l
                                    chosen: (root.style.align || "center") === modelData.v
                                    onClicked: root.editor.setStyle("align", modelData.v)
                                }
                            }
                        }
                        Swatches {
                            visible: root.textLike
                            current: root.style.colour || Theme.slideText.toString().toUpperCase()
                            onPicked: colour => root.editor.setStyle("colour", colour)
                        }
                        Flow {
                            visible: root.textLike
                            width: parent.width
                            spacing: 6
                            Choice {
                                objectName: "editorBold"
                                tip: qsTr("Make the words bold")
                                text: qsTr("Bold")
                                chosen: root.style.bold === true
                                onClicked: root.editor.setStyle("bold", !chosen)
                            }
                            Choice {
                                objectName: "editorShadow"
                                tip: qsTr("Put a shadow behind the words")
                                text: qsTr("Drop shadow")
                                chosen: root.style.shadow === true
                                onClicked: root.editor.setStyle("shadow", !chosen)
                            }
                            Choice {
                                objectName: "editorOutline"
                                tip: qsTr("Draw a line round the letters")
                                text: qsTr("Outline")
                                chosen: (root.style.outline || 0) > 0
                                onClicked: root.editor.setStyle("outline", chosen ? 0 : 2)
                            }
                            Choice {
                                objectName: "editorFit"
                                tip: qsTr("Make long words smaller so they fit the box")
                                text: qsTr("Shrink to fit")
                                chosen: root.style.fit !== false
                                onClicked: root.editor.setStyle("fit", !chosen)
                            }
                        }
                        // Over a picture or video the words get an outline and a
                        // shadow, unless switched off for them.
                        Flow {
                            visible: root.textLike
                            width: parent.width
                            spacing: 6
                            LText {
                                height: 30
                                verticalAlignment: Text.AlignVCenter
                                text: qsTr("Keep readable")
                                font.pixelSize: Theme.fontCaption
                                color: Theme.textMuted
                            }
                            Choice {
                                objectName: "editorReadableHelp"
                                tip: qsTr("Outline and shadow over pictures and video")
                                text: qsTr("Help")
                                chosen: root.style.readable !== "off"
                                onClicked: root.editor.setStyle("readable", "help")
                            }
                            Choice {
                                objectName: "editorReadableOff"
                                tip: qsTr("Leave the words as you set them")
                                text: qsTr("Off")
                                chosen: root.style.readable === "off"
                                onClicked: root.editor.setStyle("readable", "off")
                            }
                        }
                        Row {
                            visible: root.type === "clock"
                            spacing: 6
                            Choice {
                                objectName: "editorClock24"
                                tip: qsTr("Show the time like 18:30")
                                text: qsTr("24-hour")
                                chosen: (root.style.format || "hh:mm") === "hh:mm"
                                onClicked: root.editor.setStyle("format", "hh:mm")
                            }
                            Choice {
                                objectName: "editorClock12"
                                tip: qsTr("Show the time like 6:30 PM")
                                text: qsTr("12-hour")
                                chosen: root.style.format === "h:mm AP"
                                onClicked: root.editor.setStyle("format", "h:mm AP")
                            }
                        }
                        Flow {
                            visible: root.type === "timer"
                            width: parent.width
                            spacing: 6
                            Repeater {
                                model: root.timers ? root.timers.timers : null
                                delegate: Choice {
                                    required property int index
                                    required property string name
                                    objectName: "editorTimer-" + index
                                    text: name
                                    chosen: root.element.timerName === name
                                    onClicked: root.editor.setTimerName(name)
                                }
                            }
                        }
                        Swatches {
                            visible: root.type === "shape"
                            current: root.style.fill || Theme.slideShapeFill.toString().toUpperCase()
                            onPicked: colour => root.editor.setStyle("fill", colour)
                        }
                        Row {
                            visible: root.type === "shape"
                            spacing: 6
                            Choice {
                                objectName: "editorShapeRect"
                                tip: qsTr("Make the shape a rectangle")
                                text: qsTr("Rectangle")
                                chosen: root.style.shape !== "ellipse"
                                onClicked: root.editor.setStyle("shape", "rect")
                            }
                            Choice {
                                objectName: "editorShapeEllipse"
                                tip: qsTr("Make the shape an ellipse")
                                text: qsTr("Ellipse")
                                chosen: root.style.shape === "ellipse"
                                onClicked: root.editor.setStyle("shape", "ellipse")
                            }
                        }
                        LText {
                            visible: root.type === "image" || root.type === "video"
                            width: parent.width
                            text: root.hasElement ? (root.element.media || "") : ""
                            elide: Text.ElideMiddle
                            font.pixelSize: 11
                            color: Theme.textMuted
                        }
                        Row {
                            visible: root.type === "image" || root.type === "video"
                            spacing: 6
                            Choice {
                                objectName: "editorFitContain"
                                tip: qsTr("Show the whole picture")
                                text: qsTr("Fit")
                                chosen: root.style.fit !== "cover"
                                onClicked: root.editor.setStyle("fit", "contain")
                            }
                            Choice {
                                objectName: "editorFitCover"
                                tip: qsTr("Fill the box, cutting off the edges")
                                text: qsTr("Fill")
                                chosen: root.style.fit === "cover"
                                onClicked: root.editor.setStyle("fit", "cover")
                            }
                        }
                        Row {
                            visible: root.ready && root.editor.canInsert
                            spacing: 6
                            Small {
                                objectName: "editorUndo"
                                tip: qsTr("Undo the last change")
                                text: qsTr("Undo")
                                enabled: root.ready && root.editor.canUndo
                                onClicked: root.editor.undo()
                            }
                            Small {
                                objectName: "editorRedo"
                                tip: qsTr("Bring back the change you undid")
                                text: qsTr("Redo")
                                enabled: root.ready && root.editor.canRedo
                                onClicked: root.editor.redo()
                            }
                        }
                        Flow {
                            visible: root.hasElement
                            width: parent.width
                            spacing: 6
                            Small {
                                objectName: "editorRaise"
                                tip: qsTr("Bring one step forward")
                                text: qsTr("Forward")
                                onClicked: root.editor.raise()
                            }
                            Small {
                                objectName: "editorLower"
                                tip: qsTr("Send one step back")
                                text: qsTr("Back")
                                onClicked: root.editor.lower()
                            }
                            Small {
                                objectName: "editorToFront"
                                tip: qsTr("Put in front of everything")
                                text: qsTr("To front")
                                onClicked: root.editor.toFront()
                            }
                            Small {
                                objectName: "editorToBack"
                                tip: qsTr("Put behind everything")
                                text: qsTr("To back")
                                onClicked: root.editor.toBack()
                            }
                            Small {
                                objectName: "editorDelete"
                                tip: qsTr("Delete this element")
                                text: qsTr("Delete")
                                variant: "warn"
                                onClicked: root.editor.removeElement()
                            }
                        }

                        SectionLabel {
                            visible: root.ready && root.editor.canInsert
                            text: qsTr("BACKGROUND")
                        }
                        Small {
                            objectName: "editorBackground"
                            visible: root.ready && root.editor.canInsert
                            text: qsTr("Choose image or motion loop…")
                            onClicked: {
                                mediaDialog.insertType = "background"
                                mediaDialog.active = true
                            }
                        }

                        SectionLabel { text: qsTr("SLIDE TRANSITION") }
                        Flow {
                            width: parent.width
                            spacing: 6
                            Repeater {
                                model: [{ v: "theme", l: qsTr("Live panel's choice"), tip: qsTr("Use the transition chosen in the Live panel") }, { v: "cut", l: qsTr("Cut"), tip: qsTr("Change slides at once") }, { v: "fade", l: qsTr("Fade"), tip: qsTr("Fade from one slide to the next") }]
                                delegate: Choice {
                                    required property var modelData
                                    objectName: "editorTransition-" + modelData.v
                                    tip: modelData.tip
                                    text: modelData.l
                                    chosen: root.ready && root.editor.transition === modelData.v
                                    onClicked: root.editor.setTransition(modelData.v)
                                }
                            }
                        }

                        // Private notes: on the stage display and the Live
                        // panel, never on the screen or the stream.
                        SectionLabel { text: qsTr("NOTES (PRIVATE)") }
                        LText {
                            width: parent.width
                            text: qsTr("This slide")
                            font.pixelSize: 11
                            color: Theme.textMuted
                        }
                        Rectangle {
                            width: parent.width
                            height: 64
                            radius: 6
                            color: Theme.window
                            border.color: slideNotes.activeFocus ? Theme.next : Theme.border
                            TextEdit {
                                id: slideNotes
                                objectName: "editorSlideNotes"
                                anchors.fill: parent
                                anchors.margins: 8
                                text: root.ready ? root.editor.slideNotes : ""
                                color: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                wrapMode: TextEdit.Wrap
                                selectByMouse: true
                                onTextChanged: if (root.ready && activeFocus) root.editor.slideNotes = text
                            }
                        }
                        LText {
                            visible: root.controller.canEditItemNotes
                            width: parent.width
                            text: qsTr("This item in the plan")
                            font.pixelSize: 11
                            color: Theme.textMuted
                        }
                        Rectangle {
                            visible: root.controller.canEditItemNotes
                            width: parent.width
                            height: 64
                            radius: 6
                            color: Theme.window
                            border.color: itemNotes.activeFocus ? Theme.next : Theme.border
                            TextEdit {
                                id: itemNotes
                                objectName: "editorItemNotes"
                                anchors.fill: parent
                                anchors.margins: 8
                                text: root.controller.itemNotes
                                color: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 12
                                wrapMode: TextEdit.Wrap
                                selectByMouse: true
                                // Kept when the box is left (the plan reloads when notes are saved).
                                onActiveFocusChanged: if (!activeFocus) root.controller.setSelectedItemNotes(text)
                            }
                        }
                    }
                }
            }
        }
    }

    // Pictures and videos for Insert and Background.
    Loader {
        id: mediaDialog
        property string insertType
        active: false
        sourceComponent: FileDialog {
            title: mediaDialog.insertType === "video" ? qsTr("Choose a video")
                 : mediaDialog.insertType === "image" ? qsTr("Choose a picture") : qsTr("Choose a picture or motion loop")
            nameFilters: mediaDialog.insertType === "image" ? [qsTr("Pictures (*.png *.jpg *.jpeg *.webp *.bmp *.gif)")]
                       : mediaDialog.insertType === "video" ? [qsTr("Videos (*.mp4 *.mov *.webm *.mkv *.m4v)")]
                       : [qsTr("Pictures and videos (*.png *.jpg *.jpeg *.webp *.mp4 *.mov *.webm *.mkv)")]
            Component.onCompleted: open()
            onAccepted: {
                if (mediaDialog.insertType === "background")
                    root.editor.setBackground(selectedFile)
                else
                    root.editor.addElement(mediaDialog.insertType, selectedFile)
                mediaDialog.active = false
            }
            onRejected: mediaDialog.active = false
        }
    }
}
