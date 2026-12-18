import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts

// Bottom drawer: library tabs, search, import and the song table. Clicking a
// song shows its slides; Add to plan appends it to the service plan. The
// Media tab lists imported videos and pictures as cards, and the
// Presentations tab imported slide decks (PowerPoint, PDF).
Rectangle {
    id: root

    // Each song: { title, author, copyright, key }
    required property QtObject controller
    // The Bibles, for references typed in the search box (optional).
    property QtObject scripture: null
    readonly property bool searchHasFocus: search.inputFocused
    signal searchDone()
    signal picked() // a row or card clicked: the live keys work again
    onPicked: search.leave()
    signal themesRequested()
    // What follows the pointer while dragging onto the plan (Main.qml).
    property Item dragGhost: null
    // The import details boxes, for the window's click-outside rule.
    readonly property var openMenus: [details, deckDetails].filter(m => m.visible)
    function closeMenus() {
        const open = details.visible || deckDetails.visible
        details.visible = false
        deckDetails.visible = false
        return open
    }
    // The library item preview sits beside the table: a click then only
    // previews there (Preview and Live stay as they are); double-click or
    // Enter sends it on. Without it, a click shows the item in the slide grid.
    property bool previewOnly: false
    // The collections as a sidebar left of the table (wide library), else the
    // button bar.
    readonly property bool sidebarShown: width >= 760
    property int sidebarWidth: 150
    // Enter in the Songs tab: the chosen song goes on (as a double-click).
    function activateChosen() {
        if (page === 0 && controller.chosenSong >= 0)
            return controller.playSong(controller.chosenSong)
        if (page === 2 && controller.selectedMedia >= 0)
            return controller.playMedia(controller.selectedMedia)
        return false
    }
    // Scripture and Themes are separate parts (null when not loaded).
    property bool scriptureAvailable: true
    property bool themesAvailable: true
    // + Add in the plan: a tab, with the search ready for songs.
    function showPage(p) {
        page = p
        if (p === 0)
            search.focusInput()
    }

    // Press, then move: a drag onto the service plan instead of a click.
    component DragMouse: MouseArea {
        id: dm
        property string dragSource
        property int dragRow: -1
        property string dragTitle
        property point pressAt
        property bool dragged: false
        signal tapped()
        signal doubleTapped()
        preventStealing: true
        onPressed: mouse => {
            pressAt = Qt.point(mouse.x, mouse.y)
            dragged = false
        }
        onPositionChanged: mouse => {
            const ghost = root.dragGhost
            if (!pressed || !ghost || dragSource === "")
                return
            if (dragged) {
                ghost.place(dm, mouse.x, mouse.y)
            } else if (Math.abs(mouse.x - pressAt.x) + Math.abs(mouse.y - pressAt.y) >= ghost.threshold) {
                dragged = true
                ghost.begin(dm, mouse.x, mouse.y, dragSource, dragRow, dragTitle)
            }
        }
        onReleased: if (dragged) root.dragGhost.finish()
        onCanceled: if (dragged) root.dragGhost.finish()
        onClicked: if (!dragged) tapped()
        onDoubleClicked: if (!dragged) doubleTapped()
    }
    // 0: Songs, 2: Media, 3: Presentations (Scripture and Themes open their
    // own panels).
    property int page: 0

    // Relative column widths: Title, Author, Copyright, Default key.
    readonly property var columnWeights: [2, 1.5, 1, 1]

    // A card with a 16:9 picture, a corner badge and a title.
    component Card: Rectangle {
        id: card
        property string title
        property url thumbnail
        property string badge
        property bool selected: false
        property string dragSource // "media" or "deck"
        property int dragRow: -1
        signal hovered()
        signal doubleClicked()
        signal clicked()
        width: root.controller.mediaTileWidth
        height: Math.round((width - 4) * 9 / 16) + 34
        radius: 8
        color: Theme.raised
        border.width: 2
        border.color: selected ? Theme.next : Theme.border
        Accessible.role: Accessible.Button
        Accessible.name: title

        Rectangle {
            x: 2
            y: 2
            width: parent.width - 4
            height: Math.round(width * 9 / 16)
            radius: 6
            color: Theme.slideBackground
            Image {
                anchors.fill: parent
                source: card.thumbnail
                fillMode: Image.PreserveAspectFit
                asynchronous: true
            }
            LText {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 4
                visible: card.badge !== ""
                text: card.badge
                font.pixelSize: 10
                color: Theme.slideText
                style: Text.Outline
                styleColor: Theme.slideTextOutline
            }
        }
        LText {
            x: 8
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 8
            width: parent.width - 16
            text: card.title
            font.pixelSize: 12
        }
        DragMouse {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            hoverEnabled: true
            dragSource: card.dragSource
            dragRow: card.dragRow
            dragTitle: card.title
            onTapped: card.clicked()
            onDoubleTapped: card.doubleClicked()
            onContainsMouseChanged: if (containsMouse) card.hovered()
        }
    }

    component TableRow: Rectangle {
        id: tableRow
        property var cells: []
        property bool header: false
        property bool selected: false
        property int dragRow: -1 // a song row: dragged onto the plan
        property int sortColumn: -1 // header: the column the table is sorted by
        property bool sortDescending: false
        signal doubleClicked()
        signal clicked()
        signal headerClicked(int column)

        width: parent ? parent.width : 0
        height: header ? 34 : 30
        radius: 6
        color: selected ? Theme.rowSelected : "transparent"

        Row {
            anchors.fill: parent
            Repeater {
                model: tableRow.cells
                delegate: LText {
                    required property string modelData
                    required property int index
                    width: tableRow.width * root.columnWeights[index] / 5.5
                    height: tableRow.height
                    leftPadding: 6
                    rightPadding: 6
                    verticalAlignment: Text.AlignVCenter
                    objectName: tableRow.header ? "songHeader-" + index : ""
                    text: modelData + (tableRow.header && index === tableRow.sortColumn
                                       ? (tableRow.sortDescending ? " ▼" : " ▲") : "")
                    font.pixelSize: 12
                    font.weight: tableRow.header ? Font.DemiBold : Font.Normal
                    color: tableRow.header ? (index === tableRow.sortColumn ? Theme.text : Theme.textMuted) : Theme.text
                    Accessible.role: tableRow.header ? Accessible.Button : Accessible.StaticText
                    Accessible.name: text
                    MouseArea {
                        anchors.fill: parent
                        enabled: tableRow.header
                        cursorShape: Qt.PointingHandCursor
                        onClicked: tableRow.headerClicked(index)
                    }
                }
            }
        }
        DragMouse {
            anchors.fill: parent
            enabled: !tableRow.header
            cursorShape: Qt.PointingHandCursor
            dragSource: tableRow.dragRow >= 0 ? "song" : ""
            dragRow: tableRow.dragRow
            dragTitle: tableRow.cells.length > 0 ? tableRow.cells[0] : ""
            onTapped: tableRow.clicked()
            onDoubleTapped: tableRow.doubleClicked()
        }
    }

    color: Theme.panelFill

    // Glass (Plan ▾ → Appearance → Glass): behind everything in the panel.
    Loader {
        anchors.fill: parent
        z: -1
        active: Theme.glass
        sourceComponent: GlassPanel {}
    }

    Rectangle {
        visible: !Theme.glass // glass has its own rim
        width: parent.width
        height: 1
        color: Theme.border
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.topMargin: 1
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.bottomMargin: 14
        spacing: 0

        // The tabs, and the open tab's buttons on the right. When the
        // buttons do not fit beside the tabs (a narrow window: 1024 or 1280
        // wide, or Windows display scaling), they go on their own line under
        // the tabs and wrap there, so none is cut off.
        Item {
            id: libraryHeader
            objectName: "libraryHeader"
            Layout.fillWidth: true
            readonly property bool actionsBelow: libraryActions.naturalWidth > width - tabRow.width - 16
            implicitHeight: actionsBelow ? tabRow.height + libraryActions.childrenRect.height + 6 : 40

            Row {
                id: tabRow
                spacing: 4

                Repeater {
                    model: [qsTr("Songs"), qsTr("Scripture"), qsTr("Media"), qsTr("Presentations"),
                            qsTr("Themes")]

                    delegate: Item {
                        id: tab
                        required property string modelData
                        required property int index
                        readonly property bool active: index === root.page
                        // Songs, Media and Presentations are listed here;
                        // Scripture and Themes open their panels.
                        readonly property bool available: (index !== 1 || root.scriptureAvailable)
                                                          && (index !== 2 || root.controller.mediaAvailable)
                                                          && (index !== 3 || root.controller.decksAvailable)
                                                          && (index !== 4 || root.themesAvailable)
                        objectName: "libraryTab-" + index
                        opacity: available ? 1 : 0.45

                        implicitWidth: tabLabel.implicitWidth + 28
                        implicitHeight: 40
                        Accessible.role: Accessible.PageTab
                        Accessible.name: modelData

                        LText {
                            id: tabLabel
                            anchors.centerIn: parent
                            text: tab.modelData
                            font.weight: tab.active ? Font.DemiBold : Font.Normal
                            color: tab.active ? Theme.text : Theme.textMuted
                        }
                        Rectangle {
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: 2
                            visible: tab.active
                            color: Theme.live
                        }
                        MouseArea {
                            anchors.fill: parent
                            enabled: tab.available && !tab.active
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                if (tab.index === 0 || tab.index === 2 || tab.index === 3)
                                    root.page = tab.index
                                else if (tab.index === 1)
                                    root.controller.scriptureRequested()
                                else if (tab.index === 4)
                                    root.themesRequested()
                            }
                        }
                    }
                }
            }

            Flow {
                id: libraryActions
                // The buttons' width on one line (from their own widths, so
                // where they are placed never feeds back into it).
                readonly property real naturalWidth: {
                    let sum = 0
                    for (let i = 0; i < children.length; ++i) {
                        const c = children[i]
                        if (c.visible && c.width > 0)
                            sum += c.width + spacing
                    }
                    return Math.max(0, sum - spacing)
                }
                x: libraryHeader.actionsBelow ? 0 : libraryHeader.width - naturalWidth
                y: libraryHeader.actionsBelow ? tabRow.height + 2 : 4
                width: libraryHeader.actionsBelow ? libraryHeader.width : naturalWidth + 1
                spacing: 4


                // Last import's result; click for the details.
                LText {
                    objectName: "importSummary"
                    width: Math.min(implicitWidth, 260)
                    height: 32
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    visible: text !== "" && root.page === 0
                    text: root.controller.importSummary
                    font.pixelSize: 12
                    color: Theme.textMuted
                    MouseArea {
                        anchors.fill: parent
                        enabled: root.controller.importDetails !== ""
                        cursorShape: Qt.PointingHandCursor
                        onClicked: details.visible = !details.visible
                    }
                }
                LText {
                    objectName: "mediaSummary"
                    width: Math.min(implicitWidth, 260)
                    height: 32
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    visible: text !== "" && root.page === 2
                    text: root.controller.mediaSummary
                    font.pixelSize: 12
                    color: Theme.textMuted
                }
                LButton {
                    objectName: "mediaToPlan"
                    visible: root.page === 2
                    implicitHeight: 32
                    radius: 6
                    text: qsTr("Add to plan")
                    enabled: root.controller.selectedMedia >= 0
                    onClicked: root.controller.addMediaToPlan(root.controller.selectedMedia)
                }
                LButton {
                    objectName: "useAsBackground"
                    visible: root.page === 2
                    implicitHeight: 32
                    radius: 6
                    text: qsTr("Use as background")
                    enabled: root.controller.selectedMedia >= 0
                    onClicked: root.controller.useAsBackground(root.controller.selectedMedia)
                }
                // The picture or video behind every song, or every passage
                // (songs with their own keep theirs).
                LButton {
                    objectName: "useForAllSongs"
                    visible: root.page === 2
                    implicitHeight: 32
                    radius: 6
                    text: qsTr("For all songs")
                    enabled: root.controller.selectedMedia >= 0
                    onClicked: root.controller.useForAllSongs(root.controller.selectedMedia)
                }
                LButton {
                    objectName: "useForAllScriptures"
                    visible: root.page === 2
                    implicitHeight: 32
                    radius: 6
                    text: qsTr("For all scriptures")
                    enabled: root.controller.selectedMedia >= 0
                    onClicked: root.controller.useForAllScriptures(root.controller.selectedMedia)
                }
                // The video chosen: when it ends, stop on its last frame or play
                // again (kept with the video, as above the slides).
                Row {
                    objectName: "mediaVideoEnd"
                    visible: root.page === 2 && root.controller.shownIsVideo
                    spacing: 4
                    LText {
                        height: 32
                        verticalAlignment: Text.AlignVCenter
                        text: qsTr("When it ends:")
                        font.pixelSize: 12
                        color: Theme.textMuted
                    }
                    LButton {
                        objectName: "mediaVideoOnce"
                        text: qsTr("Play once")
                        variant: root.controller.shownVideoLoops ? "default" : "primary"
                        implicitHeight: 32
                        radius: 6
                        onClicked: root.controller.shownVideoLoops = false
                    }
                    LButton {
                        objectName: "mediaVideoLoop"
                        text: qsTr("Loop")
                        variant: root.controller.shownVideoLoops ? "primary" : "default"
                        implicitHeight: 32
                        radius: 6
                        onClicked: root.controller.shownVideoLoops = true
                    }
                }
                // A picture or video: how it fills the screen (kept with it).
                Row {
                    objectName: "mediaTabSize"
                    visible: root.page === 2 && root.controller.shownMediaFit !== ""
                    spacing: 4
                    LText {
                        height: 32
                        verticalAlignment: Text.AlignVCenter
                        rightPadding: 2
                        text: qsTr("Size:")
                        font.pixelSize: 12
                        color: Theme.textMuted
                    }
                    Repeater {
                        model: [{ key: "fit", name: qsTr("Fit"), tip: qsTr("All of it, with bars if the shape differs") },
                                { key: "fill", name: qsTr("Fill"), tip: qsTr("Covers the screen; the edges may be cut off") },
                                { key: "stretch", name: qsTr("Stretch"), tip: qsTr("Covers the screen, stretched to its shape") }]
                        LButton {
                            required property var modelData
                            objectName: "mediaTabSize-" + modelData.key
                            text: modelData.name
                            Accessible.description: modelData.tip
                            variant: root.controller.shownMediaFit === modelData.key ? "primary" : "default"
                            implicitHeight: 32
                            radius: 6
                            onClicked: root.controller.shownMediaFit = modelData.key
                        }
                    }
                }
                // A live camera behind the slides.
                LButton {
                    objectName: "cameraButton"
                    visible: root.page === 2
                    implicitHeight: 32
                    radius: 6
                    text: qsTr("Camera ▾")
                    variant: cameraChooser.visible ? "primary" : "default"
                    onClicked: cameraChooser.toggle()
                }
                // The Logo (F6): this picture or video instead of Lumen's own.
                LButton {
                    objectName: "useAsLogo"
                    visible: root.page === 2
                    implicitHeight: 32
                    radius: 6
                    text: qsTr("Use as logo")
                    enabled: root.controller.selectedMedia >= 0
                    onClicked: root.controller.useAsLogo(root.controller.selectedMedia)
                }
                LButton {
                    objectName: "resetLogo"
                    visible: root.page === 2 && root.controller.logoMedia !== ""
                    implicitHeight: 32
                    radius: 6
                    text: qsTr("Reset logo")
                    onClicked: root.controller.resetLogo()
                }
                // Out of the library (and its plans); the file stays on disk.
                RemoveButton {
                    objectName: "removeMedia"
                    visible: root.page === 2
                    implicitHeight: 32
                    enabled: root.controller.selectedMedia >= 0
                    onConfirmed: root.controller.removeMedia(root.controller.selectedMedia)
                }
                // Card size for videos, pictures and presentations.
                Row {
                    objectName: "mediaSizeRow"
                    visible: root.page === 2 || root.page === 3
                    spacing: 4
                    Repeater {
                        model: [{ w: 120, t: qsTr("S") }, { w: 168, t: qsTr("M") }, { w: 230, t: qsTr("L") }, { w: 300, t: qsTr("XL") }]
                        delegate: LButton {
                            required property var modelData
                            objectName: "mediaSize-" + modelData.t
                            text: modelData.t
                            variant: root.controller.mediaTileWidth === modelData.w ? "primary" : "default"
                            implicitHeight: 32
                            radius: 6
                            fontSize: 11
                            onClicked: root.controller.mediaTileWidth = modelData.w
                        }
                    }
                }
                LButton {
                    objectName: "importMedia"
                    visible: root.page === 2
                    implicitHeight: 32
                    radius: 6
                    text: qsTr("Import media…")
                    onClicked: mediaDialog.active = true
                }
                LText {
                    objectName: "deckSummary"
                    width: Math.min(implicitWidth, 260)
                    height: 32
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    visible: text !== "" && root.page === 3
                    text: root.controller.deckSummary
                    font.pixelSize: 12
                    color: Theme.textMuted
                    MouseArea {
                        anchors.fill: parent
                        enabled: root.controller.deckDetails !== ""
                        cursorShape: Qt.PointingHandCursor
                        onClicked: deckDetails.visible = !deckDetails.visible
                    }
                }
                LButton {
                    objectName: "deckToPlan"
                    visible: root.page === 3
                    implicitHeight: 32
                    radius: 6
                    text: qsTr("Add to plan")
                    enabled: root.controller.selectedDeck >= 0
                    onClicked: root.controller.addDeckToPlan(root.controller.selectedDeck)
                }
                LButton {
                    objectName: "importDecks"
                    visible: root.page === 3
                    implicitHeight: 32
                    radius: 6
                    text: root.controller.decksBusy ? qsTr("Importing…") : qsTr("Import presentation…")
                    opacity: root.controller.decksBusy ? 0.5 : 1.0
                    onClicked: if (!root.controller.decksBusy) deckDialog.active = true
                }
                LButton {
                    objectName: "addToPlan"
                    visible: root.controller.libraryAvailable && root.page === 0
                    implicitHeight: 32
                    radius: 6
                    text: qsTr("Add to plan")
                    enabled: root.controller.chosenSong >= 0
                    onClicked: root.controller.addSongToPlan(root.controller.chosenSong)
                }
                LButton {
                    objectName: "importSongs"
                    visible: root.controller.libraryAvailable && root.page === 0
                    implicitHeight: 32
                    radius: 6
                    text: qsTr("Import songs…")
                    onClicked: fileDialog.active = true
                }
                LButton {
                    objectName: "importFolder"
                    visible: root.controller.libraryAvailable && root.page === 0
                    implicitHeight: 32
                    radius: 6
                    text: qsTr("Import folder…")
                    onClicked: folderDialog.active = true
                }
                LText {
                    leftPadding: 8
                    height: 32
                    verticalAlignment: Text.AlignVCenter
                    visible: root.page === 0
                    text: qsTr("Search")
                    font.pixelSize: 12
                    color: Theme.textMuted
                }
                SearchField {
                    id: search
                    objectName: "librarySearch"
                    visible: root.page === 0
                    onEscaped: root.searchDone()
                    // Return: the first song found, in Preview; the keyboard goes back to the show.
                    onAccepted: {
                        if (root.controller.songs.count > 0) {
                            root.controller.showSong(0)
                            root.picked()
                        }
                    }
                    onTextChanged: root.controller.searchSongs(text)
                    placeholder: qsTr("Title, lyrics or author")
                }
                // Import from SongSelect arrives with batch 17 (CCLI agreement).
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: Theme.border
        }

        // The search finds more than songs: videos, pictures and presentations
        // by name, and a Bible reference ("john 3:16"). Click: into Preview.
        Flow {
            objectName: "otherMatches"
            Layout.fillWidth: true
            Layout.topMargin: 6
            readonly property bool reference: root.scripture !== null && search.text !== ""
                                              && root.scripture.isReference(search.text)
            visible: root.page === 0 && (reference || root.controller.otherMatches.length > 0)
            spacing: 6
            LText {
                height: 26
                verticalAlignment: Text.AlignVCenter
                text: qsTr("Also found:")
                font.pixelSize: 11
                color: Theme.textMuted
            }
            LButton {
                objectName: "matchScripture"
                visible: parent.reference
                text: qsTr("Bible: %1").arg(search.text)
                implicitHeight: 26
                radius: 13
                fontSize: 11
                onClicked: { root.scripture.previewTyped(search.text); root.picked() }
            }
            Repeater {
                model: root.controller.otherMatches
                delegate: LButton {
                    required property var modelData
                    required property int index
                    objectName: "match-" + index
                    text: (modelData.kind === "media" ? qsTr("Media: %1") : qsTr("Presentation: %1")).arg(modelData.title)
                    implicitHeight: 26
                    radius: 13
                    fontSize: 11
                    onClicked: {
                        if (modelData.kind === "media")
                            root.controller.showMedia(modelData.row)
                        else
                            root.controller.showDeck(modelData.row)
                        root.picked()
                    }
                }
            }
        }

        // The cameras this computer has; one picked is the background now.
        Rectangle {
            id: cameraChooser
            objectName: "cameraChooser"
            property var names: []
            function toggle() {
                shown = !shown
                if (shown)
                    names = root.controller.cameras()
            }
            property bool shown: false
            visible: shown && root.page === 2
            Layout.fillWidth: true
            Layout.topMargin: 6
            Layout.preferredHeight: cameraFlow.implicitHeight + 16
            radius: 8
            color: Theme.raised
            border.color: Theme.next
            Flow {
                id: cameraFlow
                anchors.fill: parent
                anchors.margins: 8
                spacing: 6
                LText {
                    visible: cameraChooser.names.length === 0
                    height: 26
                    verticalAlignment: Text.AlignVCenter
                    text: qsTr("No camera found. Connect a webcam, a USB camera or an HDMI capture card, then press Camera ▾ again.")
                    font.pixelSize: 11
                    color: Theme.textMuted
                }
                // Advanced: a camera Live on the Media layer. Off by default.
                LButton {
                    objectName: "liveCameraToggle"
                    text: root.controller.liveCameraInput ? qsTr("Live camera input: on") : qsTr("Live camera input: off")
                    variant: root.controller.liveCameraInput ? "primary" : "default"
                    implicitHeight: 26
                    radius: 13
                    fontSize: 11
                    Accessible.role: Accessible.CheckBox
                    Accessible.checked: root.controller.liveCameraInput
                    onClicked: root.controller.liveCameraInput = !root.controller.liveCameraInput
                }
                LText {
                    objectName: "liveCameraMessage"
                    visible: root.controller.liveCameraInput && text !== ""
                    height: 26
                    verticalAlignment: Text.AlignVCenter
                    text: root.controller.liveCameraMessage
                    font.pixelSize: 11
                    color: Theme.textMuted
                }
                LButton {
                    objectName: "liveCameraStop"
                    visible: root.controller.liveCameraInput && root.controller.liveCameraShown
                    text: qsTr("Stop live camera")
                    variant: "primary"
                    implicitHeight: 26
                    radius: 13
                    fontSize: 11
                    onClicked: root.controller.stopCameraLive()
                }
                LButton {
                    objectName: "cameraStopInChooser"
                    visible: root.controller.cameraBackground
                    text: qsTr("Stop camera")
                    variant: "primary"
                    implicitHeight: 26
                    radius: 13
                    fontSize: 11
                    onClicked: root.controller.stopCamera()
                }
                Repeater {
                    model: cameraChooser.names
                    delegate: LButton {
                        required property string modelData
                        objectName: "cameraDevice-" + modelData
                        text: qsTr("Show %1 as background").arg(modelData)
                        implicitHeight: 26
                        radius: 13
                        fontSize: 11
                        onClicked: {
                            root.controller.useCameraAsBackground(modelData)
                            cameraChooser.shown = false
                        }
                    }
                }
                Repeater {
                    model: root.controller.liveCameraInput ? cameraChooser.names : []
                    delegate: LButton {
                        required property string modelData
                        objectName: "cameraLive-" + modelData
                        text: qsTr("Show %1 live").arg(modelData)
                        implicitHeight: 26
                        radius: 13
                        fontSize: 11
                        onClicked: {
                            if (root.controller.showCameraLive(modelData))
                                cameraChooser.shown = false
                        }
                    }
                }
                // A camera on the church network (IP camera, encoder): by its
                // address; only this network's, never the internet.
                SearchField {
                    id: streamAddress
                    objectName: "streamAddress"
                    width: 300
                    placeholder: qsTr("Network camera, e.g. rtsp://192.168.1.50/stream")
                    onAccepted: if (root.controller.useStreamAsBackground(text)) cameraChooser.shown = false
                }
                LButton {
                    objectName: "streamShow"
                    text: qsTr("Show network camera")
                    enabled: streamAddress.text.trim() !== ""
                    implicitHeight: 26
                    radius: 13
                    fontSize: 11
                    onClicked: if (root.controller.useStreamAsBackground(streamAddress.text)) cameraChooser.shown = false
                }
                Repeater {
                    model: root.controller.recentStreams
                    delegate: LButton {
                        required property string modelData
                        text: modelData
                        variant: "ghost"
                        implicitHeight: 26
                        radius: 13
                        fontSize: 11
                        onClicked: if (root.controller.useStreamAsBackground(modelData)) cameraChooser.shown = false
                    }
                }
                LText {
                    objectName: "streamProblem"
                    visible: root.controller.streamProblem !== ""
                    height: 26
                    verticalAlignment: Text.AlignVCenter
                    text: root.controller.streamProblem
                    font.pixelSize: 11
                    color: Theme.warnText
                }
            }
        }

        // Collections (Christmas, Communion, Youth...): the songs of one, or
        // all; the selected song put in or taken out of them.
        Flow {
            id: collectionBar
            objectName: "collectionBar"
            Layout.fillWidth: true
            Layout.topMargin: 6
            visible: root.page === 0 && root.controller.libraryAvailable
            spacing: 6
            LButton {
                objectName: root.sidebarShown ? "collectionBarAll" : "collection-all"
                visible: !root.sidebarShown
                text: qsTr("All songs")
                variant: root.controller.songCollection === "" ? "primary" : "default"
                implicitHeight: 26
                radius: 13
                fontSize: 11
                onClicked: root.controller.songCollection = ""
            }
            Repeater {
                model: root.controller.songCollections
                delegate: LButton {
                    required property string modelData
                    objectName: (root.sidebarShown ? "collectionBar-" : "collection-") + modelData
                    visible: !root.sidebarShown
                    text: modelData
                    variant: root.controller.songCollection === modelData ? "primary" : "default"
                    implicitHeight: 26
                    radius: 13
                    fontSize: 11
                    onClicked: root.controller.songCollection = modelData
                }
            }
            LButton {
                objectName: "findReplaceButton"
                text: qsTr("Find & replace…")
                variant: findReplace.shown ? "primary" : "ghost"
                implicitHeight: 26
                radius: 13
                fontSize: 11
                onClicked: findReplace.shown = !findReplace.shown
            }
            LButton {
                objectName: "secondLanguageButton"
                text: qsTr("Second language…")
                variant: pairEditor.shown ? "primary" : "ghost"
                enabled: root.controller.chosenSong >= 0
                implicitHeight: 26
                radius: 13
                fontSize: 11
                onClicked: pairEditor.toggle()
            }
            LButton {
                objectName: "newSongButton"
                text: qsTr("New song…")
                implicitHeight: 26
                radius: 13
                fontSize: 11
                onClicked: root.controller.songWords.openNew()
            }
            LButton {
                objectName: "editWordsButton"
                text: qsTr("Edit words…")
                enabled: root.controller.chosenSong >= 0
                implicitHeight: 26
                radius: 13
                fontSize: 11
                onClicked: root.controller.songWords.openSong(root.controller.chosenSong)
            }
            LButton {
                objectName: "songCollectionsButton"
                text: qsTr("Collections for this song…")
                variant: collectionEditor.visible ? "primary" : "ghost"
                enabled: root.controller.chosenSong >= 0
                implicitHeight: 26
                radius: 13
                fontSize: 11
                onClicked: collectionEditor.toggle()
            }
        }
        // Find and replace in every song's words (a misspelling in many
        // songs, an old name for God, a typo in the free songs).
        Rectangle {
            id: findReplace
            objectName: "findReplace"
            property bool shown: false
            property var results: []
            property var chosen: []
            property string summary: ""
            function find() {
                results = root.controller.findInLyrics(findText.text, matchCase.checked, wholeWords.checked)
                chosen = results.map(r => r.presentationId)
                summary = findText.text === "" ? "" : results.length === 0 ? qsTr("No song has those words")
                        : results.length === 1 ? qsTr("1 song") : qsTr("%1 songs").arg(results.length)
            }
            visible: shown && root.page === 0
            Layout.fillWidth: true
            Layout.topMargin: 6
            Layout.preferredHeight: findColumn.implicitHeight + 16
            radius: 8
            color: Theme.raised
            border.color: Theme.next
            ColumnLayout {
                id: findColumn
                anchors.fill: parent
                anchors.margins: 8
                spacing: 6
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    SearchField {
                        id: findText
                        objectName: "findText"
                        Layout.fillWidth: true
                        placeholder: qsTr("Find in the words of every song")
                        onAccepted: findReplace.find()
                    }
                    SearchField {
                        id: replaceText
                        objectName: "replaceText"
                        Layout.fillWidth: true
                        placeholder: qsTr("Replace with")
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6
                    LButton {
                        id: matchCase
                        objectName: "findMatchCase"
                        property bool checked: false
                        text: qsTr("Match case")
                        variant: checked ? "primary" : "default"
                        implicitHeight: 26
                        radius: 6
                        fontSize: 11
                        onClicked: { checked = !checked; findReplace.find() }
                    }
                    LButton {
                        id: wholeWords
                        objectName: "findWholeWords"
                        property bool checked: true
                        text: qsTr("Whole words")
                        variant: checked ? "primary" : "default"
                        implicitHeight: 26
                        radius: 6
                        fontSize: 11
                        onClicked: { checked = !checked; findReplace.find() }
                    }
                    LText {
                        Layout.fillWidth: true
                        text: findReplace.summary
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                    LButton {
                        objectName: "findGo"
                        text: qsTr("Find")
                        implicitHeight: 26
                        radius: 6
                        fontSize: 11
                        onClicked: findReplace.find()
                    }
                    LButton {
                        objectName: "replaceGo"
                        text: qsTr("Replace in %1").arg(findReplace.chosen.length)
                        variant: "primary"
                        enabled: findReplace.chosen.length > 0 && findText.text !== ""
                        implicitHeight: 26
                        radius: 6
                        fontSize: 11
                        onClicked: {
                            const n = root.controller.replaceInLyrics(findReplace.chosen, findText.text, replaceText.text,
                                                                      matchCase.checked, wholeWords.checked)
                            findReplace.find()
                            findReplace.summary = n === 1 ? qsTr("Replaced in 1 place") : qsTr("Replaced in %1 places").arg(n)
                        }
                    }
                }
                // The songs found: each one ticked (click to leave it out).
                Repeater {
                    model: findReplace.results.slice(0, 50)
                    delegate: Rectangle {
                        required property var modelData
                        required property int index
                        readonly property bool on: findReplace.chosen.indexOf(modelData.presentationId) >= 0
                        objectName: "findResult-" + index
                        Layout.fillWidth: true
                        implicitHeight: resultText.implicitHeight + 8
                        radius: 6
                        color: on ? Theme.selected : "transparent"
                        LText {
                            id: resultText
                            x: 8
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width - 16
                            text: (parent.on ? "✓ " : "   ") + modelData.title + " (" + modelData.count + ") — " + modelData.sample
                            elide: Text.ElideRight
                            font.pixelSize: 12
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                const id = modelData.presentationId
                                findReplace.chosen = parent.on ? findReplace.chosen.filter(c => c !== id)
                                                               : findReplace.chosen.concat([id])
                            }
                        }
                    }
                }
            }
        }
        // The same song in another language, shown under each slide's lines
        // (English with Yoruba, say).
        Rectangle {
            id: pairEditor
            objectName: "pairEditor"
            property bool shown: false
            property string current: ""
            property var found: []
            function toggle() {
                shown = !shown
                if (shown)
                    refresh()
            }
            function refresh() {
                current = root.controller.secondLanguageOf(root.controller.chosenSong)
                found = root.controller.songsToPair(root.controller.chosenSong, pairSearch.text)
            }
            visible: shown && root.page === 0
            // Another song picked while open: about that song now.
            Connections {
                target: root.controller
                enabled: pairEditor.shown
                function onStateChanged() {
                    pairEditor.current = root.controller.secondLanguageOf(root.controller.chosenSong)
                }
            }
            Layout.fillWidth: true
            Layout.topMargin: 6
            Layout.preferredHeight: pairColumn.implicitHeight + 16
            radius: 8
            color: Theme.raised
            border.color: Theme.next
            ColumnLayout {
                id: pairColumn
                anchors.fill: parent
                anchors.margins: 8
                spacing: 6
                RowLayout {
                    Layout.fillWidth: true
                    LText {
                        objectName: "pairCurrent"
                        Layout.fillWidth: true
                        text: pairEditor.current === ""
                              ? qsTr("Shown on its own. Choose the same song in another language to show it under each slide.")
                              : qsTr("Shown with \"%1\" under it.").arg(pairEditor.current)
                        wrapMode: Text.WordWrap
                        font.pixelSize: 12
                    }
                    LButton {
                        objectName: "pairRemove"
                        visible: pairEditor.current !== ""
                        text: qsTr("On its own")
                        implicitHeight: 26
                        radius: 6
                        fontSize: 11
                        onClicked: if (root.controller.setSecondLanguage(root.controller.chosenSong, "")) pairEditor.refresh()
                    }
                }
                SearchField {
                    id: pairSearch
                    objectName: "pairSearch"
                    Layout.fillWidth: true
                    placeholder: qsTr("Find the song in the other language")
                    onTextChanged: pairEditor.refresh()
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 4
                    Repeater {
                        model: pairEditor.found.slice(0, 12)
                        delegate: LButton {
                            required property var modelData
                            required property int index
                            objectName: "pairChoice-" + index
                            text: modelData.title
                            implicitHeight: 26
                            radius: 13
                            fontSize: 11
                            onClicked: if (root.controller.setSecondLanguage(root.controller.chosenSong, modelData.id)) pairEditor.refresh()
                        }
                    }
                }
            }
        }
        Rectangle {
            id: collectionEditor
            objectName: "collectionEditor"
            property var current: []
            function toggle() {
                shown = !shown
                if (shown)
                    current = root.controller.collectionsOfSong(root.controller.chosenSong)
            }
            function set(name, inIt) {
                if (root.controller.setSongInCollection(root.controller.chosenSong, name, inIt))
                    current = root.controller.collectionsOfSong(root.controller.chosenSong)
            }
            property bool shown: false
            visible: shown && root.page === 0
            Layout.fillWidth: true
            Layout.preferredHeight: editorFlow.implicitHeight + 16
            radius: 8
            color: Theme.raised
            border.color: Theme.next
            Flow {
                id: editorFlow
                anchors.fill: parent
                anchors.margins: 8
                spacing: 6
                Repeater {
                    model: root.controller.songCollections
                    delegate: LButton {
                        required property string modelData
                        readonly property bool inIt: collectionEditor.current.indexOf(modelData) >= 0
                        objectName: "inCollection-" + modelData
                        text: (inIt ? "✓ " : "+ ") + modelData
                        variant: inIt ? "primary" : "default"
                        implicitHeight: 26
                        radius: 13
                        fontSize: 11
                        onClicked: collectionEditor.set(modelData, !inIt)
                    }
                }
                SearchField {
                    id: newCollection
                    objectName: "newCollection"
                    width: 180
                    placeholder: qsTr("New collection, then Enter")
                    onAccepted: {
                        if (text.trim() !== "") {
                            collectionEditor.set(text.trim(), true)
                            text = ""
                        }
                    }
                }
            }
        }

        // The songs: a sidebar of collections (when the library is wide), the
        // table, and under it "N of M songs".
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            visible: root.page === 0
            spacing: 0

            // Collections as a tree: All songs, then each collection.
            Rectangle {
                id: sidebar
                objectName: "collectionSidebar"
                visible: root.sidebarShown && root.controller.libraryAvailable
                Layout.preferredWidth: root.sidebarWidth
                Layout.fillHeight: true
                Layout.topMargin: 6
                color: "transparent"
                border.width: 0
                clip: true

                Flickable {
                    anchors.fill: parent
                    anchors.rightMargin: 4
                    contentHeight: sidebarColumn.height
                    boundsBehavior: Flickable.StopAtBounds
                    clip: true
                    Column {
                        id: sidebarColumn
                        width: parent.width
                        spacing: 2
                        component SideItem: Rectangle {
                            id: side
                            property string text
                            property bool current: false
                            property bool heading: false
                            property int indent: 0
                            signal activated()
                            width: parent ? parent.width : 0
                            height: 28
                            radius: 6
                            color: current ? Theme.rowSelected : sideMouse.containsMouse && !heading ? Theme.raised : "transparent"
                            Accessible.role: Accessible.Button
                            Accessible.name: text
                            LText {
                                anchors.fill: parent
                                anchors.leftMargin: 8 + side.indent
                                anchors.rightMargin: 6
                                verticalAlignment: Text.AlignVCenter
                                text: side.text
                                font.pixelSize: 12
                                font.weight: side.heading || side.current ? Font.DemiBold : Font.Normal
                                color: side.heading ? Theme.textMuted : Theme.text
                            }
                            MouseArea {
                                id: sideMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                enabled: !side.heading
                                cursorShape: Qt.PointingHandCursor
                                onClicked: side.activated()
                            }
                        }
                        SideItem {
                            objectName: root.sidebarShown ? "collection-all" : "sidebarAll"
                            text: qsTr("All songs")
                            current: root.controller.songCollection === ""
                            onActivated: root.controller.songCollection = ""
                        }
                        SideItem {
                            visible: root.controller.songCollections.length > 0
                            heading: true
                            text: qsTr("Collections")
                        }
                        Repeater {
                            model: root.controller.songCollections
                            delegate: SideItem {
                                required property string modelData
                                objectName: (root.sidebarShown ? "collection-" : "sidebar-") + modelData
                                indent: 10
                                text: modelData
                                current: root.controller.songCollection === modelData
                                onActivated: root.controller.songCollection = modelData
                            }
                        }
                    }
                }
            }
            DragHandle {
                objectName: "sidebarHandle"
                visible: sidebar.visible
                Layout.fillHeight: true
                onMoved: delta => root.sidebarWidth = Math.max(100, Math.min(300, root.sidebarWidth + delta))
                onReset: root.sidebarWidth = 150
            }

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                // A ListView, not a Repeater: only the rows on screen are made, so a
                // library of 1,200 songs does not make 500 rows on every keystroke
                // in the search (about 100 ms each, measured by tst_library_scale).
                ListView {
                    id: songTable
                    objectName: "songTable"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: root.controller.songs
                    header: TableRow {
                        objectName: "songHeader"
                        width: songTable.width
                        header: true
                        cells: [qsTr("Title"), qsTr("Author"), qsTr("Copyright"), qsTr("Default key")]
                        sortColumn: root.controller.songSortColumn
                        sortDescending: root.controller.songSortDescending
                        onHeaderClicked: column => root.controller.sortSongsBy(column)
                    }
                    delegate: TableRow {
                        required property int index
                        required property string title
                        required property string author
                        required property string copyright
                        required property string key
                        width: songTable.width
                        objectName: "songRow-" + index
                        cells: [title, author, copyright, key]
                        dragRow: index
                        selected: index === root.controller.chosenSong
                        onClicked: {
                            root.picked()
                            if (root.previewOnly)
                                root.controller.previewLibraryItem("song", index)
                            else
                                root.controller.showSong(index)
                        }
                        onDoubleClicked: root.controller.playSong(index)
                    }
                }
                LText {
                    objectName: "songCount"
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    visible: root.controller.libraryAvailable
                    text: qsTr("%1 of %2 songs").arg(root.controller.songs.count).arg(root.controller.songTotal)
                    font.pixelSize: 11
                    color: Theme.textMuted
                }
            }
        }

        // Media: one card per video or picture. Click to show it in the
        // slide grid (then send it live like a slide).
        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.topMargin: 10
            visible: root.page === 2
            clip: true
            contentHeight: mediaGrid.height
            boundsBehavior: Flickable.StopAtBounds

            Flow {
                id: mediaGrid
                width: parent.width
                spacing: 10

                Repeater {
                    model: root.controller.media
                    delegate: Card {
                        required property int index
                        required title
                        required thumbnail
                        required property string duration
                        required property bool loop
                        required property string kind
                        required property bool missing
                        objectName: "mediaCard-" + index
                        dragSource: "media"
                        dragRow: index
                        // Its file is gone (deleted or moved before Lumen kept a copy).
                        badge: missing ? qsTr("File missing") : kind === "audio" ? (loop ? qsTr("Audio · Loop · %1").arg(duration) : qsTr("Audio · %1").arg(duration))
                               : duration === "" ? "" : loop ? qsTr("Loop · %1").arg(duration) : qsTr("Once · %1").arg(duration)
                        selected: index === root.controller.selectedMedia
                        // Click: in Preview. Double-click: on the screen now.
                        // Pointed at: the output opens it already, so it
                        // starts at once when it goes live.
                        onClicked: { root.picked(); root.controller.showMedia(index); root.controller.previewLibraryItem("media", index) }
                        onDoubleClicked: root.controller.playMedia(index)
                        onHovered: root.controller.preloadMedia(index)
                    }
                }
            }
        }

        // Presentations: one card per deck, showing its first slide.
        Flickable {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.topMargin: 10
            visible: root.page === 3
            clip: true
            contentHeight: deckGrid.height
            boundsBehavior: Flickable.StopAtBounds

            Flow {
                id: deckGrid
                width: parent.width
                spacing: 10

                Repeater {
                    model: root.controller.decks
                    delegate: Card {
                        required property int index
                        required title
                        required thumbnail
                        required property int slides
                        objectName: "deckCard-" + index
                        dragSource: "deck"
                        dragRow: index
                        badge: slides === 1 ? qsTr("1 slide") : qsTr("%1 slides").arg(slides)
                        selected: index === root.controller.selectedDeck
                        onClicked: { root.picked(); root.controller.showDeck(index); root.controller.previewLibraryItem("deck", index) }
                    }
                }
            }
        }
    }

    LText {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 120
        visible: root.page === 3 && root.controller.decks.count === 0
        text: qsTr("No presentations yet. Import PowerPoint or PDF files to show them as slides.")
        color: Theme.textMuted
    }

    LText {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 120
        visible: root.page === 2 && root.controller.media.count === 0
        text: qsTr("No media yet. Import videos and pictures to use them in services.")
        color: Theme.textMuted
    }

    LText {
        anchors.horizontalCenter: parent.horizontalCenter
        y: 120
        visible: root.page === 0 && root.controller.songs.count === 0
        text: search.text !== "" ? qsTr("No songs match \"%1\".").arg(search.text)
                                 : qsTr("No songs yet. Import songs to build your library.")
        color: Theme.textMuted
    }

    // Import details, shown when the summary is clicked.
    Rectangle {
        id: details
        objectName: "importDetails"
        visible: false
        anchors.right: parent.right
        anchors.rightMargin: 16
        y: 44
        width: Math.min(560, parent.width - 32)
        height: Math.min(detailsText.implicitHeight + 24, parent.height - 56)
        radius: 8
        color: Theme.raised
        border.color: Theme.border
        z: 10
        LText {
            id: detailsText
            anchors.fill: parent
            anchors.margins: 12
            text: root.controller.importDetails
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            font.pixelSize: 12
        }
        MouseArea {
            anchors.fill: parent
            onClicked: details.visible = false
        }
    }

    // Presentation import details, shown when the summary is clicked.
    Rectangle {
        id: deckDetails
        objectName: "deckDetails"
        visible: false
        anchors.right: parent.right
        anchors.rightMargin: 16
        y: 44
        width: Math.min(560, parent.width - 32)
        height: Math.min(deckDetailsText.implicitHeight + 24, parent.height - 56)
        radius: 8
        color: Theme.raised
        border.color: Theme.border
        z: 10
        LText {
            id: deckDetailsText
            anchors.fill: parent
            anchors.margins: 12
            text: root.controller.deckDetails
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            font.pixelSize: 12
        }
        MouseArea {
            anchors.fill: parent
            onClicked: deckDetails.visible = false
        }
    }

    // Dialogs are created only when used.
    Loader {
        id: fileDialog
        active: false
        sourceComponent: FileDialog {
            title: qsTr("Import songs")
            fileMode: FileDialog.OpenFiles
            nameFilters: [qsTr("Songs and libraries (*.txt *.docx *.doc *.odt *.rtf *.xml *.pro6 *.pro5 *.usr *.sng *.csv *.json *.wow-song *.wsg songs.sqlite Songs.db)"),
                          qsTr("OpenLP library (songs.sqlite)"), qsTr("EasyWorship library (Songs.db)"),
                          qsTr("ProPresenter 5 and 6 (*.pro6 *.pro5)"),
                          qsTr("OpenSong (*.xml *)"), qsTr("SongSelect (*.usr *.txt)"), qsTr("SongBeamer (*.sng)"),
                          qsTr("ZionWorx (*.csv)"), qsTr("VideoPsalm (*.json)"), qsTr("Words of Worship (*.wow-song *.wsg)"),
                          qsTr("All files (*)")]
            Component.onCompleted: open()
            onAccepted: {
                root.controller.importSongs(selectedFiles)
                fileDialog.active = false
            }
            onRejected: fileDialog.active = false
        }
    }
    Loader {
        id: mediaDialog
        active: false
        sourceComponent: FileDialog {
            title: qsTr("Import videos and pictures")
            fileMode: FileDialog.OpenFiles
            nameFilters: [qsTr("Videos, pictures and audio (*.mp4 *.m4v *.mov *.webm *.mkv *.avi *.mpg *.mpeg *.wmv *.png *.jpg *.jpeg *.bmp *.gif *.webp *.mp3 *.wav *.m4a *.aac *.ogg *.oga *.flac *.opus *.wma)"),
                          qsTr("All files (*)")]
            Component.onCompleted: open()
            onAccepted: {
                root.controller.importMedia(selectedFiles)
                mediaDialog.active = false
            }
            onRejected: mediaDialog.active = false
        }
    }
    Loader {
        id: deckDialog
        active: false
        sourceComponent: FileDialog {
            title: qsTr("Import presentations")
            fileMode: FileDialog.OpenFiles
            nameFilters: [qsTr("Presentations (*.pptx *.ppsx *.ppt *.pps *.odp *.pdf)"), qsTr("All files (*)")]
            Component.onCompleted: open()
            onAccepted: {
                root.controller.importPresentations(selectedFiles)
                deckDialog.active = false
            }
            onRejected: deckDialog.active = false
        }
    }
    Loader {
        id: folderDialog
        active: false
        sourceComponent: FolderDialog {
            title: qsTr("Import every song in a folder")
            Component.onCompleted: open()
            onAccepted: {
                root.controller.importSongs([selectedFolder])
                folderDialog.active = false
            }
            onRejected: folderDialog.active = false
        }
    }
}
