import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts

// Props (batch 14): lower thirds, centre texts (a topic and its text in a
// box across the screen), corner pictures and corner countdowns that stay
// up while the slides change. One of each kind can be up together; Clear
// Props (F3) takes them down.
//
// Each prop's row: Show / Hide (a click on the row does the same), Edit (its
// words, place, size, timer, logo or picture, colours and see-through, in
// that order; changes show at once if it is up) and Remove. Under the list,
// "+ New prop": one form at a time (a tab per kind), each in the same order:
// words, then picture, timer or logo, then place, then size, then Add.
GlassPopup {
    id: root

    required property QtObject props
    // The media library (pictures for corner pictures and countdowns); may be null.
    property QtObject media: null
    signal closeRequested()
    growFrom: Item.TopRight

    // The props whose Edit panels are open (their ids).
    property var openEdits: []
    // The new prop's form shown: "lowerThird", "centre", "bug" or "countdown".
    property string newKind: "lowerThird"
    // The lower third being added: its size, side and logo (a file URL or "").
    property string lowerSize: "m"
    property string lowerSide: "left"
    property string lowerLogo: ""
    // The centre text being added.
    property string centrePlace: "bottom"
    property string centreSize: "m"
    // The corner picture being added (a library path or a file URL; "" none yet).
    property string bugPicture: ""
    property string bugCorner: "topRight"
    property string bugSize: "m"
    // The corner countdown being added.
    property string countdownCorner: "topRight"
    property string countdownSize: "m"
    property string countdownTimer: ""
    property string countdownPicture: "" // a file:// URL or a path; "" none

    // The Timers popover's "Show in a corner…": the Corner countdown form,
    // with that timer chosen, scrolled into view.
    function newCountdownWith(timerId) {
        newKind = "countdown"
        countdownTimer = timerId
        Qt.callLater(() => flick.contentY = Math.max(0, Math.min(newProp.y, flick.contentHeight - flick.height)))
    }

    // A prop row's menu: its buttons, and Remove in two clicks.
    function openPropMenu(row, x, y, keyboard) {
        const index = row.index
        const id = row.propId
        rowMenu.popup(row, x, y, keyboard, [
            { name: "propMenuShow", text: row.shown ? qsTr("Hide") : qsTr("Show"),
              run: () => row.shown ? root.props.hide(index) : root.props.show(index) },
            { name: "propMenuEdit", text: qsTr("Edit"),
              run: () => root.openEdits = root.openEdits.indexOf(id) >= 0 ? root.openEdits.filter(i => i !== id)
                                                                         : root.openEdits.concat([id]) },
            { name: "propMenuRemove", text: qsTr("Remove"), danger: true, confirm: true,
              run: () => root.props.remove(index) }
        ])
    }
    ContextMenu {
        id: rowMenu
        objectName: "propMenu"
    }

    property var pictures: []
    function refreshPictures() {
        const list = []
        if (root.media) {
            for (let i = 0; i < root.media.count; ++i) {
                const row = root.media.get(i)
                if (row.kind === "image")
                    list.push({ title: row.title, path: row.path, thumbnail: row.thumbnail || "" })
            }
        }
        pictures = list
    }
    Component.onCompleted: refreshPictures()
    // A countdown to a date (New Year) suits a corner countdown best: the
    // newest one is chosen first.
    function defaultTimer() {
        const timers = root.props.timerChoices
        if (timers.length === 0)
            return ""
        for (let i = timers.length - 1; i >= 0; --i)
            if (timers[i].mode === "countdownToDateTime")
                return timers[i].id
        return timers[0].id
    }
    readonly property string chosenTimer: countdownTimer !== "" && props.timerChoices.some(t => t.id === countdownTimer)
                                          ? countdownTimer : defaultTimer()

    // A picture from a file: the dialog calls back with its file URL.
    property string pictureTitle: ""
    property var pictureChosen: null
    function choosePicture(title, done) {
        // Nobody can use a file window without a screen (tests, CI).
        if (Qt.platform.pluginName === "offscreen")
            return
        pictureTitle = title
        pictureChosen = done
        pictureDialog.active = true
    }

    width: Theme.popoverNarrow
    height: Math.min(column.implicitHeight + 24, 640, roomBelow)

    component Small: LButton {
        size: "small"
    }

    // A labelled line of choices, wrapping within the popover.
    component Choices: RowLayout {
        property alias label: choicesLabel.text
        default property alias choices: choicesFlow.data
        Layout.fillWidth: true
        spacing: 8
        LText {
            id: choicesLabel
            Layout.preferredWidth: 84
            Layout.alignment: Qt.AlignTop
            Layout.topMargin: 6
            font.pixelSize: Theme.fontCaption
            color: Theme.textMuted
        }
        Flow {
            id: choicesFlow
            // Its width comes from the popover only, never from what is in
            // it (a line in it is as wide as the Flow: without this the two
            // could keep resizing each other, as on Windows CI).
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            spacing: 4
        }
    }

    // S, M or L.
    component SizeChoice: Choices {
        id: sizeChoice
        property string current
        property string namePrefix
        signal picked(string size)
        label: qsTr("Size")
        Repeater {
            model: [{ k: "s", t: qsTr("S"), name: qsTr("Small") }, { k: "m", t: qsTr("M"), name: qsTr("Medium") },
                    { k: "l", t: qsTr("L"), name: qsTr("Large") }]
            delegate: Small {
                required property var modelData
                objectName: sizeChoice.namePrefix + modelData.k
                tip: modelData.name
                text: modelData.t
                variant: sizeChoice.current === modelData.k ? "primary" : "default"
                onClicked: sizeChoice.picked(modelData.k)
            }
        }
    }

    // One of the four corners.
    component CornerChoice: Choices {
        id: cornerChoice
        property string current
        property string namePrefix
        signal picked(string corner)
        label: qsTr("Corner")
        Repeater {
            model: [
                { k: "topLeft", t: "↖", name: qsTr("Top left") },
                { k: "topRight", t: "↗", name: qsTr("Top right") },
                { k: "bottomLeft", t: "↙", name: qsTr("Bottom left") },
                { k: "bottomRight", t: "↘", name: qsTr("Bottom right") }
            ]
            delegate: Small {
                required property var modelData
                objectName: cornerChoice.namePrefix + modelData.k
                tip: modelData.name
                text: modelData.t
                Accessible.name: modelData.name
                variant: cornerChoice.current === modelData.k ? "primary" : "default"
                onClicked: cornerChoice.picked(modelData.k)
            }
        }
    }

    // Top, Middle or Bottom (a centre text).
    component PlaceChoice: Choices {
        id: placeChoice
        property string current
        property string namePrefix
        signal picked(string place)
        label: qsTr("Place")
        Repeater {
            model: [{ k: "top", t: qsTr("Top"), tip: qsTr("Near the top of the screen") },
                    { k: "middle", t: qsTr("Middle"), tip: qsTr("In the middle of the screen") },
                    { k: "bottom", t: qsTr("Bottom"), tip: qsTr("Near the bottom of the screen") }]
            delegate: Small {
                required property var modelData
                objectName: placeChoice.namePrefix + modelData.k
                tip: modelData.tip
                text: modelData.t
                variant: placeChoice.current === modelData.k ? "primary" : "default"
                onClicked: placeChoice.picked(modelData.k)
            }
        }
    }

    // Left or Right (a lower third).
    component SideChoice: Choices {
        id: sideChoice
        property string current
        property string namePrefix
        signal picked(string side)
        label: qsTr("Side")
        Repeater {
            model: [{ k: "left", t: qsTr("Left"), tip: qsTr("On the left of the screen") },
                    { k: "right", t: qsTr("Right"), tip: qsTr("On the right of the screen") }]
            delegate: Small {
                required property var modelData
                objectName: sideChoice.namePrefix + modelData.k
                tip: modelData.tip
                text: modelData.t
                variant: sideChoice.current === modelData.k ? "primary" : "default"
                onClicked: sideChoice.picked(modelData.k)
            }
        }
    }

    // A timer for a corner countdown (made in Timers).
    component TimerChoice: Choices {
        id: timerChoice
        property string current
        property string namePrefix
        signal picked(string timerId)
        label: qsTr("Timer")
        LText {
            visible: root.props.timerChoices.length === 0
            width: parent.width
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            topPadding: 6
            text: qsTr("No timers yet. Add one in Timers (for example Until a date: New Year).")
            font.pixelSize: Theme.fontCaption
            color: Theme.textMuted
        }
        Repeater {
            model: root.props.timerChoices
            delegate: Small {
                required property var modelData
                required property int index
                objectName: timerChoice.namePrefix + index
                text: modelData.name
                variant: timerChoice.current === modelData.id ? "primary" : "default"
                onClicked: timerChoice.picked(modelData.id)
            }
        }
    }

    // A picture: the media library's pictures as small thumbnails, or one
    // from a file; "No picture" where it is optional. Names: <prefix>NoPicture,
    // <prefix>Picture-<n>, <prefix>PictureFile, <prefix>PictureName.
    component PictureChoice: Choices {
        id: pictureChoice
        property string current      // a library path or a file URL; "" none
        property string currentName  // shown when the current picture is not one of the library's
        property bool optional: true
        property string namePrefix
        property string dialogTitle
        signal picked(string picture)
        label: qsTr("Picture")
        Small {
            objectName: pictureChoice.namePrefix + "NoPicture"
            tip: qsTr("Show no picture")
            visible: pictureChoice.optional
            text: qsTr("No picture")
            variant: pictureChoice.current === "" && pictureChoice.currentName === "" ? "primary" : "default"
            onClicked: pictureChoice.picked("")
        }
        Repeater {
            model: root.pictures
            delegate: Rectangle {
                id: thumb
                required property var modelData
                required property int index
                objectName: pictureChoice.namePrefix + "Picture-" + index
                readonly property bool chosen: pictureChoice.current === modelData.path
                width: 56
                height: 28
                radius: 4
                color: Theme.sunken
                border.width: chosen ? 2 : 1
                border.color: chosen ? Theme.accent : Theme.border
                Accessible.role: Accessible.Button
                Accessible.name: modelData.title
                Loader {
                    anchors.fill: parent
                    active: thumbArea.containsMouse
                    sourceComponent: LToolTip { text: thumb.modelData.title }
                }
                Image {
                    anchors.fill: parent
                    anchors.margins: thumb.border.width
                    source: String(thumb.modelData.thumbnail) !== "" ? thumb.modelData.thumbnail
                                                              : (thumb.modelData.path ? root.props.fileUrl(thumb.modelData.path) : "")
                    sourceSize: Qt.size(112, 56)
                    fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    clip: true
                }
                MouseArea {
                    id: thumbArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: pictureChoice.picked(thumb.modelData.path)
                }
            }
        }
        Small {
            objectName: pictureChoice.namePrefix + "PictureFile"
            tip: qsTr("Use a picture from this computer")
            // A picture not in the media library.
            readonly property bool fromFile: pictureChoice.current.startsWith("file:")
            text: fromFile ? decodeURIComponent(pictureChoice.current.split("/").pop()) : qsTr("From a file…")
            variant: fromFile ? "primary" : "default"
            onClicked: root.choosePicture(pictureChoice.dialogTitle, url => pictureChoice.picked(url))
        }
        LText {
            objectName: pictureChoice.namePrefix + "PictureName"
            width: parent.width
            visible: text !== ""
            text: {
                for (const p of root.pictures)
                    if (p.path === pictureChoice.current)
                        return p.title
                return pictureChoice.current.startsWith("file:") ? "" : pictureChoice.currentName
            }
            font.pixelSize: Theme.fontCaption
            color: Theme.textMuted
        }
    }

    // A box to type words in, labelled.
    component Words: Choices {
        id: words
        property alias text: wordsField.text
        property alias placeholder: wordsField.placeholder
        property alias fieldName: wordsField.objectName
        property alias inputName: wordsField.inputName
        signal accepted()
        signal editingFinished()
        function focusInput() { wordsField.focusInput() }
        SearchField {
            id: wordsField
            width: parent.width
            onAccepted: words.accepted()
            onEditingFinished: words.editingFinished()
        }
    }

    Flickable {
        id: flick
        anchors.fill: parent
        anchors.margins: Theme.popoverPadding
        contentWidth: width // never wider than the popover (long names were cut off)
        contentHeight: column.implicitHeight
        clip: true
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: column
            width: flick.width
            spacing: 8

            PopoverHeader {
                title: qsTr("PROPS")
                onCloseRequested: root.closeRequested()
                Small {
                    objectName: "propArrange"
                    tip: qsTr("Drag the props where you want them on the screen")
                    enabled: root.props.props.count > 0
                    text: qsTr("Move & resize")
                    onClicked: {
                        root.props.arranging = true
                        root.closeRequested()
                    }
                }
                Small {
                    objectName: "propFullScreen"
                    tip: qsTr("Show the centre text and lower third across the whole screen")
                    enabled: root.props.canFullScreen
                    text: root.props.fullScreenShown ? qsTr("Back to props") : qsTr("Full screen")
                    variant: root.props.fullScreenShown ? "primary" : "default"
                    Accessible.name: root.props.canFullScreen ? text
                                     : qsTr("Full screen needs a centre text and a lower third")
                    onClicked: root.props.toggleFullScreen()
                }
            }
            LText {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                text: root.props.props.count === 0
                      ? qsTr("No props yet. Make one under + New prop below: it stays on the screen over the slides until you hide it.")
                      : qsTr("Stay on the screen over the slides. Show or hide each one; Edit changes it, even while it shows. Full screen shows a centre text (the sermon) and a lower third (the minister) together across the screen.")
                font.pixelSize: Theme.fontCaption
                color: Theme.textMuted
            }

            Repeater {
                model: root.props.props
                delegate: Rectangle {
                    id: row
                    required property int index
                    required property string name
                    required property string kind
                    required property string summary
                    required property bool shown
                    required property string textColour
                    required property string titleColour
                    required property string boxColour
                    required property string accentColour
                    required property int boxOpacity
                    required property string size
                    required property string side
                    required property string logo
                    required property string timerId
                    required property string line1
                    required property string line2
                    required property string heading
                    required property string text
                    required property string corner
                    required property string place
                    required property string picture
                    required property string propId
                    required property int scale
                    required property bool stayPut
                    required property bool custom
                    // Its Edit panel, opened from the row's Edit button (kept
                    // by the prop's id: renaming one can move it in the list).
                    readonly property bool editing: root.openEdits.indexOf(propId) >= 0
                    objectName: "propRow-" + index
                    Layout.fillWidth: true
                    implicitHeight: 52 + (editing ? editColumn.implicitHeight + 12 : 0)
                    radius: 8
                    color: shown ? Theme.selected : rowMouse.containsMouse ? Theme.raised : "transparent"
                    border.color: shown ? Theme.accent : editing ? Theme.border : "transparent"

                    // A click on the row shows or hides it, as Show / Hide does.
                    MouseArea {
                        id: rowMouse
                        width: parent.width
                        height: 52
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.props.toggle(row.index)
                    }
                    RowLayout {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        height: 52
                        anchors.leftMargin: 10
                        anchors.rightMargin: 6
                        spacing: 6
                        ColumnLayout {
                            Layout.preferredWidth: 64
                            Layout.maximumWidth: 64
                            spacing: 1
                            SectionLabel {
                                Layout.fillWidth: true
                                text: row.kind === "bug" ? qsTr("CORNER PICTURE")
                                      : row.kind === "countdown" ? qsTr("CORNER COUNTDOWN")
                                      : row.kind === "centre" ? qsTr("CENTRE TEXT") : qsTr("LOWER THIRD")
                                font.pixelSize: 9
                                font.letterSpacing: 0.4
                                wrapMode: Text.WordWrap
                                maximumLineCount: 2
                            }
                            LText {
                                visible: row.shown
                                text: qsTr("ON AIR")
                                font.pixelSize: 10
                                font.weight: Font.Bold
                                color: Theme.accentText
                            }
                        }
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
                                visible: text !== ""
                                text: row.summary
                                font.pixelSize: Theme.fontCaption
                                color: Theme.textMuted
                            }
                        }
                        Small {
                            objectName: "propShow-" + row.index
                            tip: row.shown ? qsTr("Take this prop off the screen") : qsTr("Put this prop on the screen")
                            text: row.shown ? qsTr("Hide") : qsTr("Show")
                            // (Plain: ON AIR and the row's border say it is up.)
                            onClicked: row.shown ? root.props.hide(row.index) : root.props.show(row.index)
                        }
                        Small {
                            // (Named for its first job, the colours; it now edits everything.)
                            objectName: "propColours-" + row.index
                            tip: qsTr("Change this prop")
                            text: qsTr("Edit")
                            variant: row.editing ? "primary" : "default"
                            onClicked: root.openEdits = row.editing ? root.openEdits.filter(id => id !== row.propId)
                                                                    : root.openEdits.concat([row.propId])
                        }
                        RemoveButton {
                            objectName: "propRemove-" + row.index
                            tip: qsTr("Delete this prop")
                            onConfirmed: root.props.remove(row.index)
                        }
                    }

                    // Edit: words, place, size, then timer / logo / picture,
                    // then colours and see-through. Shown at once if it is up.
                    ColumnLayout {
                        id: editColumn
                        visible: row.editing
                        x: 10
                        y: 52
                        width: parent.width - 20
                        spacing: 6

                        // Its words (saved on Enter or on leaving the box).
                        Words {
                            id: editFirst
                            visible: row.kind !== "bug"
                            label: row.kind === "lowerThird" ? qsTr("Name") : row.kind === "centre" ? qsTr("Topic") : qsTr("Heading")
                            fieldName: "propText-" + row.index + "-" + (row.kind === "lowerThird" ? "line1" : "heading")
                            inputName: fieldName + "Text"
                            readonly property string key: row.kind === "lowerThird" ? "line1" : "heading"
                            text: row.kind === "lowerThird" ? row.line1 : row.heading
                            function save() {
                                if (!root.props.setText(row.index, key, text))
                                    text = Qt.binding(() => row.kind === "lowerThird" ? row.line1 : row.heading)
                            }
                            onAccepted: save()
                            onEditingFinished: save()
                        }
                        Words {
                            visible: row.kind === "lowerThird" || row.kind === "centre"
                            label: row.kind === "lowerThird" ? qsTr("Title") : qsTr("Text")
                            fieldName: "propText-" + row.index + "-" + (row.kind === "lowerThird" ? "line2" : "text")
                            inputName: fieldName + "Text"
                            readonly property string key: row.kind === "lowerThird" ? "line2" : "text"
                            text: row.kind === "lowerThird" ? row.line2 : row.text
                            function save() {
                                if (!root.props.setText(row.index, key, text))
                                    text = Qt.binding(() => row.kind === "lowerThird" ? row.line2 : row.text)
                            }
                            onAccepted: save()
                            onEditingFinished: save()
                        }
                        // Where it sits.
                        SideChoice {
                            visible: row.kind === "lowerThird"
                            namePrefix: "propSide-" + row.index + "-"
                            current: row.side
                            onPicked: side => root.props.setSide(row.index, side)
                        }
                        CornerChoice {
                            visible: row.kind === "bug" || row.kind === "countdown"
                            namePrefix: "propPlace-" + row.index + "-"
                            current: row.corner
                            onPicked: corner => root.props.setCorner(row.index, corner)
                        }
                        PlaceChoice {
                            visible: row.kind === "centre"
                            namePrefix: "propPlace-" + row.index + "-"
                            current: row.place
                            onPicked: place => root.props.setPlace(row.index, place)
                        }
                        SizeChoice {
                            namePrefix: "propSize-" + row.index + "-"
                            current: row.custom || row.scale !== 100 ? "" : row.size
                            onPicked: size => root.props.setSize(row.index, size)
                        }
                        // Finer than S/M/L: 50 to 200%, in steps of 10.
                        Choices {
                            label: qsTr("Size %")
                            Item {
                                width: parent.width
                                height: 28
                                Rectangle {
                                    id: scaleTrack
                                    objectName: "propScale-" + row.index
                                    anchors.left: parent.left
                                    anchors.right: scaleLabel.left
                                    anchors.rightMargin: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    height: 6
                                    radius: 3
                                    color: Theme.sunken
                                    border.color: Theme.border
                                    readonly property int shown: scaleMouse.pressed ? scaleMouse.value : row.scale
                                    Accessible.role: Accessible.Slider
                                    Accessible.name: qsTr("Size")
                                    Rectangle {
                                        width: 22
                                        height: 22
                                        radius: 11
                                        anchors.verticalCenter: parent.verticalCenter
                                        x: (scaleTrack.width - width) * (scaleTrack.shown - 50) / 150
                                        color: Theme.accent
                                        border.color: Theme.window
                                        border.width: 2
                                    }
                                    MouseArea {
                                        id: scaleMouse
                                        anchors.fill: parent
                                        anchors.margins: -11
                                        preventStealing: true
                                        property int value: 100
                                        function at(mx) {
                                            // This area reaches 11 px past the track on each side, and the
                                            // thumb's middle moves from 11 px in to 11 px short of the end.
                                            const share = Math.max(0, Math.min(1, (mx - 22) / Math.max(1, width - 44)))
                                            return 50 + Math.round(share * 15) * 10
                                        }
                                        onPressed: mouse => value = at(mouse.x)
                                        onPositionChanged: mouse => value = at(mouse.x)
                                        onReleased: root.props.setScale(row.index, value)
                                    }
                                }
                                LText {
                                    id: scaleLabel
                                    objectName: "propScaleValue-" + row.index
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 40
                                    horizontalAlignment: Text.AlignRight
                                    font.pixelSize: Theme.fontCaption
                                    text: scaleTrack.shown + "%"
                                }
                            }
                        }
                        // Never move aside: it never shrinks or steps aside from the words.
                        Choices {
                            label: qsTr("Words")
                            Small {
                                objectName: "propStayPut-" + row.index
                                tip: qsTr("Keep it in place even when it covers the words")
                                text: qsTr("Never move aside")
                                variant: row.stayPut ? "primary" : "default"
                                Accessible.name: qsTr("Never move aside from the words")
                                onClicked: root.props.setStayPut(row.index, !row.stayPut)
                            }
                            Small {
                                objectName: "propCustomReset-" + row.index
                                tip: qsTr("Back to its preset place")
                                visible: row.custom
                                text: qsTr("Preset place")
                                Accessible.name: qsTr("Back to its preset place")
                                onClicked: root.props.clearLayout(row.index)
                            }
                        }
                        // A corner countdown: its timer (also to give it a new one).
                        TimerChoice {
                            visible: row.kind === "countdown"
                            namePrefix: "propTimer-" + row.index + "-"
                            current: row.timerId
                            onPicked: timerId => root.props.setCountdownTimer(row.index, timerId)
                        }
                        // A lower third: a logo beside the words.
                        Choices {
                            visible: row.kind === "lowerThird"
                            label: qsTr("Logo")
                            Small {
                                objectName: "propLogo-" + row.index
                                text: row.logo === "" ? qsTr("Choose logo…") : row.logo
                                variant: row.logo === "" ? "default" : "primary"
                                onClicked: root.choosePicture(qsTr("Choose a logo for the lower third"),
                                                              url => root.props.setLogo(row.index, url))
                            }
                            Small {
                                objectName: "propLogoNone-" + row.index
                                tip: qsTr("Show no logo")
                                visible: row.logo !== ""
                                text: qsTr("No logo")
                                variant: "ghost"
                                onClicked: root.props.setLogo(row.index, "")
                            }
                        }
                        // A corner picture's or countdown's picture.
                        PictureChoice {
                            visible: row.kind === "bug" || row.kind === "countdown"
                            namePrefix: "propPicture-" + row.index + "-"
                            optional: row.kind === "countdown"
                            current: ""
                            currentName: row.picture
                            dialogTitle: row.kind === "bug" ? qsTr("Choose a corner picture") : qsTr("Choose a picture for the countdown")
                            onPicked: picture => root.props.setPicture(row.index, picture)
                        }
                        // Colours: text, title and box; a corner picture has
                        // only a plate behind it (none by default).
                        Repeater {
                            model: row.kind === "bug"
                                   ? [{ key: "boxColour", label: qsTr("Plate colour") }]
                                   : row.kind === "countdown"
                                   ? [{ key: "titleColour", label: qsTr("Heading colour") },
                                      { key: "textColour", label: qsTr("Time colour") },
                                      { key: "boxColour", label: qsTr("Box colour") }]
                                   : row.kind === "centre"
                                   ? [{ key: "titleColour", label: qsTr("Topic colour") },
                                      { key: "textColour", label: qsTr("Text colour") },
                                      { key: "boxColour", label: qsTr("Box colour") }]
                                   : [{ key: "textColour", label: qsTr("Name colour") },
                                      { key: "titleColour", label: qsTr("Title colour") },
                                      { key: "boxColour", label: qsTr("Box colour") }]
                            delegate: Choices {
                                required property var modelData
                                label: modelData.label
                                ColourSwatches {
                                    name: "propColour-" + row.index + "-" + modelData.key
                                    current: row[modelData.key]
                                    onPicked: colour => root.props.setColour(row.index, modelData.key, colour)
                                }
                                Small {
                                    objectName: "propColourReset-" + row.index + "-" + modelData.key
                                    tip: qsTr("Use the usual colour")
                                    visible: row[modelData.key] !== ""
                                    text: qsTr("Default")
                                    variant: "ghost"
                                    onClicked: root.props.setColour(row.index, modelData.key, "")
                                }
                            }
                        }
                        // How solid the box is: see-through over a picture or video.
                        Choices {
                            visible: row.kind !== "bug" || row.boxColour !== ""
                            label: qsTr("See-through")
                            Repeater {
                                model: [100, 75, 50, 25]
                                delegate: Small {
                                    required property int modelData
                                    objectName: "propBoxOpacity-" + row.index + "-" + modelData
                                    tip: qsTr("How solid the box is")
                                    text: modelData === 100 ? qsTr("Solid") : modelData + "%"
                                    variant: row.boxOpacity === modelData ? "primary" : "default"
                                    onClicked: root.props.setBoxOpacity(row.index, modelData)
                                }
                            }
                        }
                    }
                    ContextArea {
                        z: 5
                        onRequested: (x, y, keyboard) => root.openPropMenu(row, x, y, keyboard)
                    }
                }
            }

            // + New prop: one kind at a time.
            SectionLabel {
                id: newProp
                Layout.topMargin: 8
                text: qsTr("+ NEW PROP")
            }
            RowLayout {
                id: tabs
                objectName: "newPropTabs"
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: [
                        { k: "lowerThird", t: qsTr("Lower third") },
                        { k: "centre", t: qsTr("Centre text") },
                        { k: "bug", t: qsTr("Corner picture") },
                        { k: "countdown", t: qsTr("Corner countdown") }
                    ]
                    delegate: Rectangle {
                        id: tab
                        required property var modelData
                        readonly property bool chosen: root.newKind === modelData.k
                        objectName: "newPropTab-" + modelData.k
                        Layout.fillWidth: true
                        Layout.preferredWidth: 1 // four equal tabs
                        implicitHeight: 36
                        radius: 6
                        color: chosen ? Theme.accent : tabMouse.containsMouse ? Theme.selected : Theme.raised
                        border.width: chosen ? 0 : 1
                        border.color: Theme.border
                        Accessible.role: Accessible.PageTab
                        Accessible.name: modelData.t
                        LText {
                            anchors.fill: parent
                            anchors.leftMargin: 4
                            anchors.rightMargin: 4
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                            wrapMode: Text.WordWrap
                            maximumLineCount: 2
                            text: tab.modelData.t
                            font.pixelSize: Theme.fontCaption
                            font.weight: tab.chosen ? Font.DemiBold : Font.Normal
                            color: tab.chosen ? Theme.textOnAccent : Theme.text
                            lineHeight: 0.9
                        }
                        MouseArea {
                            id: tabMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.newKind = tab.modelData.k
                        }
                    }
                }
            }
            LText {
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                text: root.newKind === "lowerThird" ? qsTr("A name and title across the bottom, e.g. for the speaker.")
                    : root.newKind === "centre" ? qsTr("A topic and some text in a box across the screen.")
                    : root.newKind === "bug" ? qsTr("A small picture or logo in a corner (not the full-screen Logo, F6).")
                    : qsTr("A heading and a live timer in a corner, e.g. Countdown to the New Year. Timers are made in Timers.")
                font.pixelSize: Theme.fontCaption
                color: Theme.textMuted
            }

            // A lower third: name, title, logo, side, size, Add.
            ColumnLayout {
                visible: root.newKind === "lowerThird"
                Layout.fillWidth: true
                spacing: 6
                Words {
                    id: line1
                    label: qsTr("Name")
                    fieldName: "propLine1"
                    inputName: "propLine1Text"
                    placeholder: qsTr("e.g. Pastor Ade Johnson")
                    onAccepted: line2.focusInput() // Enter: on to the title
                }
                Words {
                    id: line2
                    label: qsTr("Title")
                    fieldName: "propLine2"
                    inputName: "propLine2Text"
                    placeholder: qsTr("e.g. Lead pastor")
                    onAccepted: addLower.clicked()
                }
                Choices {
                    label: qsTr("Logo")
                    Small {
                        objectName: "lowerLogo"
                        text: root.lowerLogo === "" ? qsTr("Choose logo…") : decodeURIComponent(root.lowerLogo.split("/").pop())
                        variant: root.lowerLogo === "" ? "default" : "primary"
                        onClicked: root.choosePicture(qsTr("Choose a logo for the lower third"), url => root.lowerLogo = url)
                    }
                    Small {
                        objectName: "lowerLogoNone"
                        tip: qsTr("Show no logo")
                        visible: root.lowerLogo !== ""
                        text: qsTr("No logo")
                        variant: "ghost"
                        onClicked: root.lowerLogo = ""
                    }
                }
                SideChoice {
                    namePrefix: "lowerSide-"
                    current: root.lowerSide
                    onPicked: side => root.lowerSide = side
                }
                SizeChoice {
                    namePrefix: "lowerSize-"
                    current: root.lowerSize
                    onPicked: size => root.lowerSize = size
                }
                Small {
                    id: addLower
                    Layout.alignment: Qt.AlignRight
                    objectName: "propAddLowerThird"
                    text: qsTr("Add lower third")
                    variant: "primary"
                    onClicked: {
                        if (root.props.addLowerThird(line1.text, line2.text, root.lowerSize, root.lowerSide, root.lowerLogo)) {
                            line1.text = ""
                            line2.text = ""
                            root.lowerLogo = ""
                        }
                    }
                }
            }

            // A centre text: topic, text, place, size, Add.
            ColumnLayout {
                visible: root.newKind === "centre"
                Layout.fillWidth: true
                spacing: 6
                Words {
                    id: centreHeading
                    label: qsTr("Topic")
                    fieldName: "centreHeadingField"
                    inputName: "centreHeadingText"
                    placeholder: qsTr("e.g. Sermon: Walking in faith")
                    onAccepted: centreText.focusInput() // Enter: on to the text
                }
                Words {
                    id: centreText
                    label: qsTr("Text")
                    fieldName: "centreTextField"
                    inputName: "centreTextText"
                    placeholder: qsTr("e.g. Hebrews 11:1-6")
                    onAccepted: addCentre.clicked()
                }
                PlaceChoice {
                    namePrefix: "centrePlace-"
                    current: root.centrePlace
                    onPicked: place => root.centrePlace = place
                }
                SizeChoice {
                    namePrefix: "centreSize-"
                    current: root.centreSize
                    onPicked: size => root.centreSize = size
                }
                Small {
                    id: addCentre
                    Layout.alignment: Qt.AlignRight
                    objectName: "propAddCentre"
                    text: qsTr("Add centre text")
                    variant: "primary"
                    onClicked: {
                        if (root.props.addCentre(centreHeading.text, centreText.text, root.centrePlace, root.centreSize)) {
                            centreHeading.text = ""
                            centreText.text = ""
                        }
                    }
                }
            }

            // A corner picture: picture, corner, size, Add (nothing is added
            // until Add, so the corner and size can be chosen first).
            ColumnLayout {
                visible: root.newKind === "bug"
                Layout.fillWidth: true
                spacing: 6
                PictureChoice {
                    namePrefix: "bug"
                    optional: false
                    current: root.bugPicture
                    dialogTitle: qsTr("Choose a corner picture")
                    onPicked: picture => root.bugPicture = picture
                }
                CornerChoice {
                    namePrefix: "propCorner-"
                    current: root.bugCorner
                    onPicked: corner => root.bugCorner = corner
                }
                SizeChoice {
                    namePrefix: "bugSize-"
                    current: root.bugSize
                    onPicked: size => root.bugSize = size
                }
                Small {
                    Layout.alignment: Qt.AlignRight
                    objectName: "propAddBug"
                    text: qsTr("Add corner picture")
                    variant: "primary"
                    onClicked: {
                        if (root.props.addBug(root.props.fileUrl(root.bugPicture), root.bugCorner, root.bugSize)) {
                            root.bugPicture = ""
                        }
                    }
                }
            }

            // A corner countdown: heading, timer, picture, corner, size, Add.
            ColumnLayout {
                visible: root.newKind === "countdown"
                Layout.fillWidth: true
                spacing: 6
                Words {
                    id: countdownHeading
                    label: qsTr("Heading")
                    fieldName: "countdownHeadingField"
                    inputName: "countdownHeadingText"
                    placeholder: qsTr("e.g. Countdown to the New Year")
                }
                TimerChoice {
                    namePrefix: "countdownTimer-"
                    current: root.chosenTimer
                    onPicked: timerId => root.countdownTimer = timerId
                }
                PictureChoice {
                    namePrefix: "countdown"
                    current: root.countdownPicture
                    dialogTitle: qsTr("Choose a picture for the countdown")
                    onPicked: picture => root.countdownPicture = picture
                }
                CornerChoice {
                    namePrefix: "countdownCorner-"
                    current: root.countdownCorner
                    onPicked: corner => root.countdownCorner = corner
                }
                SizeChoice {
                    namePrefix: "countdownSize-"
                    current: root.countdownSize
                    onPicked: size => root.countdownSize = size
                }
                Small {
                    Layout.alignment: Qt.AlignRight
                    objectName: "propAddCountdown"
                    text: qsTr("Add corner countdown")
                    variant: "primary"
                    onClicked: {
                        if (root.props.addCountdown(countdownHeading.text, root.countdownPicture, root.chosenTimer,
                                                    root.countdownCorner, root.countdownSize)) {
                            countdownHeading.text = ""
                            root.countdownPicture = ""
                        }
                    }
                }
            }
            LText {
                objectName: "propsProblem"
                Layout.fillWidth: true
                visible: root.props.message !== ""
                text: root.props.message
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                color: Theme.warnText
                font.pixelSize: Theme.fontCaption
            }
        }
    }

    Loader {
        id: pictureDialog
        active: false
        sourceComponent: FileDialog {
            title: root.pictureTitle
            nameFilters: [qsTr("Pictures (*.png *.svg *.jpg *.jpeg *.webp *.gif)")]
            Component.onCompleted: open()
            onAccepted: {
                const done = root.pictureChosen
                const file = String(selectedFile)
                pictureDialog.active = false
                if (done)
                    done(file)
            }
            onRejected: pictureDialog.active = false
        }
    }
}
