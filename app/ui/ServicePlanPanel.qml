import QtQuick
import QtQuick.Controls.Basic as Controls
import QtQuick.Dialogs
import QtQuick.Layouts

// Left column: the ordered items of today's service. Clicking an item shows
// its slides; it does not send anything live. The plan menu ("Plan") makes,
// opens, duplicates, exports and imports plans, adds headers, and makes or
// restores backups; right-clicking an item moves it, edits its notes or
// removes it. Every change is saved at once.
Rectangle {
    id: root

    required property QtObject controller
    signal itemClicked(int index)
    signal preServiceCheckRequested() // the pre-service check popover
    signal shareRequested() // batch 18: the Share popover
    signal remoteRequested() // batch 19: the Remote control popover
    signal screensRequested() // the Screens setup
    signal projectorsRequested() // the Projectors popover
    signal updatesRequested() // the Updates popover
    // "+ Add": "songs", "media" or "decks" (that library tab), "scripture".
    signal addRequested(string what)
    // What follows the pointer while dragging (Main.qml's DragGhost).
    property Item dragGhost: null
    property bool scriptureAvailable: true
    property QtObject language: null
    // Plan ▾ → Appearance: saved through this when given, else only Theme.mode.
    property QtObject appearance: null
    property QtObject extras: null // Settings (Show advanced options), or null
    property QtObject audioPlayer: null // the audio player strip, or null
    function chooseAppearance(mode) {
        if (appearance)
            appearance.mode = mode
        else
            Theme.mode = mode
    }
    function chooseGlass(on) {
        if (appearance)
            appearance.glass = on
        else
            Theme.glassWanted = on
    }
    // Reduce motion and high contrast: "system", "on" or "off".
    function chooseMotion(choice) {
        if (appearance)
            appearance.reduceMotionChoice = choice
        else
            Motion.reduce = choice === "on"
    }
    function chooseContrast(choice) {
        if (appearance)
            appearance.highContrastChoice = choice
        else
            Theme.highContrast = choice === "on"
    }
    function chooseBackupFolder() {
        if (Qt.platform.pluginName !== "offscreen")
            backupFolderDialog.active = true
    }
    signal settingsRequested()
    function choiceDetail(choice, systemOn) {
        return choice === "on" ? qsTr("On") : choice === "off" ? qsTr("Off")
             : systemOn ? qsTr("As the computer: on") : qsTr("As the computer: off")
    }
    // A newer version found by an update check (shown in the menu).
    property string updateVersion: ""
    // Projector control (null: no Projectors entry).
    property bool projectorsAvailable: false

    // The plan menu's page: "" (closed), "main", "add", "open", "restore",
    // or "input" (a name, header or notes, for inputAction).
    property string menuPage: ""
    // The bar over the plan is short of room (the window at 1024 wide with
    // Undo showing, or a long translation): + Add shows just "+".
    TextMetrics {
        id: addMetrics
        font.family: Theme.fontFamily
        font.pixelSize: 12
        text: qsTr("+ Add")
    }
    // (The row's parts at their own widths, 5 apart, inside its 16 + 16 margins.)
    readonly property bool planBarTight: planLabel.implicitWidth + (undoButton.visible ? undoButton.implicitWidth + 5 : 0)
                                         + (redoButton.visible ? redoButton.implicitWidth + 5 : 0)
                                         + addMetrics.width + 24 + 5 + menuButton.implicitWidth + 5 > root.width - 33
    readonly property bool arrowsOnly: width < 260 || (controller.canUndoPlan && controller.canRedoPlan)
    property int restoreRow: -1 // the backup waiting for confirmation
    property string restoreBack: "main" // the page the restore list goes back to
    property string inputAction: ""
    property int inputItem: -1
    // The item whose menu is open (right-click), or -1.
    property int itemMenuFor: -1
    // The template chosen in Plan ▾ → New from template (its own page).
    property int templateRow: -1
    readonly property var chosenTemplate: templateRow >= 0 && menuPage !== "" ? controller.planTemplates.get(templateRow) : ({})
    // File windows need a screen: none in tests and CI (offscreen).
    readonly property bool fileWindows: Qt.platform.pluginName !== "offscreen"
    // Escape: closes the Plan menu or an item's menu (true if one was open).
    // An item's kind ("SONG", a code) as the operator reads it.
    function kindName(kind) {
        switch (kind) {
        case "SONG": return qsTr("SONG")
        case "BIBLE": return qsTr("BIBLE")
        case "SLIDES": return qsTr("SLIDES")
        case "MEDIA": return qsTr("MEDIA")
        case "TIMER": return qsTr("TIMER")
        default: return kind
        }
    }
    FontMetrics {
        id: kindMetrics
        font.family: Theme.fontFamily
        font.pixelSize: 10
        font.weight: Font.DemiBold
        font.letterSpacing: 0.9
    }
    readonly property int kindWidth: Math.min(56, Math.max(40, Math.ceil(Math.max(
        ...["SONG", "BIBLE", "SLIDES", "MEDIA", "TIMER"].map(k => kindMetrics.advanceWidth(kindName(k)))) + 2)))
    // What is open now, for the window's click-outside rule (Main.qml).
    readonly property var openMenus: [planMenu, itemMenu].filter(m => m.visible)
    function closeMenus() {
        const open = menuPage !== "" || itemMenuFor >= 0
        menuPage = ""
        itemMenuFor = -1
        return open
    }

    function openInput(action, prompt, text, item) {
        inputAction = action
        inputItem = item === undefined ? -1 : item
        inputLabel.text = prompt
        input.text = text
        menuPage = "input"
        input.focusInput()
    }
    function acceptInput() {
        const text = input.text
        if (inputAction === "new")
            controller.newPlan(text)
        else if (inputAction === "rename")
            controller.renamePlan(text)
        else if (inputAction === "header")
            controller.addHeader(text)
        else if (inputAction === "notes")
            controller.setItemNotes(inputItem, text)
        else if (inputAction === "length")
            controller.setItemLength(inputItem, text)
        else if (inputAction === "template")
            controller.saveAsTemplate(text)
        else if (inputAction === "renameTemplate")
            controller.renameTemplate(templateRow, text)
        menuPage = ""
    }

    // One line of a menu.
    component MenuEntry: Rectangle {
        id: entry
        property string text
        property string detail
        property bool danger: false
        signal triggered()
        width: parent ? parent.width : 0
        // 30 (32 before Appearance was added: the menu keeps its length);
        // a name too long for a narrow panel wraps onto a second line.
        height: Math.max(30, entryLabel.implicitHeight + 10)
        radius: 6
        color: entryMouse.containsMouse ? Theme.raised : "transparent"
        opacity: enabled ? 1 : 0.4 // e.g. Rename with no plan open
        Accessible.role: Accessible.MenuItem
        Accessible.name: text
        Accessible.onPressAction: entry.triggered()
        activeFocusOnTab: visible
        Keys.onReturnPressed: entry.triggered()
        Keys.onEnterPressed: entry.triggered()
        Rectangle {
            objectName: "focusRing"
            visible: entry.activeFocus
            anchors.fill: parent
            radius: entry.radius
            color: "transparent"
            border.width: Theme.focusRingWidth
            border.color: Theme.focusRing
        }
        LText {
            id: entryLabel
            anchors.left: parent.left
            anchors.leftMargin: 10
            anchors.right: entryDetail.left
            anchors.verticalCenter: parent.verticalCenter
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            text: entry.text
            font.pixelSize: 12
            color: entry.danger ? Theme.liveText : Theme.text
        }
        LText {
            id: entryDetail
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            text: entry.detail
            font.pixelSize: 11
            color: Theme.textMuted
        }
        MouseArea {
            id: entryMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: entry.triggered()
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
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: Theme.border
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.rightMargin: 1
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.topMargin: 14
            Layout.bottomMargin: 4

            SectionLabel {
                id: planLabel
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                // Short of room, the buttons keep it (not "PL…").
                opacity: root.planBarTight ? 0 : 1
                // Narrow (the window at 1024 wide): the buttons keep their room.
                text: root.width < 260 ? qsTr("PLAN") : qsTr("SERVICE PLAN")
            }
            // Undo and redo changes to the plan (Ctrl+Z; Ctrl+Shift+Z or
            // Ctrl+Y). The shortcuts are in Main.qml.
            LButton {
                id: undoButton
                objectName: "planUndo"
                visible: root.controller.canUndoPlan
                // Narrow, or beside Redo, just the arrow: they and + Add and
                // Plan ▾ then fit (Plan ▾ was pushed past the panel).
                text: root.arrowsOnly ? "↶" : qsTr("↶ Undo")
                tip: root.controller.undoPlanText
                Accessible.name: qsTr("Undo")
                Layout.fillWidth: true
                Layout.maximumWidth: implicitWidth
                Layout.minimumWidth: Math.min(implicitWidth, 30)
                variant: "ghost"
                implicitHeight: 32
                radius: 6
                onClicked: root.controller.undoPlanChange()
            }
            LButton {
                id: redoButton
                objectName: "planRedo"
                visible: root.controller.canRedoPlan
                text: root.arrowsOnly ? "↷" : qsTr("↷ Redo")
                tip: root.controller.redoPlanText
                Accessible.name: qsTr("Redo")
                Layout.fillWidth: true
                Layout.maximumWidth: implicitWidth
                Layout.minimumWidth: Math.min(implicitWidth, 30)
                variant: "ghost"
                implicitHeight: 32
                radius: 6
                onClicked: root.controller.redoPlanChange()
            }
            LButton {
                objectName: "planAddButton"
                // A long translation: the words shrink a little (LButton).
                Layout.fillWidth: true
                Layout.maximumWidth: implicitWidth
                Layout.minimumWidth: Math.min(implicitWidth, 30)
                text: root.planBarTight ? "+" : qsTr("+ Add")
                tip: root.planBarTight ? qsTr("+ Add") : ""
                Accessible.name: qsTr("+ Add")
                variant: "ghost"
                implicitHeight: 32
                radius: 6
                onClicked: root.menuPage = root.menuPage === "add" ? "" : "add"
            }
            LButton {
                id: menuButton
                objectName: "planMenuButton"
                // A long translation: the words shrink a little (LButton).
                Layout.fillWidth: true
                Layout.maximumWidth: implicitWidth
                Layout.minimumWidth: Math.min(implicitWidth, 48)
                text: qsTr("Plan ▾")
                variant: "ghost"
                implicitHeight: 32
                radius: 6
                onClicked: root.menuPage = root.menuPage === "main" ? "" : "main"
            }
        }
        // The result of the last plan action (the plan's name is in the
        // toolbar).
        LText {
            objectName: "planMessage"
            Layout.fillWidth: true
            Layout.leftMargin: 16
            Layout.rightMargin: 16
            Layout.bottomMargin: 6
            visible: text !== ""
            text: root.controller.planMessage
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            font.pixelSize: 11
            color: Theme.textMuted
        }

        Flickable {
            id: planFlick
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            contentHeight: planColumn.height + 12
            boundsBehavior: Flickable.StopAtBounds

            // Where a dragged item will land.
            Rectangle {
                objectName: "planDropLine"
                visible: planDrop.insertAt >= 0
                z: 2
                x: planColumn.x
                width: planColumn.width
                height: 2
                radius: 1
                color: Theme.next
                y: {
                    if (planDrop.insertAt < 0)
                        return 0
                    const row = planDrop.insertAt < planRepeater.count ? planRepeater.itemAt(planDrop.insertAt) : null
                    return row ? row.y - 1 : planColumn.height
                }
            }

            Column {
                id: planColumn
                x: 8
                width: parent.width - 16
                spacing: 2

                Repeater {
                    id: planRepeater
                    model: root.controller.plan

                    delegate: Rectangle {
                        id: planRow
                        required property int index
                        required property string kind
                        required property string title
                        required property string subtitle
                        required property string notes
                        required property bool header
                        required property string length
                        readonly property bool current: index === root.controller.currentItem
                        readonly property bool live: index === root.controller.liveItem

                        objectName: "planItem-" + index
                        width: planColumn.width
                        height: header ? 34 : notes !== "" ? 64 : 50
                        radius: 8
                        color: current ? Theme.selected : rowMouse.containsMouse ? Theme.raised : "transparent"
                        border.width: planDrop.backgroundFor === index ? 2 : 0
                        border.color: Theme.next
                        Accessible.role: Accessible.ListItem
                        Accessible.name: header ? title : (kind ? root.kindName(kind) + ": " : "") + title + (live ? qsTr(", live") : "")

                        // Headers: a label dividing the service ("Worship").
                        SectionLabel {
                            anchors.left: parent.left
                            anchors.leftMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            visible: planRow.header
                            text: planRow.title.toUpperCase()
                            color: Theme.text
                        }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 10
                            anchors.rightMargin: 10
                            spacing: 8
                            visible: !planRow.header

                            // The dot: the item that is live on screen.
                            Rectangle {
                                implicitWidth: 6
                                implicitHeight: 6
                                radius: 3
                                color: planRow.live ? Theme.live : "transparent"
                            }
                            // As wide as the longest kind in this language
                            // ("CANCIÓN"), the letters smaller past that.
                            SectionLabel {
                                Layout.preferredWidth: root.kindWidth
                                text: root.kindName(planRow.kind)
                                font.pixelSize: 10
                                fontSizeMode: Text.HorizontalFit
                                minimumPixelSize: 7
                            }
                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                LText {
                                    Layout.fillWidth: true
                                    text: planRow.title
                                    font.weight: Font.Medium
                                }
                                // What it is, and the planned length (right-click
                                // an item to set it): under the title, which
                                // keeps the whole width.
                                RowLayout {
                                    Layout.fillWidth: true
                                    visible: planRow.subtitle !== "" || planRow.length !== ""
                                    spacing: 6
                                    LText {
                                        Layout.fillWidth: true
                                        text: planRow.subtitle
                                        font.pixelSize: 11
                                        color: Theme.textMuted
                                    }
                                    LText {
                                        objectName: "planLength-" + planRow.index
                                        visible: text !== ""
                                        text: planRow.length
                                        font.pixelSize: 11
                                        color: Theme.textMuted
                                        font.features: { "tnum": 1 }
                                    }
                                }
                                LText {
                                    objectName: "planNotes-" + planRow.index
                                    Layout.fillWidth: true
                                    visible: text !== ""
                                    text: planRow.notes
                                    font.pixelSize: 11
                                    font.italic: true
                                    color: Theme.nextText
                                }
                            }
                        }

                        MouseArea {
                            id: rowMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            cursorShape: Qt.PointingHandCursor
                            // Dragged up or down: the item moves there.
                            property point pressAt
                            property bool dragged: false
                            preventStealing: true
                            onPressed: mouse => {
                                pressAt = Qt.point(mouse.x, mouse.y)
                                dragged = false
                            }
                            onPositionChanged: mouse => {
                                const ghost = root.dragGhost
                                if (!pressed || !ghost || !(pressedButtons & Qt.LeftButton))
                                    return
                                if (dragged) {
                                    ghost.place(rowMouse, mouse.x, mouse.y)
                                } else if (Math.abs(mouse.x - pressAt.x) + Math.abs(mouse.y - pressAt.y) >= ghost.threshold) {
                                    dragged = true
                                    root.itemMenuFor = -1
                                    ghost.begin(rowMouse, mouse.x, mouse.y, "plan", planRow.index, planRow.title)
                                }
                            }
                            onReleased: if (dragged) root.dragGhost.finish()
                            onCanceled: if (dragged) root.dragGhost.finish()
                            onClicked: mouse => {
                                if (dragged)
                                    return
                                if (mouse.button === Qt.RightButton) {
                                    root.menuPage = ""
                                    root.itemMenuFor = planRow.index
                                    itemMenu.y = Math.min(planRow.mapToItem(root, 0, planRow.height).y,
                                                          root.height - itemMenu.height - 8)
                                    return
                                }
                                root.itemMenuFor = -1
                                root.controller.selectItem(planRow.index)
                                root.itemClicked(planRow.index)
                            }
                            // Double-click: its first slide on the screen now.
                            onDoubleClicked: mouse => {
                                if (mouse.button === Qt.LeftButton)
                                    root.controller.playItem(planRow.index)
                            }
                        }
                    }
                }
            }
        }

        // The plan's length, and when it ends if a start time is set (Plan ▾
        // → Run sheet): red when it runs past the end time set there.
        Rectangle {
            objectName: "planTotalBar"
            Layout.fillWidth: true
            visible: root.controller.planTotal !== ""
            implicitHeight: planTotalText.implicitHeight + 14
            color: "transparent"
            Rectangle {
                width: parent.width
                height: 1
                color: Theme.border
            }
            LText {
                id: planTotalText
                objectName: "planTotal"
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 16
                anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                text: root.controller.planTotal
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: 12
                font.weight: Font.Medium
                font.features: { "tnum": 1 }
                color: root.controller.planOverrun ? Theme.warnText : Theme.text
            }
        }
    }

    LText {
        anchors.centerIn: parent
        width: parent.width - 48
        visible: root.controller.plan.count === 0
        text: qsTr("No items yet. Drag a song, video or presentation here from the library, or use + Add.")
        wrapMode: Text.WordWrap
        horizontalAlignment: Text.AlignHCenter
        color: Theme.textMuted
    }

    // Songs, videos, pictures and presentations dragged from the library,
    // and plan items dragged to a new place.
    DropArea {
        id: planDrop
        objectName: "planDrop"
        keys: ["lumen/plan"]
        x: planFlick.x
        y: planFlick.y
        width: planFlick.width
        height: planFlick.height
        // The position the item would take, or -1 (no drag over the plan).
        property int insertAt: -1
        // A picture or video held over the middle of a song or presentation:
        // dropped there, it becomes that item's background (-1: none).
        property int backgroundFor: -1

        function itemOver(y) {
            const contentY = y + planFlick.contentY - planColumn.y
            for (let i = 0; i < planRepeater.count; ++i) {
                const row = planRepeater.itemAt(i)
                if (row && !row.header && row.kind !== "MEDIA" && row.kind !== ""
                    && contentY > row.y + row.height * 0.25 && contentY < row.y + row.height * 0.75)
                    return i
            }
            return -1
        }
        function track(drag) {
            pointerY = drag.y
            backgroundFor = drag.source && drag.source.source === "media" ? itemOver(drag.y) : -1
            insertAt = backgroundFor >= 0 ? -1 : indexAt(drag.y)
        }
        property real pointerY: 0

        function indexAt(y) {
            const contentY = y + planFlick.contentY - planColumn.y
            for (let i = 0; i < planRepeater.count; ++i) {
                const row = planRepeater.itemAt(i)
                if (row && contentY < row.y + row.height / 2)
                    return i
            }
            return planRepeater.count
        }
        onEntered: drag => track(drag)
        onPositionChanged: drag => track(drag)
        onExited: { insertAt = -1; backgroundFor = -1 }
        onDropped: drop => {
            const at = indexAt(drop.y)
            const onto = drop.source && drop.source.source === "media" ? itemOver(drop.y) : -1
            insertAt = -1
            backgroundFor = -1
            const ghost = drop.source
            if (!ghost)
                return
            if (onto >= 0) {
                root.controller.setItemBackgroundAt(onto, ghost.row)
                drop.accept(Qt.CopyAction)
                return
            }
            if (ghost.source === "plan") {
                const to = at > ghost.row ? at - 1 : at
                if (to !== ghost.row)
                    root.controller.moveItem(ghost.row, to)
            } else {
                root.controller.addToPlanAt(ghost.source, ghost.row, at)
            }
            drop.accept(Qt.MoveAction)
        }

        // Near the top or bottom edge, the plan scrolls.
        Timer {
            interval: 30
            repeat: true
            running: planDrop.containsDrag
            onTriggered: {
                const edge = 32
                const most = Math.max(0, planFlick.contentHeight - planFlick.height)
                if (planDrop.pointerY < edge)
                    planFlick.contentY = Math.max(0, planFlick.contentY - 8)
                else if (planDrop.pointerY > planDrop.height - edge)
                    planFlick.contentY = Math.min(most, planFlick.contentY + 8)
                planDrop.insertAt = planDrop.backgroundFor >= 0 ? -1 : planDrop.indexAt(planDrop.pointerY)
            }
        }
    }

    // Clicking outside a menu closes it.
    MouseArea {
        anchors.fill: parent
        visible: root.menuPage !== "" || root.itemMenuFor >= 0
        z: 9
        onClicked: {
            root.menuPage = ""
            root.itemMenuFor = -1
        }
    }

    // The plan menu.
    GlassPopup {
        id: planMenu
        objectName: "planMenu"
        visible: root.menuPage !== ""
        z: 10
        anchors.right: parent.right
        anchors.rightMargin: 12
        y: 50
        width: Math.min(280, root.width - 24)
        height: Math.min(menuColumn.implicitHeight + 12, root.height - y - 12)
        solidRadius: 8
        growFrom: Item.TopRight
        clip: true

        Flickable {
            anchors.fill: parent
            anchors.margins: 6
            contentHeight: menuColumn.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
            // Longer than the room over the library: it scrolls, and says so.
            Controls.ScrollBar.vertical: LScrollBar { objectName: "planMenuScroll" }

            Column {
                id: menuColumn
                width: parent.width
                spacing: 0

                // + Add: where to find what goes in the plan.
                Column {
                    width: parent.width
                    visible: root.menuPage === "add"
                    MenuEntry {
                        objectName: "addSong"
                        text: qsTr("Song…")
                        detail: qsTr("Library")
                        onTriggered: { root.menuPage = ""; root.addRequested("songs") }
                    }
                    MenuEntry {
                        objectName: "addScripture"
                        enabled: root.scriptureAvailable
                        text: qsTr("Scripture…")
                        detail: qsTr("Ctrl+B")
                        onTriggered: { root.menuPage = ""; root.addRequested("scripture") }
                    }
                    MenuEntry {
                        objectName: "addMedia"
                        text: qsTr("Video or picture…")
                        onTriggered: { root.menuPage = ""; root.addRequested("media") }
                    }
                    MenuEntry {
                        objectName: "addDeck"
                        text: qsTr("Presentation…")
                        onTriggered: { root.menuPage = ""; root.addRequested("decks") }
                    }
                    MenuEntry {
                        objectName: "addHeader"
                        enabled: root.controller.planId !== ""
                        text: qsTr("Header…")
                        onTriggered: root.openInput("header", qsTr("Header (e.g. Worship, Sermon)"), "")
                    }
                    LText {
                        width: parent.width
                        leftPadding: 10
                        rightPadding: 10
                        topPadding: 6
                        bottomPadding: 4
                        text: qsTr("Or drag from the library onto the plan.")
                        wrapMode: Text.WordWrap
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                }

                // Main page.
                Column {
                    width: parent.width
                    visible: root.menuPage === "main"
                    MenuEntry {
                        objectName: "planNew"
                        text: qsTr("New plan…")
                        onTriggered: root.openInput("new", qsTr("Name of the new plan"), qsTr("Sunday Service"))
                    }
                    MenuEntry {
                        objectName: "planOpen"
                        text: qsTr("Open plan")
                        detail: "▸"
                        onTriggered: {
                            root.controller.refreshSavedPlans()
                            root.menuPage = "open"
                        }
                    }
                    MenuEntry {
                        objectName: "planRename"
                        enabled: root.controller.planId !== ""
                        text: qsTr("Rename plan…")
                        onTriggered: root.openInput("rename", qsTr("Plan name"), root.controller.planName)
                    }
                    MenuEntry {
                        objectName: "planDuplicate"
                        enabled: root.controller.planId !== ""
                        text: qsTr("Duplicate plan")
                        onTriggered: {
                            root.controller.duplicatePlan()
                            root.menuPage = ""
                        }
                    }
                    MenuEntry {
                        objectName: "planSaveTemplate"
                        enabled: root.controller.planId !== ""
                        text: qsTr("Save as template…")
                        onTriggered: root.openInput("template", qsTr("Name of the template"), root.controller.planName)
                    }
                    MenuEntry {
                        objectName: "planFromTemplate"
                        text: qsTr("New from template")
                        detail: "▸"
                        onTriggered: {
                            root.controller.refreshTemplates()
                            root.templateRow = -1
                            root.menuPage = "templates"
                        }
                    }
                    MenuEntry {
                        objectName: "planAddHeader"
                        enabled: root.controller.planId !== ""
                        text: qsTr("Add header…")
                        onTriggered: root.openInput("header", qsTr("Header (e.g. Worship, Sermon)"), "")
                    }
                    MenuEntry {
                        objectName: "planExport"
                        enabled: root.controller.planId !== ""
                        text: qsTr("Export plan…")
                        detail: ".lumen"
                        onTriggered: {
                            root.menuPage = ""
                            exportDialog.active = true
                        }
                    }
                    MenuEntry {
                        objectName: "planImport"
                        text: qsTr("Import plan…")
                        onTriggered: {
                            root.menuPage = ""
                            if (root.fileWindows)
                                importDialog.active = true
                        }
                    }
                    MenuEntry {
                        objectName: "planPrint"
                        enabled: root.controller.planId !== ""
                        text: qsTr("Print…")
                        detail: "PDF"
                        onTriggered: root.menuPage = "print"
                    }
                    MenuEntry {
                        objectName: "planRunSheet"
                        enabled: root.controller.planId !== ""
                        text: qsTr("Run sheet…")
                        onTriggered: root.menuPage = "runSheet"
                    }
                    MenuEntry {
                        objectName: "planUsage"
                        text: qsTr("Song usage (CCLI)…")
                        detail: ".csv"
                        onTriggered: root.menuPage = "usage"
                    }
                    MenuEntry {
                        objectName: "planPreServiceCheck"
                        text: qsTr("Check before the service…")
                        onTriggered: {
                            root.menuPage = ""
                            root.preServiceCheckRequested()
                        }
                    }
                    MenuEntry {
                        objectName: "planShare"
                        text: qsTr("Share with other computers…")
                        onTriggered: {
                            root.menuPage = ""
                            root.shareRequested()
                        }
                    }
                    MenuEntry {
                        objectName: "planLanguage"
                        visible: root.language !== null && root.language.languages.length > 1
                        text: qsTr("Language…")
                        detail: {
                            if (!root.language)
                                return ""
                            const found = root.language.languages.find(l => l.code === root.language.current)
                            return found ? found.name : ""
                        }
                        onTriggered: root.menuPage = "language"
                    }
                    MenuEntry {
                        objectName: "planAppearance"
                        text: qsTr("Appearance…")
                        detail: Theme.mode === "light" ? qsTr("Light") : Theme.mode === "dark" ? qsTr("Dark") : qsTr("System")
                        onTriggered: root.menuPage = "appearance"
                    }
                    MenuEntry {
                        objectName: "planSettings"
                        text: qsTr("Settings…")
                        onTriggered: root.menuPage = "settings"
                    }
                    MenuEntry {
                        objectName: "planScreens"
                        text: qsTr("Screens…")
                        onTriggered: {
                            root.menuPage = ""
                            root.screensRequested()
                        }
                    }
                    MenuEntry {
                        objectName: "planProjectors"
                        visible: root.projectorsAvailable
                        text: qsTr("Projectors…")
                        onTriggered: {
                            root.menuPage = ""
                            root.projectorsRequested()
                        }
                    }
                    MenuEntry {
                        objectName: "planUpdates"
                        text: root.updateVersion !== "" ? qsTr("Lumen %1 is available…").arg(root.updateVersion)
                                                        : qsTr("Check for updates…")
                        onTriggered: {
                            root.menuPage = ""
                            root.updatesRequested()
                        }
                    }
                    MenuEntry {
                        objectName: "planRemote"
                        text: qsTr("Remote control and MIDI…")
                        onTriggered: {
                            root.menuPage = ""
                            root.remoteRequested()
                        }
                    }
                    MenuEntry {
                        objectName: "planBackUp"
                        visible: root.controller.backupsAvailable
                        text: qsTr("Back up now")
                        onTriggered: {
                            root.controller.backUpNow()
                            root.menuPage = ""
                        }
                    }
                    MenuEntry {
                        objectName: "planDelete"
                        visible: root.controller.planId !== ""
                        text: qsTr("Delete this plan…")
                        danger: true
                        onTriggered: root.menuPage = "confirmDelete"
                    }
                    MenuEntry {
                        objectName: "planRestore"
                        visible: root.controller.backupsAvailable
                        text: qsTr("Restore a backup")
                        detail: "▸"
                        onTriggered: {
                            root.restoreBack = "main"
                            root.menuPage = "restore"
                        }
                    }
                    LText {
                        x: 10
                        visible: root.controller.backupsAvailable
                        height: 26
                        verticalAlignment: Text.AlignVCenter
                        text: root.controller.lastBackup
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                }

                // Saved plans, newest first.
                Column {
                    width: parent.width
                    visible: root.menuPage === "open"
                    MenuEntry {
                        text: qsTr("◂ Back")
                        onTriggered: root.menuPage = "main"
                    }
                    Repeater {
                        model: root.controller.savedPlans
                        delegate: MenuEntry {
                            required property int index
                            required property string name
                            required property string date
                            required property bool open
                            objectName: "savedPlan-" + index
                            text: (open ? "● " : "") + name
                            detail: date
                            onTriggered: {
                                // Close first: opening rebuilds this list.
                                const row = index
                                const panel = root
                                panel.menuPage = ""
                                panel.controller.openPlan(row)
                            }
                        }
                    }
                }

                // Backups, newest first. Restoring restarts Lumen.
                // Language: each in its own words, with its English name.
                Column {
                    width: parent.width
                    visible: root.menuPage === "language"
                    Repeater {
                        model: root.language ? root.language.languages : []
                        delegate: MenuEntry {
                            required property var modelData
                            objectName: "language-" + modelData.code
                            text: (modelData.code === root.language.current ? "✓ " : "") + modelData.name
                            detail: modelData.name !== modelData.english ? modelData.english : ""
                            onTriggered: {
                                root.menuPage = ""
                                root.language.choose(modelData.code)
                            }
                        }
                    }
                }

                // Appearance: follow the computer, or always light or dark.
                Column {
                    width: parent.width
                    visible: root.menuPage === "appearance"
                    MenuEntry {
                        text: qsTr("◂ Back")
                        onTriggered: root.menuPage = "main"
                    }
                    Repeater {
                        model: [{ mode: "system", label: qsTr("System"), detail: qsTr("As the computer is set") },
                                { mode: "light", label: qsTr("Light"), detail: "" },
                                { mode: "dark", label: qsTr("Dark"), detail: "" }]
                        delegate: MenuEntry {
                            required property var modelData
                            objectName: "appearance-" + modelData.mode
                            text: (Theme.mode === modelData.mode ? "✓ " : "") + modelData.label
                            detail: modelData.detail
                            onTriggered: {
                                root.menuPage = ""
                                root.chooseAppearance(modelData.mode)
                            }
                        }
                    }
                    // Glass: on or off (off at first). Where it cannot be
                    // drawn the switch keeps the choice and says why.
                    MenuEntry {
                        objectName: "appearance-glass"
                        text: (Theme.glassWanted ? "✓ " : "") + qsTr("Glass")
                        detail: Theme.glassOffReason === "renderer" ? qsTr("Off: basic graphics")
                              : Theme.glassOffReason === "transparency" ? qsTr("Off: less transparency set")
                              : Theme.glassOffReason === "contrast" ? qsTr("Off: high contrast")
                              : Theme.glassOffReason === "slow" ? qsTr("Off: this computer is slow to draw it")
                              : ""
                        onTriggered: {
                            root.menuPage = ""
                            root.chooseGlass(!Theme.glassWanted)
                        }
                    }
                    MenuEntry {
                        objectName: "appearance-motion"
                        text: qsTr("Reduce motion…")
                        detail: root.appearance ? root.choiceDetail(root.appearance.reduceMotionChoice,
                                                                     root.appearance.systemReduceMotion)
                                                : (Motion.reduce ? qsTr("On") : qsTr("Off"))
                        onTriggered: root.menuPage = "motion"
                    }
                    MenuEntry {
                        objectName: "appearance-contrast"
                        text: qsTr("High contrast…")
                        detail: root.appearance ? root.choiceDetail(root.appearance.highContrastChoice,
                                                                     root.appearance.systemHighContrast)
                                                : (Theme.highContrast ? qsTr("On") : qsTr("Off"))
                        onTriggered: root.menuPage = "contrast"
                    }
                }

                // Settings: a short list; "Show advanced options" adds the
                // experimental settings below it.
                Column {
                    width: parent.width
                    visible: root.menuPage === "settings"
                    MenuEntry {
                        text: qsTr("◂ Back")
                        onTriggered: root.menuPage = "main"
                    }
                    MenuEntry {
                        objectName: "settingAll"
                        text: qsTr("All settings…")
                        detail: "Ctrl+,"
                        onTriggered: {
                            root.menuPage = ""
                            root.settingsRequested()
                        }
                    }
                    MenuEntry {
                        objectName: "settingVideoPreview"
                        text: (root.controller.liveVideoPreview ? "✓ " : "") + qsTr("Moving video in Preview and Live")
                        detail: root.controller.liveVideoPreview ? "" : qsTr("Still frame")
                        onTriggered: root.controller.liveVideoPreview = !root.controller.liveVideoPreview
                    }
                    MenuEntry {
                        objectName: "settingAudioPlayer"
                        visible: root.audioPlayer !== null
                        text: (root.audioPlayer && root.audioPlayer.enabled ? "✓ " : "") + qsTr("Audio player")
                        detail: qsTr("Music before and after the service")
                        onTriggered: root.audioPlayer.enabled = !root.audioPlayer.enabled
                    }
                    // Backups: automatic, local; a second folder is optional.
                    MenuEntry {
                        objectName: "settingBackupInterval"
                        visible: root.controller.backupsAvailable
                        text: qsTr("Automatic backups")
                        detail: root.controller.backupIntervalText
                        onTriggered: root.controller.backupInterval =
                            root.controller.backupInterval === "weekly" ? "daily"
                            : root.controller.backupInterval === "daily" ? "off" : "weekly"
                    }
                    MenuEntry {
                        objectName: "settingBackupNow"
                        visible: root.controller.backupsAvailable
                        text: qsTr("Back up now")
                        onTriggered: root.controller.backUpNow()
                    }
                    MenuEntry {
                        objectName: "settingBackupFolder"
                        visible: root.controller.backupsAvailable
                        text: qsTr("Also copy backups to a folder…")
                        detail: root.controller.backupFolder !== "" ? root.controller.backupFolder : qsTr("Not set")
                        onTriggered: root.chooseBackupFolder()
                    }
                    MenuEntry {
                        objectName: "settingBackupFolderClear"
                        visible: root.controller.backupsAvailable && root.controller.backupFolder !== ""
                        text: qsTr("Stop copying backups to that folder")
                        onTriggered: root.controller.backupFolder = ""
                    }
                    MenuEntry {
                        objectName: "settingBackupMedia"
                        visible: root.controller.backupsAvailable
                        text: (root.controller.backupIncludeMedia ? "✓ " : "") + qsTr("Include media files in backups")
                        detail: qsTr("Uses more space")
                        onTriggered: root.controller.backupIncludeMedia = !root.controller.backupIncludeMedia
                    }
                    MenuEntry {
                        objectName: "settingRestore"
                        visible: root.controller.backupsAvailable
                        text: qsTr("Restore from a backup…")
                        detail: "▸"
                        onTriggered: {
                            root.restoreBack = "settings"
                            root.menuPage = "restore"
                        }
                    }
                    LText {
                        objectName: "settingBackupStatus"
                        x: 10
                        width: parent.width - 20
                        visible: root.controller.backupsAvailable
                        text: root.controller.lastBackup + (root.controller.backupWarning !== "" ? "\n" + root.controller.backupWarning : "")
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                        font.pixelSize: 11
                        color: root.controller.backupWarning !== "" ? Theme.warnText : Theme.textMuted
                    }
                    MenuEntry {
                        objectName: "settingShowAdvanced"
                        visible: root.extras !== null
                        text: (root.extras && root.extras.showAdvanced ? "✓ " : "") + qsTr("Show advanced options")
                        onTriggered: root.extras.showAdvanced = !root.extras.showAdvanced
                    }
                    Repeater {
                        model: root.extras ? root.extras.advancedOptions : []
                        delegate: MenuEntry {
                            required property var modelData
                            objectName: "advanced-" + modelData.key
                            text: (modelData.on ? "✓ " : "") + modelData.label
                            detail: modelData.detail
                            onTriggered: root.extras.setAdvancedOption(modelData.key, !modelData.on)
                        }
                    }
                    LText {
                        x: 10
                        visible: root.extras !== null && root.extras.showAdvanced
                        height: 26
                        verticalAlignment: Text.AlignVCenter
                        text: qsTr("Advanced options apply the next time Lumen starts.")
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                }

                // Reduce motion / High contrast: as the computer is set, on or off.
                Repeater {
                    model: [{ page: "motion", choose: root.chooseMotion,
                              current: root.appearance ? root.appearance.reduceMotionChoice : "" },
                            { page: "contrast", choose: root.chooseContrast,
                              current: root.appearance ? root.appearance.highContrastChoice : "" }]
                    delegate: Column {
                        id: choicePage
                        required property var modelData
                        width: parent.width
                        visible: root.menuPage === modelData.page
                        MenuEntry {
                            text: qsTr("◂ Back")
                            onTriggered: root.menuPage = "appearance"
                        }
                        Repeater {
                            model: [{ v: "system", label: qsTr("As the computer is set") },
                                    { v: "on", label: qsTr("On") },
                                    { v: "off", label: qsTr("Off") }]
                            delegate: MenuEntry {
                                required property var modelData
                                objectName: choicePage.modelData.page + "-" + modelData.v
                                text: (choicePage.modelData.current === modelData.v ? "✓ " : "") + modelData.label
                                onTriggered: {
                                    root.menuPage = ""
                                    choicePage.modelData.choose(modelData.v)
                                }
                            }
                        }
                    }
                }

                // Print: what, then where to save the PDF (it then opens to
                // print).
                Column {
                    width: parent.width
                    visible: root.menuPage === "print"
                    Repeater {
                        model: [{ what: "order", label: qsTr("Order of service") },
                                { what: "lyrics", label: qsTr("Lyrics (songs and scripture)") },
                                { what: "chords", label: qsTr("Chord charts") }]
                        delegate: MenuEntry {
                            required property var modelData
                            objectName: "print-" + modelData.what
                            text: modelData.label
                            onTriggered: {
                                root.menuPage = ""
                                printDialog.what = modelData.what
                                printDialog.active = true
                            }
                        }
                    }
                }

                // Run sheet: an optional start time, then PDF or text.
                Column {
                    width: parent.width
                    visible: root.menuPage === "runSheet"
                    spacing: 4
                    MenuEntry {
                        text: qsTr("◂ Back")
                        onTriggered: root.menuPage = "main"
                    }
                    LText {
                        width: parent.width
                        leftPadding: 10
                        rightPadding: 10
                        text: qsTr("Each item in order with its kind, key, length and notes, for the team. Give items a length from their menu (right-click).")
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                    LText {
                        x: 4
                        width: parent.width - 8
                        topPadding: 4
                        text: qsTr("Service starts at (optional)")
                        font.pixelSize: 12
                    }
                    SearchField {
                        id: runSheetStart
                        objectName: "runSheetStart"
                        inputName: "runSheetStartText"
                        width: parent.width
                        placeholder: qsTr("e.g. 10:30")
                        onEscaped: root.menuPage = ""
                        // Kept for this plan: the foot of the plan then says when it ends.
                        onTextChanged: if (visible) root.controller.setPlanTimes(text, runSheetEnd.text)
                        onVisibleChanged: if (visible) text = root.controller.planStart
                    }
                    LText {
                        x: 4
                        width: parent.width - 8
                        topPadding: 4
                        text: qsTr("Service must end by (optional)")
                        font.pixelSize: 12
                    }
                    SearchField {
                        id: runSheetEnd
                        objectName: "runSheetEnd"
                        inputName: "runSheetEndText"
                        width: parent.width
                        placeholder: qsTr("e.g. 11:30")
                        onEscaped: root.menuPage = ""
                        onTextChanged: if (visible) root.controller.setPlanTimes(runSheetStart.text, text)
                        onVisibleChanged: if (visible) text = root.controller.planEnd
                    }
                    Repeater {
                        model: [{ format: "pdf", label: qsTr("Save as PDF…"), detail: qsTr("to print") },
                                { format: "text", label: qsTr("Save as text…"), detail: ".txt" }]
                        delegate: MenuEntry {
                            required property var modelData
                            objectName: "runSheet-" + modelData.format
                            text: modelData.label
                            detail: modelData.detail
                            onTriggered: {
                                root.menuPage = ""
                                runSheetDialog.format = modelData.format
                                runSheetDialog.start = runSheetStart.text
                                if (root.fileWindows)
                                    runSheetDialog.active = true
                            }
                        }
                    }
                }

                // Templates: choose one, then make a plan from it, rename or delete it.
                Column {
                    width: parent.width
                    visible: root.menuPage === "templates"
                    MenuEntry {
                        text: qsTr("◂ Back")
                        onTriggered: root.menuPage = "main"
                    }
                    LText {
                        width: parent.width
                        visible: root.controller.planTemplates.count === 0
                        leftPadding: 10
                        rightPadding: 10
                        topPadding: 4
                        bottomPadding: 6
                        text: qsTr("No templates yet. Open a plan and choose Save as template.")
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                    Repeater {
                        model: root.controller.planTemplates
                        delegate: MenuEntry {
                            required property int index
                            required property string name
                            required property int items
                            objectName: "template-" + index
                            text: name
                            detail: qsTr("%n item(s)", "", items)
                            onTriggered: {
                                root.templateRow = index
                                root.menuPage = "template"
                            }
                        }
                    }
                }

                Column {
                    width: parent.width
                    visible: root.menuPage === "template"
                    MenuEntry {
                        text: qsTr("◂ Templates")
                        onTriggered: root.menuPage = "templates"
                    }
                    LText {
                        width: parent.width
                        leftPadding: 10
                        rightPadding: 10
                        topPadding: 2
                        bottomPadding: 4
                        text: root.chosenTemplate.name || ""
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    MenuEntry {
                        objectName: "templateNewPlan"
                        text: qsTr("New plan from this template")
                        onTriggered: {
                            const row = root.templateRow
                            root.menuPage = ""
                            root.controller.newFromTemplate(row)
                        }
                    }
                    MenuEntry {
                        objectName: "templateRename"
                        text: qsTr("Rename template…")
                        onTriggered: root.openInput("renameTemplate", qsTr("Template name"), root.chosenTemplate.name || "")
                    }
                    MenuEntry {
                        objectName: "templateDelete"
                        text: qsTr("Delete template…")
                        danger: true
                        onTriggered: root.menuPage = "confirmDeleteTemplate"
                    }
                }

                Column {
                    width: parent.width
                    visible: root.menuPage === "confirmDeleteTemplate"
                    spacing: 8
                    LText {
                        width: parent.width
                        text: qsTr("Delete the template \"%1\"? Plans made from it stay as they are.").arg(root.chosenTemplate.name || "")
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                        font.pixelSize: 12
                    }
                    Flow {
                        width: parent.width
                        spacing: 6
                        LButton {
                            objectName: "confirmDeleteTemplate"
                            text: qsTr("Delete template")
                            variant: "warn"
                            implicitHeight: 30
                            radius: 6
                            onClicked: {
                                const row = root.templateRow
                                root.templateRow = -1
                                root.controller.deleteTemplate(row)
                                root.menuPage = "templates"
                            }
                        }
                        LButton {
                            objectName: "cancelDeleteTemplate"
                            text: qsTr("Cancel")
                            implicitHeight: 30
                            radius: 6
                            onClicked: root.menuPage = "template"
                        }
                    }
                }

                // Song usage: which period, then where to save it.
                Column {
                    width: parent.width
                    visible: root.menuPage === "usage"
                    LText {
                        width: parent.width
                        leftPadding: 10
                        rightPadding: 10
                        topPadding: 4
                        bottomPadding: 6
                        text: qsTr("Songs shown live, each counted once a day, for your CCLI report. Kept on this computer only.")
                        wrapMode: Text.WordWrap
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                    Repeater {
                        model: [{ months: 3, label: qsTr("Last 3 months") },
                                { months: 6, label: qsTr("Last 6 months") },
                                { months: 12, label: qsTr("Last 12 months") },
                                { months: 0, label: qsTr("Everything") }]
                        delegate: MenuEntry {
                            required property var modelData
                            objectName: "usage-" + modelData.months
                            text: modelData.label
                            onTriggered: {
                                root.menuPage = ""
                                usageDialog.months = modelData.months
                                usageDialog.active = true
                            }
                        }
                    }
                }

                Column {
                    width: parent.width
                    visible: root.menuPage === "restore"
                    MenuEntry {
                        text: qsTr("◂ Back")
                        onTriggered: root.menuPage = root.restoreBack
                    }
                    LText {
                        x: 10
                        width: parent.width - 20
                        text: qsTr("Restoring replaces the library with the backup and restarts Lumen. The current library is kept beside it.")
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                    Repeater {
                        model: root.controller.backups
                        delegate: MenuEntry {
                            required property int index
                            required property string made
                            required property string size
                            required property string contents
                            required property string kind
                            objectName: "backup-" + index
                            text: made + " · " + kind
                            detail: contents !== "" ? contents : size
                            onTriggered: {
                                // Never at once: say what it holds, then confirm.
                                root.restoreRow = index
                                root.menuPage = "confirmRestore"
                            }
                        }
                    }
                }

                // Confirm deleting the open plan.
                Column {
                    width: parent.width
                    visible: root.menuPage === "confirmDelete"
                    spacing: 8
                    LText {
                        width: parent.width
                        text: qsTr("Delete the plan \"%1\"? This cannot be undone. Its songs, media and presentations stay in the library.")
                              .arg(root.controller.planName)
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                        font.pixelSize: 12
                    }
                    Row {
                        spacing: 6
                        LButton {
                            objectName: "confirmDeletePlan"
                            text: qsTr("Delete plan")
                            variant: "warn"
                            implicitHeight: 30
                            radius: 6
                            onClicked: {
                                root.menuPage = ""
                                root.controller.deleteCurrentPlan()
                            }
                        }
                        LButton {
                            objectName: "cancelDeletePlan"
                            text: qsTr("Cancel")
                            implicitHeight: 30
                            radius: 6
                            onClicked: root.menuPage = ""
                        }
                    }
                }

                // Confirm a restore: what the backup holds against the library now.
                Column {
                    width: parent.width
                    visible: root.menuPage === "confirmRestore"
                    spacing: 8
                    LText {
                        width: parent.width
                        readonly property var backup: root.restoreRow >= 0 ? root.controller.backups.get(root.restoreRow) : ({})
                        text: qsTr("Restore the backup from %1 (%2)? It replaces the library you have now (%3) and restarts Lumen. The library you have now is kept beside it.")
                              .arg(backup.made || "").arg(backup.contents || backup.size || "")
                              .arg(root.menuPage === "confirmRestore" ? root.controller.currentLibraryContents() : "")
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                        font.pixelSize: 12
                    }
                    Row {
                        spacing: 6
                        LButton {
                            objectName: "confirmRestore"
                            text: qsTr("Restore and restart")
                            variant: "warn"
                            implicitHeight: 30
                            radius: 6
                            onClicked: {
                                const row = root.restoreRow
                                root.restoreRow = -1
                                root.menuPage = ""
                                root.controller.restoreBackup(row)
                            }
                        }
                        LButton {
                            objectName: "cancelRestore"
                            text: qsTr("Cancel")
                            implicitHeight: 30
                            radius: 6
                            onClicked: {
                                root.restoreRow = -1
                                root.menuPage = ""
                            }
                        }
                    }
                }

                // A name, header or notes.
                Column {
                    width: parent.width
                    visible: root.menuPage === "input"
                    spacing: 6
                    LText {
                        id: inputLabel
                        x: 4
                        width: parent.width - 8
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                        font.pixelSize: 12
                    }
                    SearchField {
                        id: input
                        objectName: "planInput"
                        inputName: "planInputText"
                        width: parent.width
                        onAccepted: root.acceptInput()
                        onEscaped: root.menuPage = ""
                    }
                    // A length: what it means as typed ("1:30" is 1 min 30 s).
                    LText {
                        objectName: "planLengthHint"
                        x: 4
                        width: parent.width - 8
                        visible: root.inputAction === "length" && text !== ""
                        text: root.inputAction === "length" ? root.controller.lengthHint(input.text) : ""
                        wrapMode: Text.WordWrap
                        elide: Text.ElideNone
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                    RowLayout {
                        width: parent.width
                        Item { Layout.fillWidth: true }
                        LButton {
                            text: qsTr("Cancel")
                            implicitHeight: 30
                            radius: 6
                            onClicked: root.menuPage = ""
                        }
                        LButton {
                            objectName: "planInputOk"
                            text: qsTr("OK")
                            variant: "primary"
                            implicitHeight: 30
                            radius: 6
                            onClicked: root.acceptInput()
                        }
                    }
                }
            }
        }
    }

    // An item's menu (right-click).
    GlassPopup {
        id: itemMenu
        objectName: "itemMenu"
        visible: root.itemMenuFor >= 0
        z: 10
        x: 24
        width: Math.min(220, root.width - 48)
        height: itemColumn.implicitHeight + 12
        solidRadius: 8
        growFrom: Item.TopLeft

        Column {
            id: itemColumn
            anchors.fill: parent
            anchors.margins: 6
            MenuEntry {
                objectName: "itemMoveUp"
                text: qsTr("Move up")
                visible: root.itemMenuFor > 0
                onTriggered: {
                    root.controller.moveItem(root.itemMenuFor, root.itemMenuFor - 1)
                    root.itemMenuFor = -1
                }
            }
            MenuEntry {
                objectName: "itemMoveDown"
                text: qsTr("Move down")
                visible: root.itemMenuFor >= 0 && root.itemMenuFor < root.controller.plan.count - 1
                onTriggered: {
                    root.controller.moveItem(root.itemMenuFor, root.itemMenuFor + 1)
                    root.itemMenuFor = -1
                }
            }
            MenuEntry {
                objectName: "itemEditWords"
                text: qsTr("Edit words…")
                visible: root.itemMenuFor >= 0 && root.controller.plan.get(root.itemMenuFor).kind === "SONG"
                onTriggered: {
                    const item = root.itemMenuFor
                    root.itemMenuFor = -1
                    root.controller.songWords.openPlanItem(item)
                }
            }
            MenuEntry {
                objectName: "itemNotes"
                text: qsTr("Notes…")
                onTriggered: {
                    const item = root.itemMenuFor
                    root.itemMenuFor = -1
                    root.openInput("notes", qsTr("Notes for this item"),
                                   root.controller.plan.get(item).notes, item)
                }
            }
            MenuEntry {
                objectName: "itemLength"
                text: qsTr("Length…")
                detail: root.itemMenuFor >= 0 ? root.controller.itemLength(root.itemMenuFor) : ""
                onTriggered: {
                    const item = root.itemMenuFor
                    root.itemMenuFor = -1
                    root.openInput("length", qsTr("Length, for the run sheet (e.g. 5 or 4:30)"),
                                   root.controller.itemLength(item).replace(" min", ""), item)
                }
            }
            MenuEntry {
                objectName: "itemRemove"
                text: qsTr("Remove from plan")
                danger: true
                onTriggered: {
                    root.controller.removeItem(root.itemMenuFor)
                    root.itemMenuFor = -1
                }
            }
        }
    }

    // Dialogs are created only when used.
    Loader {
        id: exportDialog
        active: false
        sourceComponent: FileDialog {
            title: qsTr("Export plan")
            fileMode: FileDialog.SaveFile
            defaultSuffix: "lumen"
            nameFilters: [qsTr("Lumen plans (*.lumen)")]
            Component.onCompleted: open()
            onAccepted: {
                root.controller.exportPlan(selectedFile)
                exportDialog.active = false
            }
            onRejected: exportDialog.active = false
        }
    }
    Loader {
        id: printDialog
        property string what: "order"
        active: false
        sourceComponent: FileDialog {
            title: qsTr("Save the printout")
            fileMode: FileDialog.SaveFile
            defaultSuffix: "pdf"
            nameFilters: [qsTr("PDF (*.pdf)")]
            Component.onCompleted: open()
            onAccepted: {
                root.controller.printPlan(selectedFile, printDialog.what)
                printDialog.active = false
            }
            onRejected: printDialog.active = false
        }
    }
    Loader {
        id: runSheetDialog
        property string format: "pdf"
        property string start: ""
        active: false
        sourceComponent: FileDialog {
            title: qsTr("Save the run sheet")
            fileMode: FileDialog.SaveFile
            defaultSuffix: runSheetDialog.format === "pdf" ? "pdf" : "txt"
            nameFilters: runSheetDialog.format === "pdf" ? [qsTr("PDF (*.pdf)")] : [qsTr("Text (*.txt)")]
            Component.onCompleted: open()
            onAccepted: {
                root.controller.exportRunSheet(selectedFile, runSheetDialog.format, runSheetDialog.start)
                runSheetDialog.active = false
            }
            onRejected: runSheetDialog.active = false
        }
    }
    Loader {
        id: usageDialog
        property int months: 3
        active: false
        sourceComponent: FileDialog {
            title: qsTr("Save song usage")
            fileMode: FileDialog.SaveFile
            defaultSuffix: "csv"
            nameFilters: [qsTr("Spreadsheet (*.csv)")]
            Component.onCompleted: open()
            onAccepted: {
                root.controller.exportSongUsage(selectedFile, usageDialog.months)
                usageDialog.active = false
            }
            onRejected: usageDialog.active = false
        }
    }
    Loader {
        id: importDialog
        active: false
        sourceComponent: FileDialog {
            title: qsTr("Import plan")
            fileMode: FileDialog.OpenFile
            nameFilters: [qsTr("Plans (*.lumen *.osz *.osj *.txt *.csv)"), qsTr("Lumen plans (*.lumen)"),
                          qsTr("OpenLP services (*.osz *.osj)"), qsTr("Lists (*.txt *.csv)"), qsTr("All files (*)")]
            Component.onCompleted: open()
            onAccepted: {
                root.controller.importPlan(selectedFile)
                importDialog.active = false
            }
            onRejected: importDialog.active = false
        }
    }
    Loader {
        id: backupFolderDialog
        active: false
        sourceComponent: FolderDialog {
            title: qsTr("Also copy backups to this folder")
            Component.onCompleted: open()
            onAccepted: {
                root.controller.backupFolder = selectedFolder
                backupFolderDialog.active = false
            }
            onRejected: backupFolderDialog.active = false
        }
    }
}
