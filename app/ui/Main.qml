import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import "contextmenu.js" as ContextKeys

// Main operator window, laid out as design/mockups/Main.html. Everything it
// shows and does goes through the OperatorController.
Window {
    id: window

    required property QtObject controller
    // Scripture quick search; optional (the panel is left out without it).
    property QtObject scripture: null
    // The theme editor; optional too.
    property QtObject themes: null
    // Timers (batch 12); optional.
    property QtObject timerController: null
    // The stage display (batch 13); optional.
    property QtObject stageController: null
    // Projector control over the network (PJLink); optional.
    property QtObject projectorController: null
    // Props and message templates (batch 14); optional.
    property QtObject propsController: null
    property QtObject messageTemplates: null
    // The audio player (0.4); optional, and shown only when its setting is on.
    property QtObject audioPlayer: null
    // The stream output (batch 15); optional.
    property QtObject streamController: null
    // The slide editor (batch 16); optional.
    property QtObject editorController: null
    // Sharing on the local network (batch 18); optional.
    property QtObject sharing: null
    // Sending this computer's live output to another's screen (may be null).
    property QtObject screenLink: null
    // Remote control (batch 19); optional.
    property QtObject remote: null
    property QtObject osc: null
    property QtObject midi: null
    // Timecode cues (batch 20); optional.
    property QtObject cues: null
    // The Screens setup (which screen is the main output, which the stage).
    property QtObject screenSetup: null
    // Optional update checks.
    property QtObject updates: null
    // "Copy diagnostics" (in the Updates popover), or null.
    property QtObject diagnostics: null
    // The pre-service check (Plan menu), or null.
    property QtObject preServiceCheck: null
    // One-time notice after an upgrade changed the library's schema: where the
    // copy made first was saved. Empty when there is nothing to say.
    property string upgradeBackup: ""
    property bool upgradeNoticeDismissed: false
    // The window's language (Plan > Language), or null.
    property QtObject language: null
    // System, Light or Dark (Plan > Appearance), saved; or null (Theme.mode
    // is then left as it is, "system" unless a test sets it).
    property QtObject appearance: null
    // Settings: "Show advanced options" and the first-start Extras page, or null.
    property QtObject extras: null
    Binding {
        target: Theme
        property: "mode"
        when: window.appearance !== null
        value: window.appearance ? window.appearance.mode : "system"
    }
    // Glass (Plan ▾ → Appearance → Glass): the switch, and what keeps it from
    // being drawn (the software renderer, the computer's "reduce
    // transparency"). Without an Appearance, glass stays off.
    Binding {
        target: Theme
        property: "glassWanted"
        when: window.appearance !== null
        value: window.appearance ? window.appearance.glass : false
    }
    Binding {
        target: Theme
        property: "softwareRenderer"
        value: (window.appearance !== null && window.appearance.softwareRenderer)
               || keyRoot.GraphicsInfo.api === GraphicsInfo.Software
    }
    Binding {
        target: Theme
        property: "reduceTransparency"
        when: window.appearance !== null
        value: window.appearance ? window.appearance.reduceTransparency : false
    }
    // High contrast (the computer's or the operator's choice): solid
    // surfaces and stronger borders; no glass.
    Binding {
        target: Theme
        property: "highContrast"
        when: window.appearance !== null
        value: window.appearance ? window.appearance.highContrast : false
    }
    // Frames got slow with glass on: glass is off for the rest of the
    // session (app::FrameMonitor times this window's frames while glass is
    // drawn).
    Binding {
        target: Theme
        property: "slowFrames"
        when: window.appearance !== null
        value: window.appearance ? window.appearance.slowFrames : false
    }
    Binding {
        target: window.appearance
        property: "glassDrawn"
        when: window.appearance !== null
        value: Theme.glass
    }
    // Reduce motion: every animation off (Motion.qml).
    Binding {
        target: Motion
        property: "reduce"
        when: window.appearance !== null
        value: window.appearance ? window.appearance.reduceMotion : false
    }
    Component.onCompleted: {
        Motion.windowOpened() // nothing animates while the window opens
        normaliseLayout()
        layoutReady = true
        if (window.appearance)
            window.appearance.watchFrames(window)
    }
    // The glass backdrop, behind everything while glass is on (GlassPanel
    // finds it here). Loaded by URL: it needs QtQuick.Effects.
    readonly property Item glassBackdrop: glassBackdropLoader.item
    // Clicks on it go through an open context menu (ContextMenu.qml).
    readonly property Item alwaysClickable: toolbar
    // The list last clicked ("plan", "slides" or "library"): the Menu key
    // opens the menu of its chosen item.
    property string menuList: "plan"
    function openKeyboardMenu() {
        if (ContextKeys.openFocused(activeFocusItem))
            return
        if (menuList === "library")
            library.openChosenMenu()
        else if (menuList === "slides" && slideGrid.visible)
            slideGrid.openChosenSlideMenu()
        else
            planPanel.openChosenItemMenu()
    }
    Loader {
        id: glassBackdropLoader
        objectName: "glassBackdropLoader"
        anchors.fill: parent
        active: Theme.glass
        source: Theme.glass ? Qt.resolvedUrl("GlassBackdrop.qml") : ""
    }

    width: 1440
    height: 900
    minimumWidth: 1024
    minimumHeight: 640

    // Panel sizes follow the window; dragging a border between panels sets
    // the share it takes (double-click a border for the default). The shares
    // are kept for the next start (in the Appearance's settings).
    // A profile that never chose a layout opens in Classic (library at half
    // height, Live large at the top right, the library item's preview beside
    // the table); one that did keeps its own, and its saved panels.
    readonly property bool classicDefaults: window.appearance === null || !window.appearance.hasLayoutChoice()
    property bool layoutReady: false
    property real planShare: savedShare("plan", classicDefaults ? 0.17 : 0.19, 0.12, 0.32)
    property real previewShare: savedShare("preview", classicDefaults ? 0.3 : 0.25, 0.18, 0.45)
    property real libraryShare: savedShare("library", classicDefaults ? 0.5 : 0.26, 0.15, 0.5)
    property real libPreviewShare: savedShare("libpreview", 0.3, 0.15, 0.5)
    function savedShare(name, fallback, low, high) {
        const share = window.appearance ? window.appearance.panelShare(name, fallback) : fallback
        return Math.max(low, Math.min(high, share))
    }
    function keepShare(name, share) {
        if (window.appearance && layoutReady)
            keepLayout()
    }
    // Every flag and share, written together, so a profile that changed one
    // thing keeps the rest as it was shown (and stays out of "never chose").
    function keepLayout() {
        const a = window.appearance
        if (!a || !layoutReady)
            return
        a.setLayoutFlag("plan", showPlan)
        a.setLayoutFlag("preview", showPreview)
        a.setLayoutFlag("library", showLibrary)
        a.setLayoutFlag("mini", showMini)
        a.setLayoutFlag("liveonly", showLiveOnly)
        a.setLayoutFlag("libpreview", showLibPreview)
        a.setPanelShare("plan", planShare)
        a.setPanelShare("preview", previewShare)
        a.setPanelShare("library", libraryShare)
        a.setPanelShare("libpreview", libPreviewShare)
    }
    // Flexible layout (Layout button in the toolbar): which panels show. The
    // slides always do; Preview and Live (one panel) and the library may be
    // hidden, but not both (the small live tile, which sits beside the
    // library, stands in for Live when the big panel is hidden).
    property bool showPlan: savedFlag("plan", true)
    property bool showPreview: savedFlag("preview", true)
    property bool showLibrary: savedFlag("library", true)
    property bool showMini: savedFlag("mini", false)
    // Classic: the right column is the large Live output (no Preview frame),
    // and the library item's preview panel sits beside the table.
    property bool showLiveOnly: savedFlag("liveonly", classicDefaults)
    property bool showLibPreview: savedFlag("libpreview", classicDefaults)
    readonly property bool libPreviewVisible: showLibrary && showLibPreview
    readonly property bool miniVisible: showLibrary && (showMini || !showPreview)
    function savedFlag(name, fallback) {
        return window.appearance ? window.appearance.layoutFlag(name, fallback) : fallback
    }
    onShowPlanChanged: keepLayout()
    onShowPreviewChanged: keepLayout()
    onShowLibraryChanged: keepLayout()
    onShowMiniChanged: keepLayout()
    onShowLiveOnlyChanged: keepLayout()
    onShowLibPreviewChanged: keepLayout()
    // Show or hide one panel ("plan", "preview", "library", "mini"), keeping
    // the rules: hiding Preview and Live brings the library (and so the small
    // live tile) back, hiding the library brings Preview and Live back, and
    // the small tile needs the library.
    function setPanel(name, on) {
        if (name === "plan") {
            showPlan = on
        } else if (name === "preview") {
            showPreview = on
            if (!on)
                showLibrary = true
        } else if (name === "library") {
            showLibrary = on
            if (!on)
                showPreview = true
        } else if (name === "mini") {
            showMini = on
            if (on)
                showLibrary = true
        } else if (name === "libpreview") {
            showLibPreview = on
            if (on)
                showLibrary = true
        }
    }
    function normaliseLayout() {
        if (!showPreview && !showLibrary)
            showPreview = true
    }
    readonly property var layoutPresets: [
        { id: "classic", name: qsTr("Classic"), plan: true, preview: true, library: true, mini: false,
          liveOnly: true, libPreview: true,
          planShare: 0.17, previewShare: 0.3, libraryShare: 0.5, libPreviewShare: 0.3 },
        { id: "standard", name: qsTr("Standard"), plan: true, preview: true, library: true, mini: false,
          liveOnly: false, libPreview: false,
          planShare: 0.19, previewShare: 0.25, libraryShare: 0.26, libPreviewShare: 0.3 },
        { id: "liveFocus", name: qsTr("Live focus"), plan: true, preview: true, library: true, mini: false,
          liveOnly: false, libPreview: false,
          planShare: 0.12, previewShare: 0.45, libraryShare: 0.18, libPreviewShare: 0.3 },
        { id: "compact", name: qsTr("Compact"), plan: true, preview: true, library: true, mini: true,
          liveOnly: false, libPreview: false,
          planShare: 0.17, previewShare: 0.25, libraryShare: 0.2, libPreviewShare: 0.3 }
    ]
    // The layouts the operator saved (names), for the Layout popover.
    property var savedLayoutNames: window.appearance ? window.appearance.savedLayouts() : []
    function currentLayout() {
        return { plan: showPlan, preview: showPreview, library: showLibrary, mini: showMini,
                 liveOnly: showLiveOnly, libPreview: showLibPreview,
                 planShare: planShare, previewShare: previewShare, libraryShare: libraryShare,
                 libPreviewShare: libPreviewShare }
    }
    function applyLayout(layout) {
        if (!layout)
            return
        const share = (key, fallback, low, high) =>
            Math.max(low, Math.min(high, layout[key] > 0 ? Number(layout[key]) : fallback))
        planShare = share("planShare", 0.19, 0.12, 0.32)
        previewShare = share("previewShare", 0.25, 0.18, 0.45)
        libraryShare = share("libraryShare", 0.26, 0.15, 0.5)
        libPreviewShare = share("libPreviewShare", 0.3, 0.15, 0.5)
        showLiveOnly = layout.liveOnly === true || layout.liveOnly === "true"
        showLibPreview = layout.libPreview === true || layout.libPreview === "true"
        showPlan = layout.plan !== false && layout.plan !== "false"
        showMini = layout.mini === true || layout.mini === "true"
        const preview = layout.preview !== false && layout.preview !== "false"
        const library = layout.library !== false && layout.library !== "false"
        showPreview = preview || !library
        showLibrary = library || !preview
        normaliseLayout()
    }
    function applyPreset(id) {
        applyLayout(layoutPresets.find(p => p.id === id))
    }
    function applySaved(name) {
        if (window.appearance)
            applyLayout(window.appearance.savedLayout(name))
    }
    // False when the name is empty.
    function saveLayoutAs(name) {
        if (!window.appearance || !window.appearance.saveLayout(name, currentLayout()))
            return false
        savedLayoutNames = window.appearance.savedLayouts()
        return true
    }
    function deleteSavedLayout(name) {
        if (!window.appearance)
            return
        window.appearance.deleteLayout(name)
        savedLayoutNames = window.appearance.savedLayouts()
    }
    function resetLayout() {
        applyPreset("classic")
        if (window.appearance)
            window.appearance.resetLayout()
    }
    // Whether the panels are as `layout` has them (a tick in the popover).
    function layoutMatches(layout) {
        if (!layout)
            return false
        const same = (a, b) => Math.abs(Number(a) - b) < 0.006
        return (layout.plan !== false && layout.plan !== "false") === showPlan
            && (layout.preview !== false && layout.preview !== "false") === showPreview
            && (layout.library !== false && layout.library !== "false") === showLibrary
            && (layout.mini === true || layout.mini === "true") === showMini
            && (layout.liveOnly === true || layout.liveOnly === "true") === showLiveOnly
            && (layout.libPreview === true || layout.libPreview === "true") === showLibPreview
            && same(layout.planShare, planShare) && same(layout.previewShare, previewShare)
            && same(layout.libraryShare, libraryShare)
            && (!showLibPreview || layout.libPreviewShare === undefined || same(layout.libPreviewShare, libPreviewShare))
    }
    onPlanShareChanged: keepShare("plan", planShare)
    onPreviewShareChanged: keepShare("preview", previewShare)
    onLibraryShareChanged: keepShare("library", libraryShare)
    onLibPreviewShareChanged: keepShare("libpreview", libPreviewShare)
    // Whatever share was saved (on a bigger window, too), the slides keep at
    // least 400 px across and the panels above the library at least 460 px
    // down, so a smaller window never cuts their buttons off.
    readonly property int planWidth: Math.round(Math.max(200, Math.min(width * 0.32, width * planShare,
                                                                        width - 280 - 412)))
    readonly property int previewWidth: Math.round(Math.max(280, Math.min(width * 0.45, width * previewShare,
                                                                          width - planWidth - 412)))
    readonly property int libraryHeight: {
        // The panels above keep their room; on a short Classic window the
        // library gives some up, so a whole slide shows over it.
        const room = showLiveOnly ? Math.max(height - 420, Math.min(height - 360, height * 0.39))
                                  : height - 460
        let h = Math.min(height * 0.5, height * libraryShare, room)
        // A short Standard window: enough for three songs (the tabs, the
        // tools, the table's header, the rows and the count: 248 px), from
        // the panels above. Not where a layout or a drag chose a smaller
        // library, nor on a screen with no room for both.
        if (!showLiveOnly && libraryShare >= 0.25 && height >= 680 && height < 760)
            h = Math.max(h, 248)
        return Math.round(Math.max(130, h))
    }
    // The library item's preview, beside the table: its width.
    readonly property int libPreviewWidth: Math.round(Math.max(220, Math.min(width * 0.5, width * libPreviewShare,
                                                                              width - 420 - (miniVisible ? miniWidth : 0))))
    // The small live tile's width: its picture is 16:9 and fills the height
    // under its "LIVE" label.
    readonly property int miniWidth: Math.round(Math.max(150, Math.min(300, (libraryHeight - 50) * 16 / 9 + 16)))
    visible: true
    title: qsTr("Lumen Presenter")
    color: Theme.window

    // The safety keys work from anywhere in Lumen: a search box, a popover,
    // the scripture window, the Screens setup, the theme editor (F1-F5 clear,
    // F6 Logo, F7 Black). They are emergency keys, so nothing turns them off.
    component LiveKey: Shortcut {
        required property int key
        context: Qt.ApplicationShortcut
        onActivated: window.controller.handleKey(key, Qt.NoModifier)
    }
    // Ctrl+B (scripture) normally reaches the show's own key handling; the
    // theme editor sits outside it, so there this shortcut stands in. (Typing
    // in the editor's fields still never reaches the show's single-letter keys.)
    Shortcut {
        sequence: "Ctrl+B"
        context: Qt.WindowShortcut
        enabled: themePanel.item !== null && themePanel.item.visible
        onActivated: window.controller.handleKey(Qt.Key_B, Qt.ControlModifier)
    }
    // Undo and redo. Not while typing (the field has its own), and not in
    // Edit, where the slide editor keeps its own history.
    readonly property bool typing: activeFocusItem !== null && activeFocusItem.cursorPosition !== undefined
    Shortcut {
        sequences: [StandardKey.Undo]
        enabled: !window.typing && window.controller.mode === "show"
                 && (window.controller.canUndoPlan || window.controller.canUndoRemoval)
        onActivated: window.controller.undoLast()
    }
    Shortcut {
        sequences: ["Ctrl+Shift+Z", "Ctrl+Y"]
        enabled: !window.typing && window.controller.mode === "show" && window.controller.canRedoPlan
        onActivated: window.controller.redoPlanChange()
    }
    LiveKey { sequence: "F1"; key: Qt.Key_F1 }
    LiveKey { sequence: "F2"; key: Qt.Key_F2 }
    LiveKey { sequence: "F3"; key: Qt.Key_F3 }
    LiveKey { sequence: "F4"; key: Qt.Key_F4 }
    LiveKey { sequence: "F5"; key: Qt.Key_F5 }
    LiveKey { sequence: "F6"; key: Qt.Key_F6 }
    LiveKey { sequence: "F7"; key: Qt.Key_F7 }

    // The quick finder: Ctrl+K, or Ctrl+F (again to close it).
    function toggleFinder() {
        if (finder.active) {
            finder.active = false
            return
        }
        if (screensPopover.active || extrasPage.active || (themePanel.item && themePanel.item.visible))
            return
        closeOthers(finder)
        finder.active = true
    }
    Shortcut {
        sequences: ["Ctrl+K", "Ctrl+F"]
        context: Qt.WindowShortcut
        onActivated: window.toggleFinder()
    }
    // Settings, in a window of its own (Ctrl+,).
    function openSettings(section) {
        closePopovers()
        settingsWindow.active = true
        settingsWindow.item.open(section)
    }
    Shortcut {
        sequence: "Ctrl+,"
        context: Qt.WindowShortcut
        onActivated: window.openSettings("")
    }
    // What the Settings window opens here: the popovers and menu pages that
    // already hold those controls.
    function openTool(name) {
        const tools = { projectors: [projectorsPopover, projectorController], stream: [streamPopover, streamController],
                        stage: [stagePopover, stageController], remote: [remotePopover, remote],
                        share: [sharePopover, sharing], updates: [updatePopover, updates] }
        if (name === "themes") {
            if (themePanel.item)
                themePanel.item.show()
        } else if (tools[name]) {
            openPopover(tools[name][0], tools[name][1] !== null)
        }
    }
    function openPlanPage(page) {
        showPlan = true
        closeOthers(null)
        if (page === "restore")
            planPanel.restoreBack = "settings"
        planPanel.menuPage = page
    }
    function askOutputOff() {
        closeOthers(outputConfirm)
        outputConfirm.visible = true
    }
    function chooseBackupFolder() { planPanel.chooseBackupFolder() }
    function chooseLook(what, value) {
        if (what === "mode")
            planPanel.chooseAppearance(value)
        else if (what === "glass")
            planPanel.chooseGlass(value)
        else if (what === "motion")
            planPanel.chooseMotion(value)
        else
            planPanel.chooseContrast(value)
    }

    // Where the toolbar's popovers open: just under the toolbar.
    readonly property int popoverTop: (Theme.glass ? Theme.glassGap : 0) + toolbar.height + 4
    // A popover opened from a bar button opens under that button (not over
    // Preview and Live), kept inside the window.
    // (`open` is passed only so the place is worked out again as it opens,
    // after the bar has laid itself out.)
    function popoverX(button, popoverWidth, open) {
        // (Reading the button's and its groups' x makes this follow the bar
        // as it lays itself out again after a resize.)
        let moved = 0
        for (let b = button; b && b !== toolbar; b = b.parent)
            moved += 0 * b.x
        const left = button ? button.mapToItem(null, 0, 0).x + moved + 0 * window.width + 0 * toolbar.width
                            : window.width - popoverWidth - 16
        return Math.max(16, Math.min(window.width - popoverWidth - 16, left))
    }
    // The keyboard back to the show (Space, arrows, F-keys).
    function focusShow() {
        // A button inside the show's scope that Tab gave the keyboard to
        // lets go first (else the scope hands it straight back).
        const focused = window.activeFocusItem
        if (focused && focused !== keyRoot)
            focused.focus = false
        keyRoot.forceActiveFocus()
    }

    // The plan's menu with the plan hidden (Layout popover): show it, open it.
    function openPlanMenu() {
        showPlan = true
        layoutPopover.active = false
        planPanel.menuPage = "main"
    }

    // Every popover under the toolbar (Cues apart: it stays open while
    // recording).
    function popoverLoaders() {
        return [timersPopover, updatePopover, remotePopover, sharePopover, streamPopover, propsPopover,
                stagePopover, projectorsPopover, layoutPopover, audioPlaylistPopover, preServicePopover, finder]
    }
    // The one way a popover opens: everything else (other popovers, the
    // Clear menu, the output question) closes first. `keep` stays as it is.
    function closeOthers(keep) {
        for (const loader of popoverLoaders())
            if (loader !== keep)
                loader.active = false
        if (keep !== messagePopover)
            messagePopover.visible = false
        if (keep !== outputConfirm)
            outputConfirm.visible = false
        toolbar.closeMenus()
    }
    function openPopover(loader, available) {
        closeOthers(loader)
        loader.active = available
    }
    // A toolbar button: opens its popover, or closes it when it is open.
    function togglePopover(loader, available) {
        openPopover(loader, available && !loader.active)
    }
    function openMessage() {
        closeOthers(messagePopover)
        messagePopover.visible = true
        messagePopover.focusInput()
    }

    // Escape closes whichever popover or menu is open (true if one was).
    function closePopovers() {
        let closed = false
        for (const loader of popoverLoaders().concat([cuesPopover])) {
            if (loader.active) {
                loader.active = false
                closed = true
            }
        }
        if (messagePopover.visible) {
            messagePopover.visible = false
            closed = true
        }
        if (outputConfirm.visible) {
            outputConfirm.visible = false
            closed = true
        }
        if (toolbar.closeMenus())
            closed = true
        if (planPanel.closeMenus())
            closed = true
        if (previewLivePanel.closeMenus())
            closed = true
        if (library.closeMenus())
            closed = true
        return closed
    }

    Shortcut {
        sequences: ["Menu", "Shift+F10"]
        enabled: !(window.screenSetup && window.screenSetup.open)
        onActivated: window.openKeyboardMenu()
    }

    FocusScope {
        id: keyRoot
        objectName: "keyRoot"
        anchors.fill: parent
        focus: true

        // Live shortcuts, unless the operator is typing in a search box or
        // setting up the screens (there Escape and Return close the setup).
        Keys.onPressed: event => {
            if (window.screenSetup && window.screenSetup.open) {
                if (event.key === Qt.Key_Escape || event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                    window.screenSetup.close()
                event.accepted = true
                return;
            }
            // Escape leaves Move & resize as it was.
            if (event.key === Qt.Key_Escape && window.propsController && window.propsController.arranging) {
                previewLivePanel.cancelArrange()
                event.accepted = true
                return;
            }
            if (event.key === Qt.Key_Escape && window.closePopovers()) {
                window.focusShow()
                event.accepted = true
                return;
            }
            if (library.searchHasFocus || (themePanel.item && themePanel.item.visible))
                return;
            // Escape with a button focused (Tab): the keyboard goes back to
            // the show, and the button's focus ring goes.
            if (event.key === Qt.Key_Escape && window.activeFocusItem !== keyRoot) {
                window.focusShow()
                event.accepted = true
                return;
            }
            // Delete (the Mac's delete key is Backspace) on the song last
            // clicked in the library: asks to remove it.
            if ((event.key === Qt.Key_Delete || (Qt.platform.os === "osx" && event.key === Qt.Key_Backspace))
                    && window.menuList === "library" && library.askRemoveChosen()) {
                event.accepted = true
                return;
            }
            if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && window.libPreviewVisible
                    && window.controller.mode === "show" && library.activateChosen()) {
                event.accepted = true
                return;
            }
            event.accepted = window.controller.handleKey(event.key, event.modifiers);
        }

        ColumnLayout {
            anchors.fill: parent
            // With glass, the panels float apart over the backdrop.
            anchors.margins: Theme.glass ? Theme.glassGap : 0
            spacing: 0

            Toolbar {
                id: toolbar
                z: 2 // its folded Clear menu opens over the panels below
                objectName: "toolbar"
                Layout.fillWidth: true
                Layout.bottomMargin: Theme.glass ? Theme.glassGap : 0
                Layout.preferredHeight: implicitHeight
                controller: window.controller
                timerSummary: window.timerController ? window.timerController.summary : ""
                stageConnected: window.stageController ? window.stageController.connected : false
                streamConnected: window.streamController ? window.streamController.connected : false
                onOutputOffRequested: window.askOutputOff()
                onSearchRequested: window.toggleFinder()
                onStreamRequested: window.togglePopover(streamPopover, window.streamController !== null)
                onPropsRequested: window.togglePopover(propsPopover, window.propsController !== null)
                onStageRequested: window.togglePopover(stagePopover, window.stageController !== null)
                onTimersRequested: window.togglePopover(timersPopover, window.timerController !== null)
                onMessageRequested: {
                    if (messagePopover.visible)
                        messagePopover.visible = false
                    else
                        window.openMessage()
                }
            }

            // Only built when the audio player exists and its setting is on.
            Loader {
                id: audioStripLoader
                objectName: "audioStripHost"
                active: window.audioPlayer !== null && window.audioPlayer.enabled
                visible: active
                Layout.fillWidth: true
                Layout.preferredHeight: active ? 44 : 0
                Layout.bottomMargin: active && Theme.glass ? Theme.glassGap : 0
                sourceComponent: AudioStrip {
                    player: window.audioPlayer
                    playlistOpen: audioPlaylistPopover.active
                    onPlaylistRequested: window.togglePopover(audioPlaylistPopover, true)
                    onCloseRequested: {
                        audioPlaylistPopover.active = false
                        window.audioPlayer.enabled = false
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: Theme.glass ? (Theme.glassGap - 6) / 2 : 0 // either side of the 6 px borders

                ServicePlanPanel {
                    id: planPanel
                    objectName: "servicePlan"
                    visible: window.showPlan
                    Layout.preferredWidth: window.planWidth
                    Layout.fillHeight: true
                    controller: window.controller
                    onItemClicked: { window.menuList = "plan"; keyRoot.forceActiveFocus() }
                    onPreServiceCheckRequested: window.openPopover(preServicePopover, window.preServiceCheck !== null)
                    onShareRequested: window.openPopover(sharePopover, window.sharing !== null)
                    onRemoteRequested: window.openPopover(remotePopover, window.remote !== null)
                    onScreensRequested: if (window.screenSetup) window.screenSetup.openSetup()
                    projectorsAvailable: window.projectorController !== null
                    onProjectorsRequested: window.openPopover(projectorsPopover, window.projectorController !== null)
                    onUpdatesRequested: window.openPopover(updatePopover, window.updates !== null)
                    onSettingsRequested: window.openSettings("")
                    updateVersion: window.updates && window.updates.available ? window.updates.latestVersion : ""
                    dragGhost: dragGhost
                    language: window.language
                    appearance: window.appearance
                    extras: window.extras
                    audioPlayer: window.audioPlayer
                    scriptureAvailable: window.scripture !== null
                    onAddRequested: what => {
                        if (what === "scripture")
                            window.controller.scriptureRequested()
                        else
                            library.showPage(what === "media" ? 2 : what === "decks" ? 3 : 0)
                    }
                }
                DragHandle {
                    objectName: "planHandle"
                    visible: window.showPlan
                    Layout.fillHeight: true
                    onMoved: delta => window.planShare = Math.max(0.12, Math.min(0.32, window.planShare + delta / window.width))
                    onReset: window.planShare = 0.19
                }

                SlideGridPanel {
                    id: slideGrid
                    objectName: "slideGrid"
                    layoutOpen: layoutPopover.active
                    onLayoutRequested: window.togglePopover(layoutPopover, true)
                    visible: window.controller.mode === "show"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    controller: window.controller
                    cuesAvailable: window.cues !== null && window.cues.available
                    onSlideClicked: { window.menuList = "slides"; keyRoot.forceActiveFocus() }
                    onCuesRequested: cuesPopover.active = !cuesPopover.active
                }

                EditorPanel {
                    objectName: "editor"
                    visible: window.controller.mode === "edit"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    controller: window.controller
                    editor: window.editorController
                    timers: window.timerController
                }

                DragHandle {
                    objectName: "previewHandle"
                    visible: window.controller.mode !== "edit" && window.showPreview
                    Layout.fillHeight: true
                    onMoved: delta => window.previewShare = Math.max(0.18, Math.min(0.45, window.previewShare - delta / window.width))
                    onReset: window.previewShare = 0.25
                }
                // Edit mode has the editor's own panels instead (as in
                // design/mockups/Editor.html).
                // Classic (liveOnly): the Live half of the same panel, large,
                // with every Live control; no Preview frame.
                PreviewLivePanel {
                    id: previewLivePanel
                    objectName: window.showLiveOnly ? "liveOutput" : "previewLive"
                    liveOnly: window.showLiveOnly
                    visible: window.controller.mode !== "edit" && window.showPreview
                    Layout.preferredWidth: window.previewWidth
                    placementWarning: window.screenSetup ? window.screenSetup.placementWarning : ""
                    onMessageRequested: window.openMessage()
                    Layout.fillHeight: true
                    controller: window.controller
                    propsController: window.propsController
                }
            }

            DragHandle {
                objectName: "libraryHandle"
                visible: window.showLibrary
                horizontal: true
                Layout.fillWidth: true
                Layout.topMargin: Theme.glass ? (Theme.glassGap - 6) / 2 : 0
                Layout.bottomMargin: Theme.glass ? (Theme.glassGap - 6) / 2 : 0
                onMoved: delta => window.libraryShare = Math.max(0.15, Math.min(0.5, window.libraryShare - delta / window.height))
                onReset: window.libraryShare = 0.26
            }
            // The library, and beside it (bottom right) the small live tile.
            RowLayout {
                visible: window.showLibrary
                Layout.fillWidth: true
                Layout.preferredHeight: window.libraryHeight
                Layout.fillHeight: false
                spacing: Theme.glass ? Theme.glassGap : 0

                LibraryPanel {
                    id: library
                    objectName: "library"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    controller: window.controller
                    scripture: window.scripture
                    dragGhost: dragGhost
                    previewOnly: window.libPreviewVisible
                    scriptureAvailable: window.scripture !== null
                    themesAvailable: window.themes !== null
                    onSearchDone: keyRoot.forceActiveFocus()
                    // A row or card clicked: the keyboard goes back to the show.
                    onPicked: { window.menuList = "library"; keyRoot.forceActiveFocus() }
                    onThemesRequested: {
                        if (themePanel.item)
                            themePanel.item.show()
                    }
                }
                DragHandle {
                    objectName: "libraryPreviewHandle"
                    visible: window.libPreviewVisible
                    Layout.fillHeight: true
                    onMoved: delta => window.libPreviewShare = Math.max(0.15, Math.min(0.5, window.libPreviewShare - delta / window.width))
                    onReset: window.libPreviewShare = 0.3
                }
                LibraryPreviewPanel {
                    objectName: "libraryPreview"
                    visible: window.libPreviewVisible
                    Layout.preferredWidth: window.libPreviewWidth
                    Layout.fillHeight: true
                    controller: window.controller
                }
                MiniLivePanel {
                    objectName: "miniLive"
                    visible: window.miniVisible
                    Layout.preferredWidth: window.miniWidth
                    Layout.fillHeight: true
                    controller: window.controller
                }
            }
        }
    }

    // Settings: made the first time it is asked for.
    Loader {
        id: settingsWindow
        active: false
        sourceComponent: SettingsWindow {
            host: window
            onVisibleChanged: if (!visible) keyRoot.forceActiveFocus()
        }
    }

    // Behind the quick finder: the window dims, and a click closes it.
    Rectangle {
        anchors.fill: parent
        z: 58
        visible: finder.active
        color: Theme.scrimSoft
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onPressed: finder.active = false
            onWheel: wheel => wheel.accepted = true
        }
    }
    Loader {
        id: finder
        objectName: "quickFinderHost"
        active: false
        onActiveChanged: if (!active) keyRoot.forceActiveFocus()
        anchors.horizontalCenter: parent.horizontalCenter
        y: window.popoverTop + 24
        width: Math.min(640, window.width - 32)
        z: 61
        onLoaded: item.open()
        sourceComponent: QuickFinder {
            objectName: "quickFinder"
            controller: window.controller
            scripture: window.scripture
            onCloseRequested: finder.active = false
        }
    }

    // Its own window (not over this one), so the operator window stays usable.
    Loader {
        id: scripturePanel
        active: window.scripture !== null
        sourceComponent: ScripturePanel {
            scripture: window.scripture
            controller: window.controller
            onClosed: keyRoot.forceActiveFocus()
        }
    }

    Loader {
        id: themePanel
        anchors.fill: parent
        active: window.themes !== null
        sourceComponent: ThemeEditorPanel {
            themes: window.themes
            onClosed: keyRoot.forceActiveFocus()
        }
    }

    // The song words dialog: Library > New song, Edit words (song or plan item).
    SongWordsDialog {
        controller: window.controller
        onClosed: keyRoot.forceActiveFocus()
    }

    Connections {
        target: window.controller
        function onScriptureRequested() {
            if (scripturePanel.item)
                scripturePanel.item.show()
        }
    }

    // Toolbar popovers (batch 12), under the toolbar on the right.
    Loader {
        id: timersPopover
        onActiveChanged: if (!active) keyRoot.forceActiveFocus()
        objectName: "timersPopover"
        active: false
        x: window.popoverX(toolbar.timersItem, width, active)
        y: window.popoverTop
        z: 50
        sourceComponent: TimersPopover {
            timers: window.timerController
            controller: window.controller
            onCloseRequested: timersPopover.active = false
            // "Show in a corner…": Props, on the Corner countdown form with that timer.
            onCornerRequested: timerId => {
                timersPopover.active = false
                if (window.propsController === null)
                    return
                window.openPopover(propsPopover, true)
                if (propsPopover.item)
                    propsPopover.item.newCountdownWith(timerId)
            }
        }
    }
    // The Layout popover (toolbar), under its button.
    Loader {
        id: layoutPopover
        onActiveChanged: if (!active) keyRoot.forceActiveFocus()
        objectName: "layoutPopover"
        active: false
        x: window.popoverX(slideGrid.layoutItem, width, active)
        // Under its button (so it can be clicked again to close).
        y: slideGrid.layoutItem ? slideGrid.layoutItem.mapToItem(null, 0, slideGrid.layoutItem.height + 4).y
                                  + 0 * window.height : window.popoverTop
        z: 50
        sourceComponent: LayoutPopover {
            host: window
            onCloseRequested: layoutPopover.active = false
        }
    }
    // Cues stay open while recording, beside the slides (not over them).
    Loader {
        id: cuesPopover
        onActiveChanged: if (!active) keyRoot.forceActiveFocus()
        objectName: "cuesPopover"
        active: false
        x: window.width - width - 16
        y: window.height - height - 16
        z: 50
        sourceComponent: CuesPopover {
            cues: window.cues
            onCloseRequested: cuesPopover.active = false
        }
    }
    // Turning the audience output off takes a second click: the projector
    // then shows the desktop.
    GlassPopup {
        id: outputConfirm
        objectName: "outputConfirm"
        visible: false
        z: 70
        x: window.width - width - 16
        y: window.popoverTop
        width: 340
        height: confirmColumn.implicitHeight + 24
        growFrom: Item.TopRight
        border.color: Theme.warnBorder
        onVisibleChanged: if (!visible) keyRoot.forceActiveFocus()
        Column {
            id: confirmColumn
            anchors.fill: parent
            anchors.margins: 12
            spacing: 10
            LText {
                width: parent.width
                text: qsTr("Turn the audience output off? The screen goes to the computer's desktop until you turn it on again.")
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: Theme.fontCaption
            }
            // Right-aligned, Cancel then the action, as in every popover.
            Row {
                x: parent.width - width
                spacing: Theme.space2
                LButton {
                    objectName: "outputOffCancel"
                    text: qsTr("Keep it on")
                    onClicked: outputConfirm.visible = false
                }
                LButton {
                    objectName: "outputOffConfirm"
                    text: qsTr("Turn off")
                    variant: "danger"
                    onClicked: {
                        outputConfirm.visible = false
                        window.controller.toggleOutput()
                    }
                }
            }
        }
    }

    // After an upgrade: where the library was copied before it was changed.
    Rectangle {
        id: upgradeNotice
        objectName: "upgradeNotice"
        visible: window.upgradeBackup !== "" && !window.upgradeNoticeDismissed
        z: 70
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 12
        width: Math.min(parent.width - 24, 640)
        height: noticeRow.implicitHeight + 20
        radius: 8
        color: Theme.raised
        border.color: Theme.border
        RowLayout {
            id: noticeRow
            anchors.fill: parent
            anchors.margins: 10
            spacing: 8
            LText {
                objectName: "upgradeNoticeText"
                Layout.fillWidth: true
                wrapMode: Text.WrapAnywhere
                font.pixelSize: Theme.fontCaption
                text: qsTr("Lumen updated your library. A copy of it from before the update is saved at %1").arg(window.upgradeBackup)
            }
            LButton {
                size: "small"
                objectName: "upgradeNoticeDismiss"
                text: qsTr("OK")
                onClicked: window.upgradeNoticeDismissed = true
            }
        }
    }

    // Something removed from the library: Undo, for a few seconds.
    Rectangle {
        id: removalBar
        objectName: "removalBar"
        visible: window.controller.canUndoRemoval
        z: 70
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: upgradeNotice.visible ? upgradeNotice.height + 20 : 12
        width: Math.min(parent.width - 24, removalRow.implicitWidth + 20)
        height: removalRow.implicitHeight + 20
        radius: 8
        color: Theme.raised
        border.color: Theme.border
        Accessible.role: Accessible.AlertMessage
        Accessible.name: window.controller.removalNotice
        RowLayout {
            id: removalRow
            anchors.fill: parent
            anchors.margins: 10
            spacing: 8
            LText {
                objectName: "removalText"
                Layout.fillWidth: true
                Layout.maximumWidth: 460
                font.pixelSize: Theme.fontCaption
                text: window.controller.removalNotice
            }
            LButton {
                size: "small"
                objectName: "removalUndo"
                variant: "primary"
                text: qsTr("Undo")
                tip: window.controller.undoRemovalText
                onClicked: window.controller.undoRemoval()
            }
            LButton {
                size: "small"
                objectName: "removalDismiss"
                variant: "ghost"
                text: "✕"
                tip: qsTr("Close")
                Accessible.name: qsTr("Close")
                onClicked: window.controller.dismissRemovals()
            }
        }
    }

    // The first-start Extras page (once, on the very first launch).
    Rectangle {
        anchors.fill: parent
        z: 59
        visible: extrasPage.active
        color: Theme.scrim
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: wheel => wheel.accepted = true
        }
    }
    Loader {
        id: extrasPage
        objectName: "extrasPage"
        active: window.extras !== null && window.extras.firstStart
        anchors.centerIn: parent
        z: 60
        onLoaded: window.requestActivate()
        onActiveChanged: if (!active) keyRoot.forceActiveFocus()
        sourceComponent: ExtrasPage {
            extras: window.extras
        }
    }

    // The Screens setup, in the middle of the window: it opens by itself the
    // first time a set of screens is connected.
    // Behind the Screens setup: the window dims and ignores clicks.
    Rectangle {
        anchors.fill: parent
        z: 59
        visible: screensPopover.active
        color: Theme.scrim
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onWheel: wheel => wheel.accepted = true
        }
    }
    Loader {
        id: screensPopover
        objectName: "screensPopover"
        active: window.screenSetup !== null && window.screenSetup.open
        anchors.centerIn: parent
        z: 60
        onLoaded: window.requestActivate()
        sourceComponent: ScreensPopover {
            setup: window.screenSetup
            onCloseRequested: {
                window.screenSetup.close()
                keyRoot.forceActiveFocus()
            }
        }
    }
    // While it is open, the screens with no output on them show their number
    // here (the renderer draws it on the screens it is on).
    Instantiator {
        model: window.screenSetup ? window.screenSetup.screens : null
        delegate: Window {
            required property int index
            required property int number
            required property string name
            required property string role
            required property bool labelHere
            objectName: "screenLabel-" + number
            title: qsTr("Lumen screen %1").arg(number)
            screen: Qt.application.screens[index]
            // Inside its screen too: some platforms go by position.
            x: screen ? screen.virtualX : 0
            y: screen ? screen.virtualY : 0
            width: screen ? screen.width : 640
            height: screen ? screen.height : 480
            // Labels only: they never take the keyboard from the operator.
            flags: Qt.Window | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus
            visibility: labelHere ? Window.FullScreen : Window.Hidden
            color: Theme.window
            Column {
                anchors.centerIn: parent
                width: parent.width * 0.8
                spacing: parent.height * 0.02
                LText {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: number
                    color: Theme.accentText
                    font.weight: Font.Bold
                    font.pixelSize: Math.max(48, parent.parent.height * 0.4)
                }
                LText {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: name
                    font.pixelSize: Math.max(16, parent.parent.height * 0.05)
                }
                LText {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    text: role === "main" ? qsTr("Main output") : role === "stage" ? qsTr("Stage display") : qsTr("Not used")
                    color: Theme.textMuted
                    font.pixelSize: Math.max(14, parent.parent.height * 0.045)
                }
            }
        }
    }
    Loader {
        id: preServicePopover
        objectName: "preServiceHost"
        onActiveChanged: if (!active) keyRoot.forceActiveFocus()
        active: false
        x: Math.max(16, window.width - 460 - 16)
        y: window.popoverTop
        z: 50
        sourceComponent: PreServicePopover {
            check: window.preServiceCheck
            onCloseRequested: preServicePopover.active = false
            onItemRequested: index => window.controller.selectItem(index)
        }
    }
    Loader {
        id: projectorsPopover
        onActiveChanged: if (!active) keyRoot.forceActiveFocus()
        objectName: "projectorsPopover"
        active: false
        x: 16
        y: window.popoverTop
        z: 50
        sourceComponent: ProjectorsPopover {
            projectors: window.projectorController
            onCloseRequested: projectorsPopover.active = false
        }
    }
    Loader {
        id: updatePopover
        onActiveChanged: if (!active) keyRoot.forceActiveFocus()
        objectName: "updatePopover"
        active: false
        x: 16
        y: window.popoverTop
        z: 50
        sourceComponent: UpdatePopover {
            updates: window.updates
            diagnostics: window.diagnostics
            onCloseRequested: updatePopover.active = false
        }
    }
    Loader {
        id: remotePopover
        onActiveChanged: if (!active) keyRoot.forceActiveFocus()
        objectName: "remotePopover"
        active: false
        x: 16
        y: window.popoverTop
        z: 50
        sourceComponent: RemotePopover {
            remote: window.remote
            osc: window.osc
            midi: window.midi
            onCloseRequested: remotePopover.active = false
        }
    }
    Loader {
        id: sharePopover
        onActiveChanged: if (!active) keyRoot.forceActiveFocus()
        objectName: "sharePopover"
        active: false
        x: 16
        y: window.popoverTop
        z: 50
        sourceComponent: SharePopover {
            sharing: window.sharing
            screenLink: window.screenLink
            controller: window.controller
            onCloseRequested: sharePopover.active = false
        }
    }
    Loader {
        id: streamPopover
        onActiveChanged: if (!active) keyRoot.forceActiveFocus()
        objectName: "streamPopover"
        active: false
        x: window.width - width - 16
        y: window.popoverTop
        z: 50
        sourceComponent: StreamPopover {
            stream: window.streamController
            onCloseRequested: streamPopover.active = false
        }
    }
    // The audio player's playlists, under its strip.
    Loader {
        id: audioPlaylistPopover
        objectName: "audioPlaylistHost"
        onActiveChanged: if (!active) keyRoot.forceActiveFocus()
        active: false
        x: Math.max(16, window.width - Theme.popoverNarrow - 16)
        y: (Theme.glass ? Theme.glassGap : 0) + audioStripLoader.y + audioStripLoader.height + 4
        z: 50
        sourceComponent: AudioPlaylistPopover {
            player: window.audioPlayer
            onCloseRequested: audioPlaylistPopover.active = false
        }
    }
    Loader {
        id: propsPopover
        onActiveChanged: if (!active) keyRoot.forceActiveFocus()
        objectName: "propsPopover"
        active: false
        x: window.popoverX(toolbar.propsItem, width, active)
        y: window.popoverTop
        z: 50
        sourceComponent: PropsPopover {
            props: window.propsController
            media: window.controller.media
            onCloseRequested: propsPopover.active = false
        }
    }
    Loader {
        id: stagePopover
        onActiveChanged: if (!active) keyRoot.forceActiveFocus()
        objectName: "stagePopover"
        active: false
        x: window.width - width - 16
        y: window.popoverTop
        z: 50
        sourceComponent: StagePopover {
            stage: window.stageController
            controller: window.controller
            onCloseRequested: stagePopover.active = false
        }
    }
    MessagePopover {
        id: messagePopover
        onVisibleChanged: if (!visible) keyRoot.forceActiveFocus()
        objectName: "messagePopover"
        visible: false
        x: window.popoverX(toolbar.messageItem, width, visible)
        y: window.popoverTop
        z: 50
        controller: window.controller
        templates: window.messageTemplates
        onCloseRequested: {
            visible = false
            keyRoot.forceActiveFocus()
        }
    }

    // Follows the pointer while something is dragged onto the service plan.
    DragGhost {
        id: dragGhost
        objectName: "dragGhost"
    }

    // Clicking outside an open menu, popover or details box closes it, and
    // that click does nothing else (a stray click never changes the screen),
    // except in the toolbar, whose buttons always work.
    // Left out: the Screens setup (it has its own backdrop) and Cues (open
    // beside the slides while recording).
    readonly property var openAreas: {
        const open = []
        for (const loader of [timersPopover, updatePopover, remotePopover, sharePopover,
                              streamPopover, propsPopover, stagePopover, projectorsPopover, layoutPopover,
                              audioPlaylistPopover, preServicePopover]) { // not finder: its own backdrop
            if (loader.active && loader.item)
                open.push(loader.item)
        }
        if (messagePopover.visible)
            open.push(messagePopover)
        if (outputConfirm.visible)
            open.push(outputConfirm)
        return open.concat(planPanel.openMenus, previewLivePanel.openMenus, library.openMenus)
    }
    MouseArea {
        id: dismissArea
        objectName: "dismissArea"
        anchors.fill: parent
        z: 1000
        enabled: window.openAreas.length > 0 && !screensPopover.active
        acceptedButtons: Qt.AllButtons
        onPressed: mouse => {
            // The toolbar always acts at once (Clear, Logo and Black are
            // safety buttons; its buttons open and close their own panels).
            const t = toolbar.mapFromItem(dismissArea, mouse.x, mouse.y)
            if (t.x >= 0 && t.y >= 0 && t.x < toolbar.width && t.y < toolbar.height) {
                mouse.accepted = false
                return
            }
            for (const area of window.openAreas) {
                const p = area.mapFromItem(dismissArea, mouse.x, mouse.y)
                if (p.x >= 0 && p.y >= 0 && p.x < area.width && p.y < area.height) {
                    mouse.accepted = false // inside: the menu gets the click
                    return
                }
            }
            window.closePopovers()
            keyRoot.forceActiveFocus()
        }
    }
}
