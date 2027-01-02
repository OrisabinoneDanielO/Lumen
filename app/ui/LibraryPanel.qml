import QtQuick
import QtQuick.Controls.Basic as Basic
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
    readonly property var openMenus: [details, deckDetails, addMenu, songMenu, mediaMenu, cardMenu, easyWorship].filter(m => m.visible)
    function closeMenus() {
        const open = openMenus.length > 0
        details.visible = false
        deckDetails.visible = false
        addMenu.visible = false
        songMenu.visible = false
        mediaMenu.visible = false
        easyWorship.visible = false
        cardMenu.visible = false
        return open
    }
    Connections {
        target: root.controller
        function onImportFinished() { details.visible = true }
    }
    // The library item preview sits beside the table: a click then only
    // previews there (Preview and Live stay as they are); double-click or
    // Enter sends it on. Without it, a click shows the item in the slide grid.
    property bool previewOnly: false
    // Classic (the preview beside the table): the song
    // buttons are not a bar above the table but a "+" menu and a "⋯" menu in
    // the bar under it (and a right-click menu on the rows).
    readonly property bool compactActions: previewOnly
    // The Media tab's bar is always one line, so the pictures keep their room:
    // when all of it does not fit beside the tabs, the rest is in its "⋯"
    // menu. (Measured from implicit widths, which hiding does not change.)
    readonly property bool mediaFold: mediaFullWidth > libraryHeader.width - tabRow.width - 16
    readonly property real mediaFullWidth: {
        const rowWidth = row => {
            let sum = -row.spacing
            for (let i = 0; i < row.children.length; ++i)
                if (row.children[i].implicitWidth > 0)
                    sum += row.children[i].implicitWidth + row.spacing
            return sum
        }
        const parts = [toPlanButton.implicitWidth, asBackgroundButton.implicitWidth, forSongsButton.implicitWidth,
                       forScripturesButton.implicitWidth, rowWidth(fitRow), cameraButton.implicitWidth,
                       logoButton.implicitWidth, removeButton.implicitWidth, rowWidth(cardSizeRow),
                       importButton.implicitWidth]
        if (controller.shownIsVideo)
            parts.push(rowWidth(videoEndRow))
        if (controller.logoMedia !== "")
            parts.push(resetLogoButton.implicitWidth)
        if (controller.mediaSummary !== "")
            parts.push(Math.min(mediaSummaryText.implicitWidth, 260))
        return parts.reduce((sum, w) => sum + w, 0) + (parts.length - 1) * libraryActions.spacing
    }
    onMediaFoldChanged: mediaMenu.visible = false
    onPageChanged: mediaMenu.visible = false
    // The media card or presentation chosen: with the preview panel, the one
    // previewed there (a click changes nothing else); otherwise the selected one.
    readonly property var shownPreview: controller.libraryPreview
    readonly property int mediaRow: previewOnly ? (shownPreview && shownPreview.kind === "media" ? shownPreview.row : -1)
                                                : controller.selectedMedia
    readonly property int deckRow: previewOnly ? (shownPreview && shownPreview.kind === "deck" ? shownPreview.row : -1)
                                               : controller.selectedDeck    // The collections as a sidebar left of the table (wide library), else the
    // button bar.
    readonly property bool sidebarShown: width >= 760
    property int sidebarWidth: 150
    property bool collectionsOpen: true // the COLLECTIONS group in the Songs sidebar
    // Enter in the Songs tab: the chosen song goes on (as a double-click).
    function activateChosen() {
        if (page === 0 && controller.chosenSong >= 0)
            return controller.playSong(controller.chosenSong)
        if (page === 2 && mediaRow >= 0)
            return controller.playMedia(mediaRow)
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
        signal contextRequested(real x, real y, bool keyboard)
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
            font.pixelSize: Theme.fontCaption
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
        ContextArea {
            onRequested: (x, y, keyboard) => card.contextRequested(x, y, keyboard)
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
        signal contextRequested(real x, real y, bool keyboard) // the menu, in the row's own coordinates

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
                    font.pixelSize: Theme.fontCaption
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
        ContextArea {
            enabled: !tableRow.header
            onRequested: (x, y, keyboard) => tableRow.contextRequested(x, y, keyboard)
        }
    }

    component MenuEntry: ContextMenuEntry {}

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
                            color: Theme.accent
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
                    font.pixelSize: Theme.fontCaption
                    color: Theme.textMuted
                    MouseArea {
                        anchors.fill: parent
                        enabled: root.controller.importReport !== ""
                        cursorShape: Qt.PointingHandCursor
                        onClicked: details.visible = !details.visible
                    }
                }
                LText {
                    id: mediaSummaryText
                    objectName: "mediaSummary"
                    width: Math.min(implicitWidth, 260)
                    height: 32
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    visible: text !== "" && root.page === 2 && !root.mediaFold
                    text: root.controller.mediaSummary
                    font.pixelSize: Theme.fontCaption
                    color: Theme.textMuted
                }
                LButton {
                    id: toPlanButton
                    objectName: "mediaToPlan"
                    visible: root.page === 2
                    text: qsTr("Add to plan")
                    enabled: root.mediaRow >= 0
                    onClicked: root.controller.addMediaToPlan(root.mediaRow)
                }
                LButton {
                    id: asBackgroundButton
                    objectName: "useAsBackground"
                    visible: root.page === 2
                    text: qsTr("Use as background")
                    enabled: root.mediaRow >= 0
                    onClicked: root.controller.useAsBackground(root.mediaRow)
                }
                // The picture or video behind every song, or every passage
                // (songs with their own keep theirs).
                LButton {
                    id: forSongsButton
                    objectName: root.mediaFold ? "" : "useForAllSongs"
                    visible: root.page === 2 && !root.mediaFold
                    text: qsTr("For all songs")
                    enabled: root.mediaRow >= 0
                    onClicked: root.controller.useForAllSongs(root.mediaRow)
                }
                LButton {
                    id: forScripturesButton
                    objectName: root.mediaFold ? "" : "useForAllScriptures"
                    visible: root.page === 2 && !root.mediaFold
                    text: qsTr("For all scriptures")
                    enabled: root.mediaRow >= 0
                    onClicked: root.controller.useForAllScriptures(root.mediaRow)
                }
                // The video chosen: when it ends, stop on its last frame or play
                // again (kept with the video, as above the slides).
                Row {
                    id: videoEndRow
                    objectName: "mediaVideoEnd"
                    visible: root.page === 2 && root.controller.shownIsVideo
                    spacing: 4
                    LText {
                        height: 32
                        verticalAlignment: Text.AlignVCenter
                        visible: !root.mediaFold
                        text: qsTr("When it ends:")
                        font.pixelSize: Theme.fontCaption
                        color: Theme.textMuted
                    }
                    LButton {
                        objectName: "mediaVideoOnce"
                        text: qsTr("Play once")
                        variant: root.controller.shownVideoLoops ? "default" : "primary"
                        onClicked: root.controller.shownVideoLoops = false
                    }
                    LButton {
                        objectName: "mediaVideoLoop"
                        text: qsTr("Loop")
                        variant: root.controller.shownVideoLoops ? "primary" : "default"
                        onClicked: root.controller.shownVideoLoops = true
                    }
                }
                // A picture or video: how it fills the screen (kept with it).
                Row {
                    id: fitRow
                    objectName: "mediaTabSize"
                    visible: root.page === 2 && root.controller.shownMediaFit !== ""
                    spacing: 4
                    LText {
                        height: 32
                        verticalAlignment: Text.AlignVCenter
                        rightPadding: 2
                        visible: !root.mediaFold
                        text: qsTr("Size:")
                        font.pixelSize: Theme.fontCaption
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
                            onClicked: root.controller.shownMediaFit = modelData.key
                        }
                    }
                }
                // A live camera behind the slides.
                LButton {
                    id: cameraButton
                    objectName: "cameraButton"
                    visible: root.page === 2
                    text: qsTr("Camera ▾")
                    variant: cameraChooser.visible ? "primary" : "default"
                    onClicked: cameraChooser.toggle()
                }
                // The Logo (F6): this picture or video instead of Lumen's own.
                LButton {
                    id: logoButton
                    objectName: root.mediaFold ? "" : "useAsLogo"
                    visible: root.page === 2 && !root.mediaFold
                    text: qsTr("Use as logo")
                    enabled: root.mediaRow >= 0
                    onClicked: root.controller.useAsLogo(root.mediaRow)
                }
                LButton {
                    id: resetLogoButton
                    objectName: root.mediaFold ? "" : "resetLogo"
                    visible: root.page === 2 && !root.mediaFold && root.controller.logoMedia !== ""
                    text: qsTr("Reset logo")
                    onClicked: root.controller.resetLogo()
                }
                // Out of the library (and its plans); the file stays on disk.
                RemoveButton {
                    id: removeButton
                    objectName: root.mediaFold ? "" : "removeMedia"
                    visible: root.page === 2 && !root.mediaFold
                    implicitHeight: 32
                    enabled: root.mediaRow >= 0
                    onConfirmed: root.controller.removeMedia(root.mediaRow)
                }
                // Card size for videos, pictures and presentations.
                Row {
                    id: cardSizeRow
                    objectName: root.mediaFold && root.page === 2 ? "" : "mediaSizeRow"
                    visible: (root.page === 2 && !root.mediaFold) || root.page === 3
                    spacing: 4
                    Repeater {
                        model: [{ w: 120, t: qsTr("S") }, { w: 168, t: qsTr("M") }, { w: 230, t: qsTr("L") }, { w: 300, t: qsTr("XL") }]
                        delegate: LButton {
                            required property var modelData
                            objectName: root.mediaFold && root.page === 2 ? "" : "mediaSize-" + modelData.t
                            text: modelData.t
                            variant: root.controller.mediaTileWidth === modelData.w ? "primary" : "default"
                            onClicked: root.controller.mediaTileWidth = modelData.w
                        }
                    }
                }
                LButton {
                    id: importButton
                    objectName: "importMedia"
                    visible: root.page === 2
                    text: qsTr("Import…")
                    tip: qsTr("Add videos and pictures from this computer")
                    onClicked: mediaDialog.active = true
                }
                LButton {
                    id: mediaMoreButton
                    objectName: "mediaMoreButton"
                    visible: root.page === 2 && root.mediaFold
                    text: "⋯"
                    Accessible.name: qsTr("More media actions")
                    tip: qsTr("More media actions")
                    variant: mediaMenu.visible ? "primary" : "default"
                    fontSize: 15
                    onClicked: mediaMenu.popupAbove(mediaMoreButton)
                }
                LText {
                    objectName: "deckSummary"
                    width: Math.min(implicitWidth, 260)
                    height: 32
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                    visible: text !== "" && root.page === 3
                    text: root.controller.deckSummary
                    font.pixelSize: Theme.fontCaption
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
                    text: qsTr("Add to plan")
                    enabled: root.deckRow >= 0
                    onClicked: root.controller.addDeckToPlan(root.deckRow)
                }
                LButton {
                    objectName: "importDecks"
                    visible: root.page === 3
                    text: root.controller.decksBusy ? qsTr("Importing…") : qsTr("Import presentation…")
                    opacity: root.controller.decksBusy ? 0.5 : 1.0
                    onClicked: if (!root.controller.decksBusy) deckDialog.active = true
                }
                LButton {
                    objectName: root.compactActions ? "" : "addToPlan"
                    visible: root.controller.libraryAvailable && root.page === 0 && !root.compactActions
                    text: qsTr("Add to plan")
                    enabled: root.controller.chosenSong >= 0
                    onClicked: root.controller.addSongToPlan(root.controller.chosenSong)
                }
                LButton {
                    objectName: root.compactActions ? "" : "importSongs"
                    visible: root.controller.libraryAvailable && root.page === 0 && !root.compactActions
                    text: qsTr("Import songs…")
                    onClicked: fileDialog.active = true
                }
                LButton {
                    objectName: root.compactActions ? "" : "importFolder"
                    visible: root.controller.libraryAvailable && root.page === 0 && !root.compactActions
                    text: qsTr("Import folder…")
                    onClicked: folderDialog.active = true
                }
                LText {
                    leftPadding: 8
                    height: 32
                    verticalAlignment: Text.AlignVCenter
                    visible: root.page === 0 && root.width >= 1100
                    text: qsTr("Search")
                    font.pixelSize: Theme.fontCaption
                    color: Theme.textMuted
                }
                SearchField {
                    id: search
                    objectName: "librarySearch"
                    width: root.width < 1100 ? 190 : implicitWidth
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
                font.pixelSize: Theme.fontCaption
                color: Theme.textMuted
            }
            LButton {
                size: "small"
                objectName: "matchScripture"
                visible: parent.reference
                text: qsTr("Bible: %1").arg(search.text)
                radius: 13
                onClicked: { root.scripture.previewTyped(search.text); root.picked() }
            }
            Repeater {
                model: root.controller.otherMatches
                delegate: LButton {
                    size: "small"
                    required property var modelData
                    required property int index
                    objectName: "match-" + index
                    text: (modelData.kind === "media" ? qsTr("Media: %1") : qsTr("Presentation: %1")).arg(modelData.title)
                    radius: 13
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
                    font.pixelSize: Theme.fontCaption
                    color: Theme.textMuted
                }
                // Advanced: a camera Live on the Media layer. Off by default.
                LButton {
                    size: "small"
                    objectName: "liveCameraToggle"
                    text: root.controller.liveCameraInput ? qsTr("Live camera input: on") : qsTr("Live camera input: off")
                    variant: root.controller.liveCameraInput ? "primary" : "default"
                    radius: 13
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
                    font.pixelSize: Theme.fontCaption
                    color: Theme.textMuted
                }
                LButton {
                    size: "small"
                    objectName: "liveCameraStop"
                    visible: root.controller.liveCameraInput && root.controller.liveCameraShown
                    text: qsTr("Stop live camera")
                    variant: "primary"
                    radius: 13
                    onClicked: root.controller.stopCameraLive()
                }
                LButton {
                    size: "small"
                    objectName: "cameraStopInChooser"
                    visible: root.controller.cameraBackground
                    text: qsTr("Stop camera")
                    variant: "primary"
                    radius: 13
                    onClicked: root.controller.stopCamera()
                }
                Repeater {
                    model: cameraChooser.names
                    delegate: LButton {
                        size: "small"
                        required property string modelData
                        objectName: "cameraDevice-" + modelData
                        text: qsTr("Show %1 as background").arg(modelData)
                        radius: 13
                        onClicked: {
                            root.controller.useCameraAsBackground(modelData)
                            cameraChooser.shown = false
                        }
                    }
                }
                Repeater {
                    model: root.controller.liveCameraInput ? cameraChooser.names : []
                    delegate: LButton {
                        size: "small"
                        required property string modelData
                        objectName: "cameraLive-" + modelData
                        text: qsTr("Show %1 live").arg(modelData)
                        radius: 13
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
                    size: "small"
                    objectName: "streamShow"
                    text: qsTr("Show network camera")
                    enabled: streamAddress.text.trim() !== ""
                    radius: 13
                    onClicked: if (root.controller.useStreamAsBackground(streamAddress.text)) cameraChooser.shown = false
                }
                Repeater {
                    model: root.controller.recentStreams
                    delegate: LButton {
                        size: "small"
                        required property string modelData
                        text: modelData
                        variant: "ghost"
                        radius: 13
                        onClicked: if (root.controller.useStreamAsBackground(modelData)) cameraChooser.shown = false
                    }
                }
                LText {
                    objectName: "streamProblem"
                    visible: root.controller.streamProblem !== ""
                    height: 26
                    verticalAlignment: Text.AlignVCenter
                    text: root.controller.streamProblem
                    font.pixelSize: Theme.fontCaption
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
            visible: root.page === 0 && root.controller.libraryAvailable && (!root.compactActions || !root.sidebarShown)
            spacing: 6
            LButton {
                size: "small"
                objectName: root.sidebarShown ? "collectionBarAll" : "collection-all"
                visible: !root.sidebarShown
                text: qsTr("All songs")
                variant: root.controller.songCollection === "" ? "primary" : "default"
                radius: 13
                onClicked: root.controller.songCollection = ""
            }
            Repeater {
                model: root.controller.songCollections
                delegate: LButton {
                    size: "small"
                    required property string modelData
                    objectName: (root.sidebarShown ? "collectionBar-" : "collection-") + modelData
                    visible: !root.sidebarShown
                    text: modelData
                    variant: root.controller.songCollection === modelData ? "primary" : "default"
                    radius: 13
                    onClicked: root.controller.songCollection = modelData
                }
            }
            LButton {
                size: "small"
                objectName: root.compactActions ? "" : "findReplaceButton"
                visible: !root.compactActions
                text: qsTr("Find & replace…")
                variant: findReplace.shown ? "primary" : "ghost"
                radius: 13
                onClicked: findReplace.shown = !findReplace.shown
            }
            LButton {
                size: "small"
                objectName: root.compactActions ? "" : "secondLanguageButton"
                visible: !root.compactActions
                text: qsTr("Second language…")
                variant: pairEditor.shown ? "primary" : "ghost"
                enabled: root.controller.chosenSong >= 0
                radius: 13
                onClicked: pairEditor.toggle()
            }
            LButton {
                size: "small"
                objectName: root.compactActions ? "" : "findEasyWorship"
                visible: !root.compactActions
                text: qsTr("From EasyWorship…")
                variant: easyWorship.visible ? "primary" : "ghost"
                radius: 13
                onClicked: easyWorship.visible ? easyWorship.visible = false : easyWorship.openFinder()
            }
            LButton {
                size: "small"
                objectName: root.compactActions ? "" : "newSongButton"
                visible: !root.compactActions
                text: qsTr("New song…")
                radius: 13
                onClicked: root.controller.songWords.openNew()
            }
            LButton {
                size: "small"
                objectName: root.compactActions ? "" : "editWordsButton"
                visible: !root.compactActions
                text: qsTr("Edit words…")
                enabled: root.controller.chosenSong >= 0
                radius: 13
                onClicked: root.controller.songWords.openSong(root.controller.chosenSong)
            }
            LButton {
                size: "small"
                objectName: root.compactActions ? "" : "songCollectionsButton"
                visible: !root.compactActions
                text: qsTr("Collections for this song…")
                variant: collectionEditor.visible ? "primary" : "ghost"
                enabled: root.controller.chosenSong >= 0
                radius: 13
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
                        size: "small"
                        id: matchCase
                        objectName: "findMatchCase"
                        property bool checked: false
                        text: qsTr("Match case")
                        variant: checked ? "primary" : "default"
                        onClicked: { checked = !checked; findReplace.find() }
                    }
                    LButton {
                        size: "small"
                        id: wholeWords
                        objectName: "findWholeWords"
                        property bool checked: true
                        text: qsTr("Whole words")
                        variant: checked ? "primary" : "default"
                        onClicked: { checked = !checked; findReplace.find() }
                    }
                    LText {
                        Layout.fillWidth: true
                        text: findReplace.summary
                        font.pixelSize: Theme.fontCaption
                        color: Theme.textMuted
                    }
                    LButton {
                        size: "small"
                        objectName: "findGo"
                        text: qsTr("Find")
                        onClicked: findReplace.find()
                    }
                    LButton {
                        size: "small"
                        objectName: "replaceGo"
                        text: qsTr("Replace in %1").arg(findReplace.chosen.length)
                        variant: "primary"
                        enabled: findReplace.chosen.length > 0 && findText.text !== ""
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
                            font.pixelSize: Theme.fontCaption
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
                        font.pixelSize: Theme.fontCaption
                    }
                    LButton {
                        size: "small"
                        objectName: "pairRemove"
                        visible: pairEditor.current !== ""
                        text: qsTr("On its own")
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
                            size: "small"
                            required property var modelData
                            required property int index
                            objectName: "pairChoice-" + index
                            text: modelData.title
                            radius: 13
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
                LText {
                    objectName: "collectionHint"
                    visible: root.controller.chosenSong < 0
                    height: 26
                    verticalAlignment: Text.AlignVCenter
                    text: qsTr("Choose a song first: a new collection starts with it.")
                    font.pixelSize: Theme.fontCaption
                    color: Theme.textMuted
                }
                Repeater {
                    model: root.controller.songCollections
                    delegate: LButton {
                        size: "small"
                        required property string modelData
                        readonly property bool inIt: collectionEditor.current.indexOf(modelData) >= 0
                        objectName: "inCollection-" + modelData
                        text: (inIt ? "✓ " : "+ ") + modelData
                        variant: inIt ? "primary" : "default"
                        radius: 13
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
                            property bool addable: false // a "+" at the right of a heading
                            property int indent: 0
                            property int count: -1 // shown at the right when 0 or more
                            property int arrow: 0  // 1 open, -1 closed: a ▾ / ▸ before the name
                            signal activated()
                            signal headingClicked()
                            signal addClicked()
                            width: parent ? parent.width : 0
                            height: 28
                            radius: 6
                            color: current ? Theme.rowSelected : sideMouse.containsMouse && !heading ? Theme.raised : "transparent"
                            Accessible.role: Accessible.Button
                            Accessible.name: text
                            LText {
                                anchors.fill: parent
                                anchors.leftMargin: 8 + side.indent
                                anchors.rightMargin: side.count >= 0 ? 40 : 6
                                verticalAlignment: Text.AlignVCenter
                                text: (side.arrow > 0 ? "▾ " : side.arrow < 0 ? "▸ " : "") + side.text
                                elide: Text.ElideRight
                                font.pixelSize: Theme.fontCaption
                                font.weight: side.heading || side.current ? Font.DemiBold : Font.Normal
                                color: side.heading ? Theme.textMuted : Theme.text
                            }
                            LText {
                                objectName: side.count >= 0 ? "count-" + side.text : ""
                                visible: side.count >= 0
                                anchors.right: parent.right
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                text: side.count
                                font.pixelSize: Theme.fontCaption
                                color: Theme.textMuted
                            }
                            LText {
                                objectName: side.addable ? "collectionAdd" : ""
                                visible: side.addable
                                anchors.right: parent.right
                                anchors.rightMargin: 4
                                anchors.verticalCenter: parent.verticalCenter
                                width: 22
                                horizontalAlignment: Text.AlignHCenter
                                text: "+"
                                font.pixelSize: 16
                                color: addMouse.containsMouse ? Theme.text : Theme.textMuted
                                Accessible.role: Accessible.Button
                                Accessible.name: qsTr("New collection")
                                Loader {
                                    active: addMouse.containsMouse
                                    anchors.fill: parent
                                    sourceComponent: LToolTip { text: qsTr("New collection") }
                                }
                                MouseArea {
                                    id: addMouse
                                    anchors.fill: parent
                                    anchors.margins: -4
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: side.addClicked()
                                }
                            }
                            MouseArea {
                                id: sideMouse
                                anchors.fill: parent
                                anchors.rightMargin: side.addable ? 30 : 0 // the + is its own button
                                hoverEnabled: true
                                cursorShape: side.heading && !side.arrow ? Qt.ArrowCursor : Qt.PointingHandCursor
                                onClicked: side.heading ? side.headingClicked() : side.activated()
                            }
                        }
                        SideItem {
                            objectName: "sidebarSongsHeading"
                            heading: true
                            text: qsTr("Songs").toUpperCase()
                        }
                        SideItem {
                            objectName: root.sidebarShown ? "collection-all" : "sidebarAll"
                            indent: 10
                            text: qsTr("All songs")
                            count: root.controller.songTotal >= 0 ? root.controller.songTotal : -1
                            current: root.controller.songCollection === ""
                            onActivated: root.controller.songCollection = ""
                        }
                        SideItem {
                            objectName: "sidebarCollectionsHeading"
                            heading: true
                            addable: true
                            arrow: root.collectionsOpen ? 1 : -1
                            onHeadingClicked: root.collectionsOpen = !root.collectionsOpen
                            text: qsTr("Collections").toUpperCase()
                            // New collection: name it in the box that opens
                            // (it holds the chosen song).
                            onAddClicked: collectionEditor.toggle()
                        }
                        Repeater {
                            model: root.collectionsOpen ? root.controller.songCollections : []
                            delegate: SideItem {
                                required property string modelData
                                count: root.controller.collectionCounts[modelData] ?? 0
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

                // The header stays above the rows (a ListView header scrolled
                // out of sight on the first fill of the list).
                TableRow {
                    objectName: "songHeader"
                    Layout.fillWidth: true
                    Layout.preferredHeight: 34
                    header: true
                    visible: root.controller.libraryAvailable
                    cells: [qsTr("Title"), qsTr("Author"), qsTr("Copyright"), qsTr("Default key")]
                    sortColumn: root.controller.songSortColumn
                    sortDescending: root.controller.songSortDescending
                    onHeaderClicked: column => root.controller.sortSongsBy(column)
                    Rectangle {
                        anchors.bottom: parent.bottom
                        width: parent.width
                        height: 1
                        color: Theme.border
                    }
                }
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
                    delegate: TableRow {
                        id: songRow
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
                        onContextRequested: (x, y, keyboard) => {
                            root.picked()
                            if (root.previewOnly)
                                root.controller.previewLibraryItem("song", index)
                            else
                                root.controller.showSong(index)
                            songMenu.popup(songRow, x, y, keyboard)
                        }
                    }
                }
                // Under the table: "N of M songs" and, in Classic, the small
                // "+" (new, import) and "⋯" (the chosen song's actions) buttons.
                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 4
                    spacing: 6
                    visible: root.controller.libraryAvailable
                    LText {
                        objectName: "songCount"
                        Layout.fillWidth: true
                        text: qsTr("%1 of %2 songs").arg(root.controller.songs.count).arg(root.controller.songTotal)
                        font.pixelSize: Theme.fontCaption
                        color: Theme.textMuted
                    }
                    LButton {
                        size: "small"
                        id: addButton
                        objectName: "libraryAddButton"
                        visible: root.compactActions
                        text: "+"
                        Accessible.name: qsTr("New song or import")
                        tip: qsTr("New song or import")
                        variant: addMenu.visible ? "primary" : "default"
                        implicitWidth: 30
                        fontSize: 15
                        onClicked: { songMenu.close(); addMenu.popupAbove(addButton) }
                    }
                    LButton {
                        size: "small"
                        id: moreButton
                        objectName: "libraryMoreButton"
                        visible: root.compactActions
                        text: "⋯"
                        Accessible.name: qsTr("Actions for the chosen song")
                        tip: qsTr("Actions for the chosen song")
                        variant: songMenu.visible ? "primary" : "default"
                        implicitWidth: 30
                        fontSize: 15
                        onClicked: { addMenu.close(); songMenu.popupAbove(moreButton) }
                    }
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
                    id: mediaRepeater
                    model: root.controller.media
                    delegate: Card {
                        id: mediaCard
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
                        selected: index === root.mediaRow
                        // Click: in Preview. Double-click: on the screen now.
                        // Pointed at: the output opens it already, so it
                        // starts at once when it goes live.
                        onClicked: {
                            root.picked()
                            if (!root.previewOnly)
                                root.controller.showMedia(index)
                            root.controller.previewLibraryItem("media", index)
                        }
                        onDoubleClicked: root.controller.playMedia(index)
                        onHovered: root.controller.preloadMedia(index)
                        onContextRequested: (x, y, keyboard) => root.openMediaMenu(mediaCard, x, y, keyboard)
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
                    id: deckRepeater
                    model: root.controller.decks
                    delegate: Card {
                        id: deckCard
                        required property int index
                        required title
                        required thumbnail
                        required property int slides
                        objectName: "deckCard-" + index
                        dragSource: "deck"
                        dragRow: index
                        badge: slides === 1 ? qsTr("1 slide") : qsTr("%1 slides").arg(slides)
                        selected: index === root.deckRow
                        onClicked: {
                            root.picked()
                            if (!root.previewOnly)
                                root.controller.showDeck(index)
                            root.controller.previewLibraryItem("deck", index)
                        }
                        onContextRequested: (x, y, keyboard) => root.openDeckMenu(deckCard, x, y, keyboard)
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

    // A right-click (or the Menu key) on a video or picture card: it is
    // chosen, as by a click, and its menu opens.
    function openMediaMenu(card, x, y, keyboard) {
        const row = card.index
        const kind = card.kind
        root.picked()
        if (!root.previewOnly)
            root.controller.showMedia(row)
        root.controller.previewLibraryItem("media", row)
        const show = root.controller.mode === "show"
        const picture = kind !== "audio"
        cardMenu.popup(card, x, y, keyboard, [
            { name: "cardShow", text: qsTr("Show live"), visible: show,
              run: () => root.controller.playMedia(row) },
            { name: "cardAddToPlan", text: qsTr("Add to plan"), run: () => root.controller.addMediaToPlan(row) },
            { name: "cardAsBackground", text: qsTr("Use as background"), visible: show && picture,
              run: () => root.controller.useAsBackground(row) },
            { name: "cardForAllSongs", text: qsTr("For all songs"), visible: picture,
              run: () => root.controller.useForAllSongs(row) },
            { name: "cardForAllScriptures", text: qsTr("For all scriptures"), visible: picture,
              run: () => root.controller.useForAllScriptures(row) },
            { name: "cardAsLogo", text: qsTr("Use as logo"), visible: picture,
              run: () => root.controller.useAsLogo(row) },
            { name: "cardResetLogo", text: qsTr("Reset logo"), visible: root.controller.logoMedia !== "",
              run: () => root.controller.resetLogo() },
            { name: "cardRemove", text: qsTr("Remove"), danger: true, confirm: true,
              run: () => root.controller.removeMedia(row) }
        ])
    }
    function openDeckMenu(card, x, y, keyboard) {
        const row = card.index
        root.picked()
        if (!root.previewOnly)
            root.controller.showDeck(row)
        root.controller.previewLibraryItem("deck", row)
        cardMenu.popup(card, x, y, keyboard, [
            { name: "deckShow", text: qsTr("Show live"), visible: root.controller.mode === "show",
              run: () => { if (root.controller.showDeck(row)) root.controller.goLive(0) } },
            { name: "deckMenuToPlan", text: qsTr("Add to plan"), run: () => root.controller.addDeckToPlan(row) }
        ])
    }
    // The Menu key: the menu of the chosen song or card.
    function openChosenMenu() {
        if (page === 0) {
            if (controller.chosenSong >= 0) {
                songTable.positionViewAtIndex(controller.chosenSong, ListView.Contain)
                songTable.forceLayout()
            }
            const row = songTable.itemAtIndex(controller.chosenSong)
            if (row)
                songMenu.popup(row, Math.min(24, row.width / 2), row.height / 2, true)
        } else if (page === 2) {
            const card = mediaRepeater.itemAt(mediaRow)
            if (card)
                openMediaMenu(card, 24, card.height / 2, true)
        } else if (page === 3) {
            const card = deckRepeater.itemAt(deckRow)
            if (card)
                openDeckMenu(card, 24, card.height / 2, true)
        }
    }
    // The Delete key on the chosen song: its menu, with Remove song asking
    // "Sure?" (Enter, a click or Delete again removes it).
    function askRemoveChosen() {
        if (!visible || page !== 0 || controller.mode !== "show" || controller.chosenSong < 0)
            return false
        openChosenMenu()
        if (!songMenu.visible)
            return false
        removeSongEntry.armed = true
        removeSongEntry.forceActiveFocus(Qt.TabFocusReason)
        return true
    }
    ContextMenu {
        id: cardMenu
        objectName: "libraryCardMenu"
    }

    // The Media tab's "⋯" (narrow windows).
    ContextMenu {
        id: mediaMenu
        objectName: "libraryMediaMenu"
        width: 220
        MenuEntry {
            objectName: root.mediaFold ? "useForAllSongs" : ""
            text: qsTr("For all songs")
            enabled: root.mediaRow >= 0
            onTriggered: { mediaMenu.visible = false; root.controller.useForAllSongs(root.mediaRow) }
        }
        MenuEntry {
            objectName: root.mediaFold ? "useForAllScriptures" : ""
            text: qsTr("For all scriptures")
            enabled: root.mediaRow >= 0
            onTriggered: { mediaMenu.visible = false; root.controller.useForAllScriptures(root.mediaRow) }
        }
        MenuEntry {
            objectName: root.mediaFold ? "useAsLogo" : ""
            text: qsTr("Use as logo")
            enabled: root.mediaRow >= 0
            onTriggered: { mediaMenu.visible = false; root.controller.useAsLogo(root.mediaRow) }
        }
        MenuEntry {
            objectName: root.mediaFold ? "resetLogo" : ""
            visible: root.controller.logoMedia !== ""
            text: qsTr("Reset logo")
            onTriggered: { mediaMenu.visible = false; root.controller.resetLogo() }
        }
        Row {
            objectName: root.mediaFold ? "mediaSizeRow" : ""
            spacing: 4
            Repeater {
                model: [{ w: 120, t: qsTr("S") }, { w: 168, t: qsTr("M") }, { w: 230, t: qsTr("L") }, { w: 300, t: qsTr("XL") }]
                delegate: LButton {
                    required property var modelData
                    size: "small"
                    objectName: root.mediaFold ? "mediaSize-" + modelData.t : ""
                    text: modelData.t
                    variant: root.controller.mediaTileWidth === modelData.w ? "primary" : "default"
                    onClicked: root.controller.mediaTileWidth = modelData.w
                }
            }
        }
        RemoveButton {
            objectName: root.mediaFold ? "removeMedia" : ""
            enabled: root.mediaRow >= 0
            onConfirmed: { mediaMenu.visible = false; root.controller.removeMedia(root.mediaRow) }
        }
    }

    // "+": a new song or an import.
    ContextMenu {
        id: addMenu
        objectName: "libraryAddMenu"
        width: 190
        MenuEntry {
            objectName: root.compactActions ? "newSongButton" : ""
            text: qsTr("New song…")
            onTriggered: { addMenu.visible = false; root.controller.songWords.openNew() }
        }
        MenuEntry {
            objectName: root.compactActions ? "importSongs" : ""
            text: qsTr("Import songs…")
            onTriggered: { addMenu.visible = false; fileDialog.active = true }
        }
        MenuEntry {
            objectName: root.compactActions ? "importFolder" : ""
            text: qsTr("Import folder…")
            onTriggered: { addMenu.visible = false; folderDialog.active = true }
        }
        MenuEntry {
            objectName: root.compactActions ? "findEasyWorship" : ""
            text: qsTr("From EasyWorship…")
            onTriggered: { addMenu.visible = false; easyWorship.openFinder() }
        }
    }
    // "⋯" and a right-click on a row: what can be done with the chosen song.
    ContextMenu {
        id: songMenu
        objectName: "librarySongMenu"
        width: 230
        MenuEntry {
            objectName: "songShow"
            text: qsTr("Show live")
            visible: root.controller.mode === "show"
            enabled: root.controller.chosenSong >= 0
            onTriggered: { songMenu.visible = false; root.controller.playSong(root.controller.chosenSong) }
        }
        MenuEntry {
            objectName: root.compactActions ? "addToPlan" : ""
            text: qsTr("Add to plan")
            enabled: root.controller.chosenSong >= 0
            onTriggered: { songMenu.visible = false; root.controller.addSongToPlan(root.controller.chosenSong) }
        }
        MenuEntry {
            objectName: root.compactActions ? "editWordsButton" : ""
            text: qsTr("Edit words…")
            enabled: root.controller.chosenSong >= 0
            onTriggered: { songMenu.visible = false; root.controller.songWords.openSong(root.controller.chosenSong) }
        }
        MenuEntry {
            objectName: root.compactActions ? "secondLanguageButton" : ""
            text: qsTr("Second language…")
            enabled: root.controller.chosenSong >= 0
            onTriggered: { songMenu.visible = false; pairEditor.toggle() }
        }
        MenuEntry {
            objectName: root.compactActions ? "songCollectionsButton" : ""
            text: qsTr("Collections for this song…")
            enabled: root.controller.chosenSong >= 0
            onTriggered: { songMenu.visible = false; collectionEditor.toggle() }
        }
        MenuEntry {
            objectName: root.compactActions ? "findReplaceButton" : ""
            text: qsTr("Find & replace…")
            onTriggered: { songMenu.visible = false; findReplace.shown = !findReplace.shown }
        }
        MenuEntry {
            id: removeSongEntry
            objectName: "removeSong"
            text: qsTr("Remove song…")
            danger: true
            confirm: true
            visible: root.controller.mode === "show"
            enabled: root.controller.chosenSong >= 0
            onTriggered: { songMenu.close(); root.controller.removeSong(root.controller.chosenSong) }
            Keys.onDeletePressed: event => { if (!event.isAutoRepeat) activate() }
        }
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
        Flickable {
            anchors.fill: parent
            anchors.margins: 12
            clip: true
            contentWidth: width
            contentHeight: detailsText.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            Basic.ScrollBar.vertical: LScrollBar {}
            LText {
                id: detailsText
                objectName: "importReportText"
                width: parent.width - 10
                text: root.controller.importReport
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: Theme.fontCaption
            }
            MouseArea {
                width: parent.width - 10
                height: Math.max(detailsText.implicitHeight, details.height)
                onClicked: details.visible = false
            }
        }
    }

    // The EasyWorship libraries on this computer, or in a folder picked (a
    // copy brought from the church's Windows PC).
    GlassPopup {
        id: easyWorship
        objectName: "easyWorshipFinder"
        property var found: []
        function openFinder() {
            found = root.controller.findEasyWorship()
            visible = true
        }
        visible: false
        z: 20
        anchors.right: parent.right
        anchors.rightMargin: 16
        y: 44
        width: Math.min(460, parent.width - 32)
        height: Math.min(finderColumn.implicitHeight + 24, parent.height - 56)
        solidRadius: 8
        growFrom: Item.TopRight
        Flickable {
            anchors.fill: parent
            anchors.margins: 12
            clip: true
            contentWidth: width
            contentHeight: finderColumn.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            Basic.ScrollBar.vertical: LScrollBar {}
            Column {
                id: finderColumn
                width: parent.width - 10
                spacing: 6
                LText {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    font.pixelSize: Theme.fontCaption
                    text: easyWorship.found.length > 0
                          ? qsTr("Choose the EasyWorship library to import:")
                          : qsTr("No EasyWorship library found. Choose its folder (or a copy of the Softouch folder from the EasyWorship computer).")
                }
                Repeater {
                    model: easyWorship.found
                    delegate: MenuEntry {
                        required property var modelData
                        required property int index
                        objectName: "easyWorshipLibrary-" + index
                        text: qsTr("%1 · %n song(s)", "", modelData.songs).arg(modelData.profile)
                        onTriggered: {
                            easyWorship.visible = false
                            root.controller.importSongs([modelData.url])
                        }
                    }
                }
                LButton {
                    size: "small"
                    objectName: "easyWorshipFolder"
                    text: qsTr("Choose folder…")
                    onClicked: easyWorshipDialog.active = true
                }
            }
        }
    }
    Loader {
        id: easyWorshipDialog
        active: false
        sourceComponent: FolderDialog {
            title: qsTr("Find EasyWorship library")
            Component.onCompleted: open()
            onAccepted: {
                easyWorship.found = root.controller.findEasyWorship(selectedFolder)
                easyWorshipDialog.active = false
            }
            onRejected: easyWorshipDialog.active = false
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
            font.pixelSize: Theme.fontCaption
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
            nameFilters: [qsTr("Songs and libraries (*.txt *.docx *.doc *.odt *.rtf *.xml *.pro *.pro6 *.pro5 *.usr *.sng *.csv *.json *.wow-song *.wsg songs.sqlite Songs.db)"),
                          qsTr("OpenLP library (songs.sqlite)"), qsTr("EasyWorship library (Songs.db)"),
                          qsTr("ProPresenter (*.pro *.pro6 *.pro5)"),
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
