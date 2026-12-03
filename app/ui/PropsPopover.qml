import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts

// Props (batch 14): lower thirds, logos ("bugs"), corner countdowns and
// centre texts (a topic and its text in a box across the middle) that
// stay up while the slides change. Click one to put it up or take it down;
// one of each kind can be up together. Clear Props (F3) takes them down.
GlassPopup {
    id: root

    required property QtObject props
    // The media library (pictures for a corner countdown); may be null.
    property QtObject media: null
    signal closeRequested()
    growFrom: Item.TopRight

    property string bugCorner: "topRight"
    // The lower third being added: its size, side and logo (a file URL or "").
    property string lowerSize: "m"
    property string lowerSide: "left"
    property string lowerLogo: ""
    // The row whose lower third gets a logo from the file dialog (-1: the one being added).
    property int logoRow: -1
    // The corner countdown being added.
    property string countdownCorner: "topRight"
    property string countdownSize: "m"
    property string countdownTimer: ""
    property string countdownPicture: "" // a file:// URL or a path; "" none
    // The centre text being added.
    property string centrePlace: "bottom"
    property string centreSize: "m"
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

    width: 420
    height: Math.min(column.implicitHeight + 24, 640, roomBelow)

    component Small: LButton {
        implicitHeight: 28
        radius: 6
        fontSize: 11
    }

    Flickable {
        id: flick
        anchors.fill: parent
        anchors.margins: 12
        contentWidth: width // never wider than the popover (long names were cut off)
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
                    text: qsTr("PROPS")
                }
                Small {
                    text: "✕"
                    variant: "ghost"
                    onClicked: root.closeRequested()
                }
            }
            LText {
                visible: root.props.props.count === 0
                // Wraps within the popover (unwrapped, its width made every
                // row wider than the popover, cutting off the Add buttons).
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                text: qsTr("No props yet. Add a lower third, a centre text, a corner picture or a corner countdown below.")
                font.pixelSize: 11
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
                    // The colour choices, opened from the row's Colours button.
                    property bool colouring: false
                    objectName: "propRow-" + index
                    Layout.fillWidth: true
                    implicitHeight: 48 + (colouring ? colourColumn.implicitHeight + 8 : 0)
                    radius: 8
                    color: shown ? Theme.selected : rowMouse.containsMouse ? Theme.raised : "transparent"
                    border.color: shown ? Theme.live : "transparent"

                    MouseArea {
                        id: rowMouse
                        width: parent.width
                        height: 48
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.props.toggle(row.index)
                    }
                    RowLayout {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        height: 48
                        anchors.leftMargin: 12
                        anchors.rightMargin: 8
                        spacing: 8
                        SectionLabel {
                            Layout.preferredWidth: 44
                            text: row.kind === "bug" ? qsTr("CORNER") : row.kind === "countdown" ? qsTr("COUNT")
                                  : row.kind === "centre" ? qsTr("CENTRE") : qsTr("LOWER")
                            font.pixelSize: 10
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
                                font.pixelSize: 11
                                color: Theme.textMuted
                            }
                        }
                        LText {
                            visible: row.shown
                            text: qsTr("ON AIR")
                            font.pixelSize: 10
                            font.weight: Font.Bold
                            color: Theme.liveText
                        }
                        Small {
                            objectName: "propColours-" + row.index
                            text: qsTr("Colours")
                            variant: row.colouring ? "primary" : "default"
                            onClicked: row.colouring = !row.colouring
                        }
                        RemoveButton {
                            objectName: "propRemove-" + row.index
                            onConfirmed: root.props.remove(row.index)
                        }
                    }
                    // Text, title, box and accent (the bar) colours; a corner
                    // picture has only a box behind it. Shown at once if up.
                    ColumnLayout {
                        id: colourColumn
                        visible: row.colouring
                        x: 12
                        y: 48
                        width: parent.width - 24
                        spacing: 6
                        Repeater {
                            model: row.kind === "bug"
                                   ? [{ key: "boxColour", label: qsTr("Box") }]
                                   : row.kind === "countdown"
                                   ? [{ key: "titleColour", label: qsTr("Heading") },
                                      { key: "textColour", label: qsTr("Time") },
                                      { key: "boxColour", label: qsTr("Box") }]
                                   : row.kind === "centre"
                                   ? [{ key: "titleColour", label: qsTr("Topic") },
                                      { key: "textColour", label: qsTr("Text") },
                                      { key: "boxColour", label: qsTr("Box") }]
                                   : [{ key: "textColour", label: qsTr("Name") },
                                      { key: "titleColour", label: qsTr("Title") },
                                      { key: "boxColour", label: qsTr("Box") }]
                            delegate: RowLayout {
                                required property var modelData
                                spacing: 8
                                LText {
                                    Layout.preferredWidth: 44
                                    text: modelData.label
                                    font.pixelSize: 11
                                    color: Theme.textMuted
                                }
                                ColourSwatches {
                                    name: "propColour-" + row.index + "-" + modelData.key
                                    current: row[modelData.key]
                                    onPicked: colour => root.props.setColour(row.index, modelData.key, colour)
                                }
                                Small {
                                    objectName: "propColourReset-" + row.index + "-" + modelData.key
                                    visible: row[modelData.key] !== ""
                                    text: qsTr("Default")
                                    variant: "ghost"
                                    onClicked: root.props.setColour(row.index, modelData.key, "")
                                }
                            }
                        }
                        // Its size (S, M, L): a lower third, corner countdown or centre text.
                        RowLayout {
                            visible: row.kind !== "bug"
                            spacing: 4
                            LText {
                                Layout.preferredWidth: 44
                                text: qsTr("Size")
                                font.pixelSize: 11
                                color: Theme.textMuted
                            }
                            Repeater {
                                model: ["s", "m", "l"]
                                delegate: Small {
                                    required property string modelData
                                    objectName: "propSize-" + row.index + "-" + modelData
                                    text: modelData.toUpperCase()
                                    variant: row.size === modelData ? "primary" : "default"
                                    onClicked: root.props.setSize(row.index, modelData)
                                }
                            }
                        }
                        // A corner countdown: its timer (also to give it a new one).
                        Flow {
                            visible: row.kind === "countdown"
                            Layout.fillWidth: true
                            spacing: 4
                            LText {
                                width: 44
                                height: 28
                                verticalAlignment: Text.AlignVCenter
                                text: qsTr("Timer")
                                font.pixelSize: 11
                                color: Theme.textMuted
                            }
                            Repeater {
                                model: root.props.timerChoices
                                delegate: Small {
                                    required property var modelData
                                    required property int index
                                    objectName: "propTimer-" + row.index + "-" + index
                                    text: modelData.name
                                    variant: row.timerId === modelData.id ? "primary" : "default"
                                    onClicked: root.props.setCountdownTimer(row.index, modelData.id)
                                }
                            }
                        }
                        // A lower third: left or right, and a logo beside the words.
                        Flow {
                            visible: row.kind === "lowerThird"
                            Layout.fillWidth: true
                            spacing: 4
                            LText {
                                width: 44
                                height: 28
                                verticalAlignment: Text.AlignVCenter
                                text: qsTr("Side")
                                font.pixelSize: 11
                                color: Theme.textMuted
                            }
                            Repeater {
                                model: [{ k: "left", t: qsTr("Left") }, { k: "right", t: qsTr("Right") }]
                                delegate: Small {
                                    required property var modelData
                                    objectName: "propSide-" + row.index + "-" + modelData.k
                                    text: modelData.t
                                    variant: row.side === modelData.k ? "primary" : "default"
                                    onClicked: root.props.setSide(row.index, modelData.k)
                                }
                            }
                            Item { width: 8; height: 1 }
                            Small {
                                objectName: "propLogo-" + row.index
                                text: row.logo === "" ? qsTr("Logo…") : row.logo
                                variant: row.logo === "" ? "default" : "primary"
                                onClicked: { root.logoRow = row.index; logoDialog.active = true }
                            }
                            Small {
                                objectName: "propLogoNone-" + row.index
                                visible: row.logo !== ""
                                text: qsTr("No logo")
                                variant: "ghost"
                                onClicked: root.props.setLogo(row.index, "")
                            }
                        }
                        // How solid the box is: see-through over a picture or video.
                        RowLayout {
                            visible: row.kind !== "bug" || row.boxColour !== ""
                            spacing: 4
                            LText {
                                Layout.preferredWidth: 44
                                text: qsTr("See-through")
                                font.pixelSize: 11
                                color: Theme.textMuted
                                elide: Text.ElideRight
                            }
                            Repeater {
                                model: [100, 75, 50, 25]
                                delegate: Small {
                                    required property int modelData
                                    objectName: "propBoxOpacity-" + row.index + "-" + modelData
                                    text: modelData === 100 ? qsTr("Solid") : modelData + "%"
                                    variant: row.boxOpacity === modelData ? "primary" : "default"
                                    onClicked: root.props.setBoxOpacity(row.index, modelData)
                                }
                            }
                        }
                    }
                }
            }

            SectionLabel {
                Layout.topMargin: 6
                text: qsTr("ADD A LOWER THIRD")
            }
            SearchField {
                id: line1
                objectName: "propLine1"
                inputName: "propLine1Text"
                Layout.fillWidth: true
                placeholder: qsTr("Name, e.g. Pastor Ade Johnson")
                onAccepted: line2.focusInput() // Enter: on to the title
            }
            RowLayout {
                Layout.fillWidth: true
                SearchField {
                    id: line2
                    objectName: "propLine2"
                    inputName: "propLine2Text"
                    Layout.fillWidth: true
                    placeholder: qsTr("Title, e.g. Lead pastor")
                    onAccepted: addLower.clicked()
                }
                Small {
                    id: addLower
                    objectName: "propAddLowerThird"
                    text: qsTr("Add")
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
            // Its size, side and a logo beside the words.
            Flow {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: [{ k: "s", t: qsTr("S") }, { k: "m", t: qsTr("M") }, { k: "l", t: qsTr("L") }]
                    delegate: Small {
                        required property var modelData
                        objectName: "lowerSize-" + modelData.k
                        text: modelData.t
                        variant: root.lowerSize === modelData.k ? "primary" : "default"
                        onClicked: root.lowerSize = modelData.k
                    }
                }
                Item { width: 8; height: 1 }
                Repeater {
                    model: [{ k: "left", t: qsTr("Left") }, { k: "right", t: qsTr("Right") }]
                    delegate: Small {
                        required property var modelData
                        objectName: "lowerSide-" + modelData.k
                        text: modelData.t
                        variant: root.lowerSide === modelData.k ? "primary" : "default"
                        onClicked: root.lowerSide = modelData.k
                    }
                }
                Item { width: 8; height: 1 }
                Small {
                    objectName: "lowerLogo"
                    text: root.lowerLogo === "" ? qsTr("Logo…") : decodeURIComponent(root.lowerLogo.split("/").pop())
                    variant: root.lowerLogo === "" ? "default" : "primary"
                    onClicked: { root.logoRow = -1; logoDialog.active = true }
                }
                Small {
                    objectName: "lowerLogoNone"
                    visible: root.lowerLogo !== ""
                    text: qsTr("No logo")
                    variant: "ghost"
                    onClicked: root.lowerLogo = ""
                }
            }
            LText {
                objectName: "propsProblem"
                Layout.fillWidth: true
                visible: root.props.message !== ""
                text: root.props.message
                color: Theme.warnText
                font.pixelSize: 11
            }

            // A centre text: a topic over some text, in a box across the
            // middle of the screen; it can be up with a lower third.
            SectionLabel {
                Layout.topMargin: 6
                text: qsTr("ADD CENTRE TEXT")
            }
            SearchField {
                id: centreHeading
                objectName: "centreHeadingField"
                inputName: "centreHeadingText"
                Layout.fillWidth: true
                placeholder: qsTr("Topic, e.g. Sermon: Walking in faith")
                onAccepted: centreText.focusInput() // Enter: on to the text
            }
            SearchField {
                id: centreText
                objectName: "centreTextField"
                inputName: "centreTextText"
                Layout.fillWidth: true
                placeholder: qsTr("Text, e.g. Hebrews 11:1-6")
                onAccepted: addCentre.clicked()
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: [
                        { place: "top", label: qsTr("Top") },
                        { place: "middle", label: qsTr("Middle") },
                        { place: "bottom", label: qsTr("Bottom") }
                    ]
                    delegate: Small {
                        required property var modelData
                        objectName: "centrePlace-" + modelData.place
                        text: modelData.label
                        variant: root.centrePlace === modelData.place ? "primary" : "default"
                        onClicked: root.centrePlace = modelData.place
                    }
                }
                Item { Layout.preferredWidth: 4 }
                Repeater {
                    model: [
                        { size: "s", label: qsTr("S") },
                        { size: "m", label: qsTr("M") },
                        { size: "l", label: qsTr("L") }
                    ]
                    delegate: Small {
                        required property var modelData
                        objectName: "centreSize-" + modelData.size
                        text: modelData.label
                        variant: root.centreSize === modelData.size ? "primary" : "default"
                        onClicked: root.centreSize = modelData.size
                    }
                }
                Item { Layout.fillWidth: true }
                Small {
                    id: addCentre
                    objectName: "propAddCentre"
                    text: qsTr("Add")
                    variant: "primary"
                    onClicked: {
                        if (root.props.addCentre(centreHeading.text, centreText.text, root.centrePlace, root.centreSize)) {
                            centreHeading.text = ""
                            centreText.text = ""
                        }
                    }
                }
            }

            SectionLabel {
                Layout.topMargin: 6
                // Not the full-screen Logo (F6): a small picture in a corner.
                text: qsTr("ADD A CORNER PICTURE")
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: [
                        { corner: "topLeft", label: "↖" },
                        { corner: "topRight", label: "↗" },
                        { corner: "bottomLeft", label: "↙" },
                        { corner: "bottomRight", label: "↘" }
                    ]
                    delegate: Small {
                        required property var modelData
                        objectName: "propCorner-" + modelData.corner
                        text: modelData.label
                        variant: root.bugCorner === modelData.corner ? "primary" : "default"
                        onClicked: root.bugCorner = modelData.corner
                    }
                }
                Item { Layout.fillWidth: true }
                Small {
                    objectName: "propAddBug"
                    text: qsTr("Choose picture…")
                    onClicked: bugDialog.active = true
                }
            }

            // A corner countdown: a heading over a live timer, with a
            // picture beside it, e.g. "Countdown to the New Year". The
            // timers (and new ones to a date) are made in Timers.
            SectionLabel {
                Layout.topMargin: 6
                text: qsTr("ADD A CORNER COUNTDOWN")
            }
            SearchField {
                id: countdownHeading
                objectName: "countdownHeadingField"
                inputName: "countdownHeadingText"
                Layout.fillWidth: true
                placeholder: qsTr("Heading, e.g. Countdown to the New Year")
            }
            LText {
                text: qsTr("Timer")
                font.pixelSize: 11
                color: Theme.textMuted
            }
            LText {
                visible: root.props.timerChoices.length === 0
                Layout.fillWidth: true
                wrapMode: Text.WordWrap
                text: qsTr("No timers yet. Add one in Timers (for example Until a date: New Year).")
                font.pixelSize: 11
                color: Theme.textMuted
            }
            Flow {
                Layout.fillWidth: true
                spacing: 4
                Repeater {
                    model: root.props.timerChoices
                    delegate: Small {
                        required property var modelData
                        required property int index
                        objectName: "countdownTimer-" + index
                        text: modelData.name
                        variant: root.chosenTimer === modelData.id ? "primary" : "default"
                        onClicked: root.countdownTimer = modelData.id
                    }
                }
            }
            LText {
                text: qsTr("Picture")
                font.pixelSize: 11
                color: Theme.textMuted
            }
            Flow {
                Layout.fillWidth: true
                spacing: 4
                Small {
                    objectName: "countdownNoPicture"
                    text: qsTr("No picture")
                    variant: root.countdownPicture === "" ? "primary" : "default"
                    onClicked: root.countdownPicture = ""
                }
                // The library's pictures as small thumbnails (their names
                // made a long list of buttons); the chosen one's name shows below.
                Repeater {
                    model: root.pictures
                    delegate: Rectangle {
                        id: thumb
                        required property var modelData
                        required property int index
                        objectName: "countdownPicture-" + index
                        readonly property bool chosen: root.countdownPicture === modelData.path
                        width: 56
                        height: 32
                        radius: 4
                        color: Theme.sunken
                        border.width: chosen ? 2 : 1
                        border.color: chosen ? Theme.live : Theme.border
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.title
                        Image {
                            anchors.fill: parent
                            anchors.margins: thumb.border.width
                            source: String(thumb.modelData.thumbnail) !== "" ? thumb.modelData.thumbnail
                                                                      : (thumb.modelData.path ? "file:" + thumb.modelData.path : "")
                            sourceSize: Qt.size(112, 64)
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            clip: true
                        }
                        MouseArea {
                            id: thumbMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.countdownPicture = thumb.modelData.path
                        }
                    }
                }
                Small {
                    objectName: "countdownPictureFile"
                    // A picture not in the media library.
                    readonly property bool fromFile: root.countdownPicture.startsWith("file:")
                    text: fromFile ? decodeURIComponent(root.countdownPicture.split("/").pop()) : qsTr("From a file…")
                    variant: fromFile ? "primary" : "default"
                    onClicked: countdownDialog.active = true
                }
            }
            LText {
                objectName: "countdownPictureName"
                Layout.fillWidth: true
                visible: text !== ""
                text: {
                    for (const p of root.pictures)
                        if (p.path === root.countdownPicture)
                            return p.title
                    return ""
                }
                elide: Text.ElideRight
                font.pixelSize: 11
                color: Theme.textMuted
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Repeater {
                    model: [
                        { corner: "topLeft", label: "↖" },
                        { corner: "topRight", label: "↗" },
                        { corner: "bottomLeft", label: "↙" },
                        { corner: "bottomRight", label: "↘" }
                    ]
                    delegate: Small {
                        required property var modelData
                        objectName: "countdownCorner-" + modelData.corner
                        text: modelData.label
                        variant: root.countdownCorner === modelData.corner ? "primary" : "default"
                        onClicked: root.countdownCorner = modelData.corner
                    }
                }
                Item { Layout.preferredWidth: 6 }
                Repeater {
                    model: [
                        { size: "s", label: qsTr("S") },
                        { size: "m", label: qsTr("M") },
                        { size: "l", label: qsTr("L") }
                    ]
                    delegate: Small {
                        required property var modelData
                        objectName: "countdownSize-" + modelData.size
                        text: modelData.label
                        variant: root.countdownSize === modelData.size ? "primary" : "default"
                        onClicked: root.countdownSize = modelData.size
                    }
                }
                Item { Layout.fillWidth: true }
                Small {
                    objectName: "propAddCountdown"
                    text: qsTr("Add")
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
        }
    }

    Loader {
        id: countdownDialog
        active: false
        sourceComponent: FileDialog {
            title: qsTr("Choose a picture for the countdown")
            nameFilters: [qsTr("Pictures (*.png *.svg *.jpg *.jpeg *.webp)")]
            Component.onCompleted: open()
            onAccepted: {
                root.countdownPicture = String(selectedFile)
                countdownDialog.active = false
            }
            onRejected: countdownDialog.active = false
        }
    }

    Loader {
        id: logoDialog
        active: false
        sourceComponent: FileDialog {
            title: qsTr("Choose a logo for the lower third")
            nameFilters: [qsTr("Pictures (*.png *.svg *.jpg *.jpeg *.webp)")]
            Component.onCompleted: open()
            onAccepted: {
                if (root.logoRow < 0)
                    root.lowerLogo = String(selectedFile)
                else
                    root.props.setLogo(root.logoRow, selectedFile)
                logoDialog.active = false
            }
            onRejected: logoDialog.active = false
        }
    }

    Loader {
        id: bugDialog
        active: false
        sourceComponent: FileDialog {
            title: qsTr("Choose a corner picture")
            nameFilters: [qsTr("Pictures (*.png *.svg *.jpg *.jpeg *.webp)")]
            Component.onCompleted: open()
            onAccepted: {
                root.props.addBug(selectedFile, root.bugCorner)
                bugDialog.active = false
            }
            onRejected: bugDialog.active = false
        }
    }
}
