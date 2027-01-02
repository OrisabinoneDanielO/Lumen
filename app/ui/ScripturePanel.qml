import QtQuick
import QtQuick.Controls.Basic as Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Window
import "contextmenu.js" as ContextKeys

// Scripture quick search (Ctrl+B), after design/mockups/Scripture.html, in a
// window of its own: it stays open beside the operator window, so passages
// can be looked up one after another while the rest of Lumen is used.
// Type a reference such as "jn 3 16-18" and pick a translation; Enter puts it
// in Preview, Shift+Enter (or a double-click on a slide) shows it now.
// Page Up and Page Down step the live passage. Esc closes it.
Window {
    id: root

    required property QtObject scripture
    // The operator window's controller (Auto-advance); may be null.
    property QtObject controller: null
    property string readingStatusText: ""
    Connections {
        target: root.controller
        ignoreUnknownSignals: true
        function onReadingChanged() { root.readingStatusText = root.controller.readingStatus }
    }

    // Emphasis on the selected words, or the word the cursor is in.
    function emphasise(how, colour) {
        const text = emphasisEdit.text
        let start = emphasisEdit.selectionStart
        let end = emphasisEdit.selectionEnd
        if (start === end && how !== "clear") {
            const isWord = c => c !== undefined && !/\s/.test(c)
            start = emphasisEdit.cursorPosition
            end = start
            while (start > 0 && isWord(text[start - 1]))
                --start
            while (end < text.length && isWord(text[end]))
                ++end
        }
        root.scripture.emphasise(start, end - start, how, colour)
    }
    signal closed()

    title: qsTr("Scripture · Lumen Presenter")
    width: 900
    height: 660 // the whole slide preview shows without scrolling
    // Narrow (900 wide): slimmer translation chips, so both "+ Add" buttons
    // stay on their row.
    readonly property int chipPadding: width < 1000 ? 12 : 24
    minimumWidth: 640
    minimumHeight: 420
    visible: false
    color: Theme.panel

    // The reference as the three parts make it: "John 3:16-18". (A function,
    // read fresh: a binding may not have caught up within a key press.)
    function composed() {
        const book = bookInput.text.trim()
        if (book === "")
            return ""
        const chapter = chapterInput.text.trim()
        if (chapter === "")
            return book
        const verse = verseInput.text.trim()
        return verse === "" ? book + " " + chapter : book + " " + chapter + ":" + verse
    }
    readonly property string referenceText: root.scripture.query
    // Only the book so far: say how to go on rather than show an error.
    readonly property bool suggesting: chapterInput.text === "" && root.scripture.bookFor(bookInput.text) !== ""
    readonly property string hint: qsTr("%1: Space for the chapter").arg(root.scripture.bookFor(bookInput.text))

    function refresh() { root.scripture.lookup(root.composed()) }
    // Keep reading made the passage longer: the parts say so.
    Connections {
        target: root.scripture
        function onContinued(parts) {
            chapterInput.text = String(parts.chapter)
            verseInput.text = parts.verse
        }
    }
    readonly property bool searching: root.scripture.wordQuery.trim() !== ""
    Shortcut { sequence: "PgDown"; onActivated: root.scripture.goNext() }
    Shortcut { sequence: "PgUp"; onActivated: root.scripture.goPrevious() }
    // A passage from Recent, Bookmarks or Verse ◀ ▶ into the three parts.
    function setParts(parts) {
        if (!parts || parts.book === undefined)
            return
        bookInput.text = parts.book
        chapterInput.text = String(parts.chapter)
        verseInput.text = parts.verse
        root.refresh()
    }
    // The menus of the passages: verses, found verses, bookmarks and recent.
    Shortcut {
        sequences: ["Menu", "Shift+F10"]
        onActivated: {
            if (ContextKeys.openFocused(root.activeFocusItem))
                return
            const verse = verseRepeater.itemAt(root.scripture.page)
            if (verse)
                root.openVerseMenu(verse, 24, verse.height / 2, true)
        }
    }
    function fillParts(hit) {
        bookInput.text = hit.book
        chapterInput.text = String(hit.chapter)
        verseInput.text = String(hit.verse)
        refresh()
    }
    function openVerseMenu(row, x, y, keyboard) {
        const index = row.index
        const text = row.modelData.label + " " + row.modelData.text
        rowMenu.popup(row, x, y, keyboard, [
            { name: "verseMenuShow", text: qsTr("Show live"), run: () => root.scripture.showSlide(index) },
            { name: "verseMenuPreview", text: qsTr("Preview"), run: () => root.scripture.selectSlide(index) },
            { name: "verseMenuAddToPlan", text: qsTr("Add to plan"), run: () => root.scripture.addToPlan() },
            { name: "verseMenuBookmark", text: root.scripture.bookmarked ? qsTr("Remove bookmark") : qsTr("Bookmark"),
              run: () => root.scripture.toggleBookmark() },
            { name: "verseMenuCopy", text: qsTr("Copy text"), run: () => clipboard.put(text) }
        ])
    }
    // A passage by its parts (a found verse, a bookmark or a recent one):
    // nothing changes until an entry is chosen. `load` puts it in the three
    // boxes.
    function openPassageMenu(item, x, y, keyboard, load, extra) {
        rowMenu.popup(item, x, y, keyboard, [
            { name: "passageMenuShow", text: qsTr("Show live"),
              run: () => { load(); root.scripture.showNow(); root.clickSelects = true } },
            { name: "passageMenuPreview", text: qsTr("Preview"), run: () => { load(); root.scripture.preview() } },
            { name: "passageMenuAddToPlan", text: qsTr("Add to plan"),
              run: () => { load(); root.scripture.addToPlan() } }
        ].concat(extra))
    }
    ContextMenu {
        id: rowMenu
        objectName: "scriptureMenu"
    }
    Clipboard { id: clipboard }

    function escaped(text) {
        return String(text).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;")
    }

    // Many Bibles: up to eight show as buttons, the most used first (counted
    // each time one is shown, previewed or added, and kept), then those used
    // lately, then the bundled order; the rest in the list (All
    // translations), grouped by language. The order is taken when the window
    // opens, so buttons never move under the pointer during a service.
    property var recentIds: []
    property var usesAtOpen: ({})
    function takeUses() { usesAtOpen = Object.assign({}, root.scripture.translationUses) }
    onVisibleChanged: if (visible) takeUses()
    Component.onCompleted: takeUses()
    property string listMode: "" // "", "primary" or "second": the list is open
    property string listFilter: ""
    function quickTranslations(exclude) {
        const all = root.scripture.translations.map((t, i) => Object.assign({ index: i }, t))
        const picked = []
        const add = t => {
            if (t && t.index !== exclude && !picked.some(p => p.id === t.id) && picked.length < 8)
                picked.push(t)
        }
        const uses = t => root.usesAtOpen[t.id] || 0
        const byUse = all.filter(t => uses(t) > 0).sort((a, b) => uses(b) - uses(a) || a.index - b.index)
        if (root.scripture.translation !== exclude)
            add(all[root.scripture.translation])
        if (root.scripture.secondTranslation >= 0 && exclude >= 0)
            add(all[root.scripture.secondTranslation])
        for (const t of byUse)
            add(t)
        for (const id of root.recentIds)
            add(all.find(t => t.id === id))
        for (const t of all)
            add(t)
        // Most used first; the rest in the bundled order.
        return picked.sort((a, b) => uses(b) - uses(a) || a.index - b.index)
    }
    function remember(index) {
        const t = root.scripture.translations[index]
        if (t)
            root.recentIds = [t.id].concat(root.recentIds.filter(id => id !== t.id)).slice(0, 8)
    }
    // The list: language headings, then that language's translations.
    function listRows() {
        const f = root.listFilter.trim().toLowerCase()
        const rows = root.scripture.translations.map((t, i) => Object.assign({ index: i, heading: false }, t))
            .filter(t => f === "" || (t.abbreviation + " " + t.title + " " + t.language).toLowerCase().includes(f))
            .filter(t => root.listMode !== "second" || t.index !== root.scripture.translation)
        rows.sort((a, b) => a.language === b.language ? a.index - b.index : a.language.localeCompare(b.language))
        const out = []
        for (const r of rows) {
            if (out.length === 0 || out[out.length - 1].language !== r.language)
                out.push({ heading: true, language: r.language, id: "h-" + r.language, index: -1, abbreviation: "", title: "" })
            out.push(r)
        }
        return out
    }
    function pickFromList(index) {
        if (root.listMode === "second")
            root.scripture.secondTranslation = index
        else
            root.scripture.selectTranslation(index)
        root.remember(index)
        root.listMode = ""
        root.listFilter = ""
        verseInput.forceActiveFocus()
    }
    // Into a part, all of it highlighted to type over.
    function focusPart(part) {
        part.forceActiveFocus()
        part.selectAll()
        root.wholeSelected = false
    }
    // The whole reference highlighted (a click on it, or the window opening):
    // typing a new book starts a new passage, the chapter and verses cleared.
    property bool wholeSelected: false
    // The first click on the reference selects all of it; the next clicks
    // place the cursor as usual.
    property bool clickSelects: true
    readonly property bool referenceFocused: bookInput.activeFocus || chapterInput.activeFocus || verseInput.activeFocus
    onReferenceFocusedChanged: if (!referenceFocused) { clickSelects = true; wholeSelected = false }
    function selectWhole() {
        focusPart(bookInput)
        root.wholeSelected = bookInput.text !== "" || chapterInput.text !== "" || verseInput.text !== ""
        root.clickSelects = false
    }
    // The book typed becomes its full name; on to the chapter.
    function acceptBook() {
        const full = root.scripture.bookFor(bookInput.text)
        if (full !== "")
            bookInput.text = full
        focusPart(chapterInput)
        refresh()
    }
    // Keys every part shares: Up to the book, Enter for Preview, Shift+Enter
    // to show it now, Escape to close.
    // The slide Enter last sent to Preview (Enter again shows it).
    property string previewedSlide: ""

    function handleCommonKey(event) {
        if (event.key === Qt.Key_Up) {
            focusPart(bookInput)
            return true
        }
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            if (bookInput.activeFocus && root.scripture.bookFor(bookInput.text) !== "")
                bookInput.text = root.scripture.bookFor(bookInput.text)
            // Only a book: its first verse ("j" and Enter is John 1:1).
            if (chapterInput.text === "") {
                chapterInput.text = "1"
                if (verseInput.text === "")
                    verseInput.text = "1"
            }
            refresh()
            // Enter previews; Enter again on the same slide shows it (as does
            // Shift+Enter at once).
            const slide = JSON.stringify(root.scripture.previewSlide)
            if ((event.modifiers & Qt.ShiftModifier) || (slide === root.previewedSlide && slide !== "{}")) {
                root.scripture.showNow()
                root.previewedSlide = ""
            } else {
                root.scripture.preview()
                root.previewedSlide = slide
            }
            // Sent: a click on the reference selects it all for the next one.
            root.clickSelects = true
            return true
        }
        if (event.key === Qt.Key_Escape) {
            root.close()
            return true
        }
        return false
    }

    function show() {
        Motion.windowOpened() // nothing animates while it opens
        visible = true
        raise()
        requestActivate()
        // The last passage stays, highlighted: typing starts a new one.
        selectWhole()
        root.clickSelects = true // a click selects it all again
    }
    function close() {
        visible = false
        root.closed()
    }
    onClosing: root.closed()

    // Glass (Plan ▾ → Appearance → Glass): this window's own backdrop (a
    // texture belongs to one window), with the dialog as one glass panel.
    readonly property Item glassBackdrop: glassBackdropLoader.item
    Loader {
        id: glassBackdropLoader
        anchors.fill: parent
        active: Theme.glass
        source: Theme.glass ? Qt.resolvedUrl("GlassBackdrop.qml") : ""
    }

    Rectangle {
        id: dialog
        objectName: "scriptureDialog"
        anchors.fill: parent
        anchors.margins: Theme.glass ? Theme.glassGap : 0
        color: Theme.panelFill
        Loader {
            anchors.fill: parent
            z: -1
            active: Theme.glass
            sourceComponent: GlassPanel {}
        }
        Accessible.role: Accessible.Dialog
        Accessible.name: qsTr("Scripture")

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Reference box.
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 16
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                spacing: 12

                LText {
                    text: qsTr("Scripture")
                    font.pixelSize: 15
                    font.bold: true
                }
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: 44
                    radius: 8
                    color: Theme.window
                    border.width: 2
                    border.color: root.scripture.error !== "" && root.referenceText !== "" && !root.suggesting ? Theme.live : Theme.next

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        spacing: 10
                        LText {
                            text: qsTr("Reference")
                            font.pixelSize: 12
                            color: Theme.textMuted
                        }
                        // The reference in three parts that stay put: book,
                        // chapter, verse(s). Typing the book fills in its name
                        // ("j" -> John); Space, Tab or Right moves on to the
                        // chapter and then the verse, each highlighted to type
                        // over; Left goes back one part, Up to the book.
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 0

                            TextInput {
                                id: bookInput
                                objectName: "scriptureReference"
                                Layout.preferredWidth: Math.max(contentWidth + 2, 40)
                                Layout.leftMargin: 5
                                color: Theme.text
                                selectionColor: Theme.next
                                selectedTextColor: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 16
                                Accessible.role: Accessible.EditableText
                                Accessible.name: qsTr("Book")
                                // The first click selects the whole reference.
                                MouseArea {
                                    anchors.fill: parent
                                    anchors.margins: -4
                                    enabled: root.clickSelects
                                    cursorShape: Qt.IBeamCursor
                                    onPressed: root.selectWhole()
                                }
                                // Each part looks like one: a quiet field, brighter
                                // while it has the keyboard.
                                Rectangle {
                                    z: -1
                                    anchors.fill: parent
                                    anchors.leftMargin: -5
                                    anchors.rightMargin: -5
                                    anchors.topMargin: -4
                                    anchors.bottomMargin: -4
                                    radius: 5
                                    color: parent.activeFocus ? Theme.selected : Theme.raised
                                    border.color: parent.activeFocus ? Theme.next : "transparent"
                                }
                                property bool skipFill: false
                                // Fills in the rest of the book's name, highlighted,
                                // so typing on simply replaces it.
                                onTextEdited: {
                                    root.clickSelects = false
                                    if (root.wholeSelected) {
                                        root.wholeSelected = false
                                        chapterInput.text = ""
                                        verseInput.text = ""
                                    }
                                    if (skipFill)
                                        skipFill = false
                                    else
                                        fillBook()
                                    root.refresh()
                                }
                                function fillBook() {
                                    const full = root.scripture.bookFor(text)
                                    const n = text.length
                                    if (full !== "" && n < full.length && full.toLowerCase().startsWith(text.toLowerCase())) {
                                        text = full
                                        select(n, full.length)
                                    }
                                }
                                // What was typed, without the name filled in after it.
                                readonly property string typed: selectedText !== "" && selectionEnd === text.length
                                                                ? text.substring(0, selectionStart) : text
                                Keys.onPressed: event => {
                                    if (event.key === Qt.Key_Backspace || event.key === Qt.Key_Delete) {
                                        skipFill = true
                                    } else if (event.key === Qt.Key_Space && /^\s*[1-3]\s*$/.test(typed)) {
                                        // "1 john": the number is part of the book's name.
                                        text = typed.trim() + " "
                                        cursorPosition = text.length
                                        fillBook()
                                        root.refresh()
                                        event.accepted = true
                                    } else if (event.key === Qt.Key_Space || event.key === Qt.Key_Tab
                                               || (event.key === Qt.Key_Right && (selectedText !== "" || cursorPosition === text.length))) {
                                        root.acceptBook()
                                        event.accepted = true
                                    } else if (/^[0-9]$/.test(event.text) && /[A-Za-z\u00C0-\u024F\u1E00-\u1EFF]/.test(typed)) {
                                        // "jn3": the number is the chapter.
                                        root.acceptBook()
                                        chapterInput.text = event.text
                                        root.refresh()
                                        event.accepted = true
                                    } else if (root.handleCommonKey(event)) {
                                        event.accepted = true
                                    }
                                }

                                LText {
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: bookInput.text === ""
                                    text: qsTr("Book")
                                    color: Theme.textMuted
                                    font.pixelSize: 16
                                }
                            }
                            // An abbreviation ("jn"): the book it means.
                            LText {
                                objectName: "scriptureSuggestion"
                                readonly property string full: bookInput.activeFocus ? root.scripture.bookFor(bookInput.text) : ""
                                visible: full !== "" && !full.toLowerCase().startsWith(bookInput.text.toLowerCase())
                                text: "→ " + full + "  "
                                color: Theme.textMuted
                                font.pixelSize: 16
                            }
                            TextInput {
                                id: chapterInput
                                objectName: "scriptureChapter"
                                Layout.preferredWidth: Math.max(contentWidth + 2, 12)
                                Layout.leftMargin: 14
                                color: Theme.text
                                selectionColor: Theme.next
                                selectedTextColor: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 16
                                validator: RegularExpressionValidator { regularExpression: /[0-9]{0,3}/ }
                                Accessible.role: Accessible.EditableText
                                Accessible.name: qsTr("Chapter")
                                // The first click selects the whole reference.
                                MouseArea {
                                    anchors.fill: parent
                                    anchors.margins: -4
                                    enabled: root.clickSelects
                                    cursorShape: Qt.IBeamCursor
                                    onPressed: root.selectWhole()
                                }
                                // Each part looks like one: a quiet field, brighter
                                // while it has the keyboard.
                                Rectangle {
                                    z: -1
                                    anchors.fill: parent
                                    anchors.leftMargin: -5
                                    anchors.rightMargin: -5
                                    anchors.topMargin: -4
                                    anchors.bottomMargin: -4
                                    radius: 5
                                    color: root.wholeSelected && parent.text !== "" ? Theme.next
                                           : parent.activeFocus ? Theme.selected : Theme.raised
                                    border.color: parent.activeFocus ? Theme.next : "transparent"
                                }
                                onTextEdited: { root.clickSelects = false; root.refresh() }
                                Keys.onPressed: event => {
                                    if (event.key === Qt.Key_Space || event.key === Qt.Key_Tab || event.key === Qt.Key_Right
                                        || event.text === ":" || event.text === ".") {
                                        root.focusPart(verseInput)
                                        event.accepted = true
                                    } else if (event.key === Qt.Key_Left || (event.key === Qt.Key_Backspace && text === "")) {
                                        root.focusPart(bookInput)
                                        event.accepted = true
                                    } else if (root.handleCommonKey(event)) {
                                        event.accepted = true
                                    }
                                }
                                LText {
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: chapterInput.text === ""
                                    text: "1"
                                    color: Theme.border
                                    font.pixelSize: 16
                                }
                            }
                            LText {
                                Layout.leftMargin: 7
                                Layout.rightMargin: 7
                                text: ":"
                                color: Theme.textMuted
                                font.pixelSize: 16
                            }
                            TextInput {
                                id: verseInput
                                objectName: "scriptureVerse"
                                Layout.preferredWidth: Math.max(contentWidth + 2, 28)
                                color: Theme.text
                                selectionColor: Theme.next
                                selectedTextColor: Theme.text
                                font.family: Theme.fontFamily
                                font.pixelSize: 16
                                validator: RegularExpressionValidator { regularExpression: /[0-9:\-–]{0,12}/ }
                                Accessible.role: Accessible.EditableText
                                Accessible.name: qsTr("Verses")
                                // The first click selects the whole reference.
                                MouseArea {
                                    anchors.fill: parent
                                    anchors.margins: -4
                                    enabled: root.clickSelects
                                    cursorShape: Qt.IBeamCursor
                                    onPressed: root.selectWhole()
                                }
                                // Each part looks like one: a quiet field, brighter
                                // while it has the keyboard.
                                Rectangle {
                                    z: -1
                                    anchors.fill: parent
                                    anchors.leftMargin: -5
                                    anchors.rightMargin: -5
                                    anchors.topMargin: -4
                                    anchors.bottomMargin: -4
                                    radius: 5
                                    color: root.wholeSelected && parent.text !== "" ? Theme.next
                                           : parent.activeFocus ? Theme.selected : Theme.raised
                                    border.color: parent.activeFocus ? Theme.next : "transparent"
                                }
                                onTextEdited: { root.clickSelects = false; root.refresh() }
                                Keys.onPressed: event => {
                                    if (event.key === Qt.Key_Space) {
                                        // A space means "to": "16 18" is 16-18.
                                        if (selectedText !== "")
                                            remove(selectionStart, selectionEnd)
                                        if (text !== "" && !/[-–:]$/.test(text)) {
                                            insert(cursorPosition, "-")
                                            root.refresh()
                                        }
                                        event.accepted = true
                                    } else if (event.key === Qt.Key_Left || (event.key === Qt.Key_Backspace && text === "")) {
                                        root.focusPart(chapterInput)
                                        event.accepted = true
                                    } else if (root.handleCommonKey(event)) {
                                        event.accepted = true
                                    }
                                }
                                LText {
                                    anchors.verticalCenter: parent.verticalCenter
                                    visible: verseInput.text === ""
                                    text: qsTr("all")
                                    color: Theme.border
                                    font.pixelSize: 16
                                }
                            }
                            Item { Layout.fillWidth: true }
                        }
                        LText {
                            objectName: "scriptureLabel"
                            Layout.maximumWidth: 320
                            text: root.suggesting ? root.hint
                                  : root.scripture.error !== "" && root.referenceText !== "" ? root.scripture.error
                                                                                       : root.scripture.label
                            color: root.scripture.error !== "" && !root.suggesting ? Theme.warnText : Theme.textMuted
                            font.pixelSize: 12
                        }
                    }
                }
                LButton {
                    objectName: "scriptureClose"
                    implicitWidth: 36
                    variant: "ghost"
                    text: "✕"
                    Accessible.name: qsTr("Close")
                    tip: qsTr("Close")
                    onClicked: root.close()
                }
            }

            LText {
                objectName: "scriptureStatus"
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                Layout.topMargin: -10
                Layout.bottomMargin: 8
                visible: text !== ""
                text: root.scripture.status
                font.pixelSize: 12
                color: root.scripture.liveSlide >= 0 ? Theme.liveText : Theme.textMuted
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

            // Translations.
            Flow {
                Layout.fillWidth: true
                Layout.margins: 12
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                spacing: 6

                LText {
                    height: 32
                    verticalAlignment: Text.AlignVCenter
                    rightPadding: 6
                    text: qsTr("Translation")
                    font.pixelSize: 12
                    color: Theme.textMuted
                }
                Repeater {
                    model: root.quickTranslations(-1)
                    delegate: Rectangle {
                        id: chip
                        required property var modelData
                        readonly property int index: modelData.index
                        readonly property bool chosen: index === root.scripture.translation

                        objectName: "translation-" + modelData.id
                        width: chipLabel.implicitWidth + root.chipPadding
                        height: 32
                        radius: 6
                        color: chosen ? Theme.rowSelected : Theme.raised
                        border.color: chosen ? Theme.next : Theme.border
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: modelData.title
                        Accessible.checked: chosen

                        LText {
                            id: chipLabel
                            anchors.centerIn: parent
                            text: chip.modelData.abbreviation
                            font.pixelSize: 12
                            font.weight: chip.chosen ? Font.DemiBold : Font.Normal
                            color: chip.chosen ? Theme.chosenText : Theme.text
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.scripture.selectTranslation(chip.index)
                                root.remember(chip.index)
                                verseInput.forceActiveFocus()
                            }
                        }
                    }
                }
                Rectangle {
                    objectName: "translationMore"
                    visible: root.scripture.translations.length > 8
                    width: moreLabel.implicitWidth + root.chipPadding
                    height: 32
                    radius: 6
                    color: Theme.raised
                    border.color: Theme.border
                    LText {
                        id: moreLabel
                        anchors.centerIn: parent
                        text: qsTr("All translations (%1) ▾").arg(root.scripture.translations.length)
                        font.pixelSize: 12
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.listMode = root.listMode === "primary" ? "" : "primary"
                    }
                }
                Rectangle {
                    objectName: "addBible"
                    width: addLabel.implicitWidth + root.chipPadding
                    height: 32
                    radius: 6
                    color: "transparent"
                    border.color: Theme.border
                    LText {
                        id: addLabel
                        anchors.centerIn: parent
                        text: qsTr("+ Add from folder…")
                        font.pixelSize: 12
                        color: Theme.link
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: folderDialog.active = true
                    }
                }
                // One file: Zefania or OpenSong XML, USFX, or OpenLP's
                // verses.csv (with books.csv beside it).
                Rectangle {
                    objectName: "addBibleFile"
                    width: addFileLabel.implicitWidth + root.chipPadding
                    height: 32
                    radius: 6
                    color: "transparent"
                    border.color: Theme.border
                    LText {
                        id: addFileLabel
                        anchors.centerIn: parent
                        text: qsTr("+ Add from file…")
                        font.pixelSize: 12
                        color: Theme.link
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: fileDialog.active = true
                    }
                }
                LText {
                    height: 32
                    verticalAlignment: Text.AlignVCenter
                    visible: text !== ""
                    text: root.scripture.addSummary
                    font.pixelSize: 12
                    color: Theme.textMuted
                }
            }

            // A second translation side by side (e.g. English and Yorùbá).
            Flow {
                objectName: "sideBySideRow"
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                Layout.bottomMargin: 12
                spacing: 6
                visible: root.scripture.translations.length > 1

                LText {
                    height: 32
                    verticalAlignment: Text.AlignVCenter
                    rightPadding: 6
                    text: qsTr("Side by side with")
                    font.pixelSize: 12
                    color: Theme.textMuted
                }
                Repeater {
                    // "Off", then every translation but the chosen one.
                    model: [{ index: -1, abbreviation: qsTr("Off"), id: "off" }].concat(
                               root.quickTranslations(root.scripture.translation))
                    delegate: Rectangle {
                        id: secondChip
                        required property var modelData
                        readonly property bool chosen: modelData.index === root.scripture.secondTranslation
                                                       || (modelData.index === -1 && root.scripture.secondTranslation === root.scripture.translation)
                        objectName: "second-" + modelData.id
                        width: secondLabel.implicitWidth + root.chipPadding
                        height: 32
                        radius: 6
                        color: chosen ? Theme.rowSelected : Theme.raised
                        border.color: chosen ? Theme.next : Theme.border
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: qsTr("Side by side with %1").arg(modelData.abbreviation)
                        Accessible.checked: chosen
                        LText {
                            id: secondLabel
                            anchors.centerIn: parent
                            text: secondChip.modelData.abbreviation
                            font.pixelSize: 12
                            font.weight: secondChip.chosen ? Font.DemiBold : Font.Normal
                            color: secondChip.chosen ? Theme.chosenText : Theme.text
                        }
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.scripture.secondTranslation = secondChip.modelData.index
                                if (secondChip.modelData.index >= 0)
                                    root.remember(secondChip.modelData.index)
                                verseInput.forceActiveFocus()
                            }
                        }
                    }
                }
                Rectangle {
                    objectName: "secondMore"
                    visible: root.scripture.translations.length > 8
                    width: secondMoreLabel.implicitWidth + root.chipPadding
                    height: 32
                    radius: 6
                    color: Theme.raised
                    border.color: Theme.border
                    LText {
                        id: secondMoreLabel
                        anchors.centerIn: parent
                        text: qsTr("Other… ▾")
                        font.pixelSize: 12
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.listMode = root.listMode === "second" ? "" : "second"
                    }
                }
            }

            // How the slides are made: always in view above the verses and the preview.
            Flow {
                objectName: "scriptureOptionsRow"
                Layout.fillWidth: true
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                Layout.bottomMargin: 12
                spacing: 18
                Row {
                    spacing: 6
                    LText {
                        text: qsTr("Verses per slide")
                        font.pixelSize: 12
                        color: Theme.textMuted
                        rightPadding: 6
                        height: 32
                        verticalAlignment: Text.AlignVCenter
                    }
                    Repeater {
                        model: [1, 2, 0]
                        delegate: LButton {
                            required property int modelData
                            objectName: "versesPerSlide-" + modelData
                            implicitHeight: 32
                            radius: 6
                            text: modelData === 0 ? qsTr("Fit to slide") : String(modelData)
                            variant: root.scripture.versesPerSlide === modelData ? "primary" : "default"
                            onClicked: {
                                root.scripture.versesPerSlide = modelData
                                verseInput.forceActiveFocus()
                            }
                        }
                    }
                    LButton {
                        objectName: "keepReading"
                        implicitHeight: 32
                        radius: 6
                        text: qsTr("Keep reading")
                        variant: root.scripture.keepReading ? "primary" : "default"
                        tip: qsTr("Next on the last slide goes on to the following verse")
                        Accessible.checkable: true
                        Accessible.checked: root.scripture.keepReading
                        onClicked: {
                            root.scripture.keepReading = !root.scripture.keepReading
                            verseInput.forceActiveFocus()
                        }
                    }
                }
                Row {
                    spacing: 6
                    LText {
                        text: qsTr("Reference")
                        font.pixelSize: 12
                        color: Theme.textMuted
                        rightPadding: 6
                        height: 32
                        verticalAlignment: Text.AlignVCenter
                    }
                    Repeater {
                        model: [{ value: "below", label: qsTr("Below text") },
                                { value: "above", label: qsTr("Above text") },
                                { value: "lowerThird", label: qsTr("Lower third") }]
                        delegate: LButton {
                            required property var modelData
                            objectName: "referencePosition-" + modelData.value
                            implicitHeight: 32
                            radius: 6
                            text: modelData.label
                            variant: root.scripture.referencePosition === modelData.value ? "primary" : "default"
                            onClicked: {
                                root.scripture.referencePosition = modelData.value
                                verseInput.forceActiveFocus()
                            }
                        }
                    }
                }
                Row {
                    spacing: 6
                    LText {
                        text: qsTr("Copyright line")
                        font.pixelSize: 12
                        color: Theme.textMuted
                        rightPadding: 6
                        height: 32
                        verticalAlignment: Text.AlignVCenter
                    }
                    LButton {
                        objectName: "copyrightOn"
                        implicitHeight: 32
                        radius: 6
                        text: qsTr("Show")
                        variant: root.scripture.showCopyright ? "primary" : "default"
                        onClicked: { root.scripture.showCopyright = true; verseInput.forceActiveFocus() }
                    }
                    LButton {
                        objectName: "copyrightOff"
                        implicitHeight: 32
                        radius: 6
                        text: qsTr("Hide")
                        variant: root.scripture.showCopyright ? "default" : "primary"
                        onClicked: { root.scripture.showCopyright = false; verseInput.forceActiveFocus() }
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

            // Two equal columns: verses, then preview and options.
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                // Verses.
                Flickable {
                    width: parent.width / 2
                    height: parent.height
                    clip: true
                    contentHeight: verseColumn.height + 32
                    boundsBehavior: Flickable.StopAtBounds

                    Column {
                        id: verseColumn
                        x: 20
                        y: 16
                        width: parent.width - 40
                        spacing: 8
                    // One verse back or on (on the screen too if it was sent there),
                    // a bookmark, and the passages used lately or bookmarked.
                    Flow {
                        objectName: "scriptureQuickRow"
                        width: parent.width
                        spacing: 6
                        LButton {
                            objectName: "versePrevious"
                            text: "◀ " + root.scripture.verseBefore
                            enabled: root.scripture.verseBefore !== ""
                            tip: qsTr("Show the verse before this passage instead")
                            Accessible.name: tip
                            implicitHeight: 28
                            radius: 6
                            fontSize: 11
                            onClicked: root.setParts(root.scripture.step(-1))
                        }
                        LButton {
                            objectName: "verseNext"
                            text: root.scripture.verseAfter + " ▶"
                            enabled: root.scripture.verseAfter !== ""
                            tip: qsTr("Show the verse after this passage instead")
                            Accessible.name: tip
                            implicitHeight: 28
                            radius: 6
                            fontSize: 11
                            onClicked: root.setParts(root.scripture.step(1))
                        }
                        LButton {
                            objectName: "bookmarkToggle"
                            text: root.scripture.bookmarked ? qsTr("★ Bookmarked") : qsTr("☆ Bookmark")
                            variant: root.scripture.bookmarked ? "primary" : "default"
                            enabled: root.scripture.label !== ""
                            implicitHeight: 28
                            radius: 6
                            fontSize: 11
                            onClicked: root.scripture.toggleBookmark()
                        }
                        LText {
                            visible: root.scripture.bookmarks.length > 0
                            height: 28
                            leftPadding: 8
                            verticalAlignment: Text.AlignVCenter
                            text: qsTr("Bookmarks")
                            font.pixelSize: 11
                            color: Theme.textMuted
                        }
                        Repeater {
                            model: root.scripture.bookmarks
                            delegate: LButton {
                                required property var modelData
                                required property int index
                                objectName: "bookmark-" + index
                                text: "★ " + modelData.label
                                implicitHeight: 28
                                radius: 14
                                fontSize: 11
                                onClicked: root.setParts(modelData)
                                id: bookmarkChip
                                ContextArea {
                                    onRequested: (x, y, keyboard) => {
                                        const at = bookmarkChip.index
                                        const parts = bookmarkChip.modelData
                                        root.openPassageMenu(bookmarkChip, x, y, keyboard, () => root.setParts(parts), [
                                            { name: "passageMenuRemove", text: qsTr("Remove bookmark"),
                                              danger: true, confirm: true,
                                              run: () => root.scripture.removeBookmark(at) }
                                        ])
                                    }
                                }
                            }
                        }
                        LText {
                            visible: root.scripture.recent.length > 0
                            height: 28
                            leftPadding: 8
                            verticalAlignment: Text.AlignVCenter
                            text: qsTr("Recent")
                            font.pixelSize: 11
                            color: Theme.textMuted
                        }
                        Repeater {
                            model: root.scripture.recent.slice(0, 6)
                            delegate: LButton {
                                required property var modelData
                                required property int index
                                objectName: "recent-" + index
                                text: modelData.label
                                variant: "ghost"
                                implicitHeight: 28
                                radius: 14
                                fontSize: 11
                                onClicked: root.setParts(modelData)
                                id: recentChip
                                ContextArea {
                                    onRequested: (x, y, keyboard) => {
                                        const parts = recentChip.modelData
                                        root.openPassageMenu(recentChip, x, y, keyboard, () => root.setParts(parts), [
                                            { name: "passageMenuBookmark", text: qsTr("Bookmark"), run: () => {
                                                  root.setParts(parts)
                                                  if (!root.scripture.bookmarked)
                                                      root.scripture.toggleBookmark()
                                              } }
                                        ])
                                    }
                                }
                            }
                        }
                    }


                        // Finding a verse by its words ("love one another";
                        // a phrase in quotes), in the chosen translation.
                        SearchField {
                            id: findField
                            objectName: "scriptureFind"
                            inputName: "scriptureFindText"
                            width: parent.width
                            placeholder: qsTr("Find words, e.g. love one another")
                            onTextChanged: findTimer.restart()
                            onAccepted: { findTimer.stop(); root.scripture.findWords(text) }
                            Timer {
                                id: findTimer
                                interval: 250
                                onTriggered: root.scripture.findWords(findField.text)
                            }
                        }
                        LText {
                            objectName: "scriptureFindSummary"
                            width: parent.width
                            visible: root.scripture.wordQuery.trim() !== ""
                            text: root.scripture.wordSummary
                            font.pixelSize: 11
                            color: Theme.textMuted
                        }
                        Repeater {
                            model: root.searching ? root.scripture.wordResults : []
                            delegate: Rectangle {
                                id: hitRow
                                required property var modelData
                                required property int index
                                objectName: "wordResult-" + index
                                readonly property bool chosen: root.scripture.label === modelData.label
                                width: verseColumn.width
                                height: hitText.implicitHeight + 20
                                radius: 8
                                color: chosen ? Theme.rowSelected : hitMouse.containsMouse ? Theme.raised : "transparent"
                                border.color: chosen ? Theme.next : "transparent"
                                LText {
                                    id: hitText
                                    x: 12
                                    y: 10
                                    width: parent.width - 24
                                    text: "<b>" + root.escaped(hitRow.modelData.label) + "</b>  " + root.escaped(hitRow.modelData.text)
                                    textFormat: Text.StyledText
                                    wrapMode: Text.WordWrap
                                    elide: Text.ElideNone
                                    maximumLineCount: 3
                                    lineHeight: 1.3
                                }
                                MouseArea {
                                    id: hitMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    // Into the reference: the passage shows,
                                    // ready for Preview or Show live.
                                    onClicked: root.fillParts(hitRow.modelData)
                                    onDoubleClicked: root.scripture.showNow()
                                }
                                ContextArea {
                                    onRequested: (x, y, keyboard) => {
                                        const hit = hitRow.modelData
                                        const text = hit.label + " " + hit.text
                                        root.openPassageMenu(hitRow, x, y, keyboard, () => root.fillParts(hit), [
                                            { name: "passageMenuCopy", text: qsTr("Copy text"),
                                              run: () => clipboard.put(text) }
                                        ])
                                    }
                                }
                            }
                        }

                        SectionLabel {
                            visible: !root.searching
                            text: root.scripture.versesPerSlide === 1 ? qsTr("SLIDES · ONE VERSE EACH")
                                  : root.scripture.versesPerSlide === 2 ? qsTr("SLIDES · TWO VERSES EACH")
                                                                        : qsTr("SLIDES · AS MANY VERSES AS FIT")
                        }
                        LText {
                            width: parent.width
                            visible: root.scripture.verses.length === 0 && !root.searching
                            text: root.referenceText === "" ? qsTr("Type a book above (j for John), then the chapter and verse.")
                                  : root.suggesting ? root.hint
                                  : root.scripture.error
                            wrapMode: Text.WordWrap
                            color: Theme.textMuted
                        }
                        LText {
                            width: parent.width
                            visible: !root.searching && root.scripture.verses.length > 0
                            text: qsTr("Click a slide to preview it, double-click to show it live.")
                            wrapMode: Text.WordWrap
                            font.pixelSize: 11
                            color: Theme.textMuted
                        }
                        Repeater {
                            id: verseRepeater
                            model: root.searching ? [] : root.scripture.slideRows
                            delegate: Rectangle {
                                id: verseRow
                                required property var modelData
                                required property int index
                                objectName: "verse-" + index
                                readonly property bool onAir: index === root.scripture.liveSlide
                                readonly property bool isNext: !onAir && index === root.scripture.nextSlide
                                width: verseColumn.width
                                height: verseNumber.implicitHeight + verseText.implicitHeight + 28
                                radius: 8
                                // Filled: the slide the preview shows. Outlined:
                                // on the screen (live), and what Next shows.
                                color: index === root.scripture.page ? Theme.rowSelected : Theme.raised
                                border.width: onAir || isNext ? 2 : 0
                                border.color: onAir ? Theme.live : Theme.next
                                Accessible.role: Accessible.Button
                                Accessible.name: verseNumber.text + " " + modelData.text
                                Accessible.onPressAction: root.scripture.selectSlide(index)

                                LText {
                                    id: verseNumber
                                    x: 12
                                    y: 10
                                    text: (verseRow.index + 1) + " · " + verseRow.modelData.label
                                    font.pixelSize: 12
                                    font.bold: true
                                    color: Theme.chosenText
                                }
                                LText {
                                    id: verseText
                                    x: 12
                                    y: verseNumber.y + verseNumber.implicitHeight + 4
                                    width: parent.width - 24
                                    text: verseRow.modelData.text
                                    wrapMode: Text.WordWrap
                                    elide: Text.ElideNone
                                    lineHeight: 1.4
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: root.scripture.selectSlide(verseRow.index)
                                    onDoubleClicked: root.scripture.showSlide(verseRow.index)
                                }
                                ContextArea {
                                    onRequested: (x, y, keyboard) => root.openVerseMenu(verseRow, x, y, keyboard)
                                }
                            }
                        }
                    }
                }

                Rectangle { x: parent.width / 2; width: 1; height: parent.height; color: Theme.border }

                // Preview and options.
                // The slide preview takes the column's full width (16:9) so its
                // words can be read; on a short window the options under it
                // scroll rather than the preview shrinking.
                Flickable {
                    objectName: "scripturePreviewColumn"
                    x: parent.width / 2 + 21
                    y: 16
                    width: parent.width / 2 - 41
                    height: parent.height - 32
                    contentHeight: previewColumn.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    // The options under the preview scroll: a bar says so.
                    Controls.ScrollBar.vertical: LScrollBar { objectName: "scriptureScroll" }
                ColumnLayout {
                    id: previewColumn
                    width: parent.width - 10 // beside the scroll bar
                    spacing: 12

                    SectionLabel { text: qsTr("SLIDE PREVIEW") }
                    Rectangle {
                        objectName: "scripturePreview"
                        Layout.fillWidth: true
                        Layout.preferredHeight: width * 9 / 16
                        radius: 8
                        color: Theme.slideBackground
                        // Click: in Preview. Double-click: on the screen now.
                        MouseArea {
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            onClicked: { root.scripture.preview(); root.clickSelects = true }
                            onDoubleClicked: root.scripture.showNow()
                        }
                        // The slide chosen, drawn as the output draws it (theme,
                        // fitted size, side by side columns), shrunk to fit.
                        SlideFrame {
                            objectName: "scriptureSlidePreview"
                            anchors.centerIn: parent
                            height: Math.min(parent.height, parent.width * 9 / 16)
                            width: height * 16 / 9
                            text: root.scripture.previewSlide.text || ""
                            slideStyle: root.scripture.previewSlide.style || ({})
                            footer: root.scripture.previewSlide.footer || ""
                            emphasis: root.scripture.previewSlide.emphasis || []
                            elements: root.scripture.previewSlide.elements || []
                            frameWidth: 0
                        }
                        // No passage (nothing typed, or a reference that was not
                        // understood): say so rather than show a bare black box.
                        LText {
                            objectName: "scripturePreviewEmpty"
                            anchors.fill: parent
                            anchors.margins: 16
                            visible: (root.scripture.previewSlide.text || "") === ""
                                     && (root.scripture.previewSlide.elements || []).length === 0
                            text: root.scripture.error !== "" && root.referenceText !== "" && !root.suggesting
                                  ? root.scripture.error
                                  : qsTr("The slide shows here once a passage is found.")
                            color: Theme.slideCaption
                            font.pixelSize: 12
                            wrapMode: Text.WordWrap
                            horizontalAlignment: Text.AlignHCenter
                            verticalAlignment: Text.AlignVCenter
                        }
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        visible: root.scripture.slideRows.length > 0
                        spacing: 8
                        LButton {
                            objectName: "previewPageBack"
                            implicitHeight: 28
                            implicitWidth: 36
                            text: "‹"
                            tip: qsTr("Preview the slide before")
                            Accessible.name: tip
                            enabled: root.scripture.page > 0
                            onClicked: root.scripture.selectSlide(root.scripture.page - 1)
                        }
                        LText {
                            objectName: "previewPagePosition"
                            Layout.fillWidth: true
                            horizontalAlignment: Text.AlignHCenter
                            text: qsTr("Slide %1 of %2").arg(root.scripture.page + 1).arg(root.scripture.slideRows.length)
                            font.pixelSize: 12
                            color: Theme.textMuted
                        }
                        LButton {
                            objectName: "previewPageForward"
                            implicitHeight: 28
                            implicitWidth: 36
                            text: "›"
                            tip: qsTr("Preview the next slide")
                            Accessible.name: tip
                            enabled: root.scripture.page + 1 < root.scripture.slideRows.length
                            onClicked: root.scripture.selectSlide(root.scripture.page + 1)
                        }
                    }
                    LText {
                        objectName: "scriptureCopyright"
                        Layout.fillWidth: true
                        text: root.scripture.copyright
                        wrapMode: Text.WordWrap
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }
                    LText {
                        Layout.fillWidth: true
                        visible: !root.scripture.showCopyright
                        text: qsTr("CC BY-SA Bibles keep a short credit on the first slide (their licence asks for it).")
                        wrapMode: Text.WordWrap
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }

                    // Emphasis: select words below (or put the cursor in a
                    // word) and make them bold, underlined or coloured. It
                    // goes to the slide on the screen while a passage shows,
                    // else to this preview's first slide.
                    SectionLabel { text: qsTr("EMPHASIS"); Layout.topMargin: 6 }
                    LText {
                        objectName: "emphasisLabel"
                        Layout.fillWidth: true
                        text: root.scripture.emphasisLabel
                        wrapMode: Text.WordWrap
                        font.pixelSize: 11
                        color: root.scripture.emphasisWhere === "live" ? Theme.liveText : Theme.textMuted
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: Math.min(120, emphasisEdit.contentHeight + 16)
                        visible: root.scripture.emphasisWhere !== ""
                        radius: 6
                        color: Theme.sunken
                        border.color: emphasisEdit.activeFocus ? Theme.accent : Theme.border
                        Flickable {
                            anchors.fill: parent
                            anchors.margins: 8
                            clip: true
                            contentHeight: emphasisEdit.contentHeight
                            boundsBehavior: Flickable.StopAtBounds
                            TextEdit {
                                id: emphasisEdit
                                objectName: "emphasisText"
                                width: parent.width
                                text: root.scripture.emphasisText
                                textFormat: TextEdit.PlainText
                                readOnly: true
                                selectByMouse: true
                                persistentSelection: true
                                wrapMode: TextEdit.Wrap
                                color: Theme.text
                                selectionColor: Theme.accent
                                selectedTextColor: Theme.textOnAccent
                                font.pixelSize: 13
                            }
                        }
                    }
                    Flow {
                        objectName: "emphasisRow"
                        Layout.fillWidth: true
                        visible: root.scripture.emphasisWhere !== ""
                        spacing: 6
                        LButton {
                            objectName: "emphasisBold"
                            implicitHeight: 28
                            text: qsTr("Bold")
                            onClicked: root.emphasise("bold", "")
                        }
                        LButton {
                            objectName: "emphasisUnderline"
                            implicitHeight: 28
                            text: qsTr("Underline")
                            onClicked: root.emphasise("underline", "")
                        }
                        Item {
                            width: emphasisSwatches.width
                            height: 28
                            ColourSwatches {
                                id: emphasisSwatches
                                name: "emphasisColour"
                                anchors.verticalCenter: parent.verticalCenter
                                colours: ["#FFD24A", "#F2C38B", "#F08A24", "#7CC4FF", "#8FD694"]
                                onPicked: colour => root.emphasise("colour", colour)
                            }
                        }
                        LButton {
                            objectName: "emphasisClear"
                            implicitHeight: 28
                            text: qsTr("Clear emphasis")
                            enabled: root.scripture.emphasisSpans.length > 0
                            onClicked: root.emphasise("clear", "")
                        }
                    }
                    LText {
                        Layout.fillWidth: true
                        visible: root.scripture.emphasisWhere !== ""
                        text: qsTr("Select words above, or click in a word, then choose. Clear emphasis with nothing selected clears the whole slide.")
                        wrapMode: Text.WordWrap
                        font.pixelSize: 11
                        color: Theme.textMuted
                    }

                    // Reading verse by verse: the passage on the screen moves on
                    // by itself. Only the operator sees this; the output does not.
                    SectionLabel { text: qsTr("AUTO-ADVANCE"); Layout.topMargin: 6 }
                    Flow {
                        objectName: "readingRow"
                        Layout.fillWidth: true
                        spacing: 6
                        LButton {
                            objectName: "readingToggle"
                            implicitHeight: 28
                            text: root.controller && root.controller.readingOn ? qsTr("Stop auto-advance") : qsTr("Auto-advance")
                            variant: root.controller && root.controller.readingOn ? "primary" : "default"
                            enabled: root.controller !== null && (root.controller.readingOn || root.controller.readingCanStart)
                            onClicked: root.controller.readingOn ? root.controller.stopReading() : root.controller.startReading()
                        }
                        LButton {
                            objectName: "readingPause"
                            implicitHeight: 28
                            visible: root.controller !== null && root.controller.readingOn
                            text: root.controller && root.controller.readingPaused ? qsTr("Resume") : qsTr("Pause")
                            onClicked: root.controller.readingPaused ? root.controller.resumeReading() : root.controller.pauseReading()
                        }
                    }
                    Flow {
                        objectName: "readingPaceRow"
                        Layout.fillWidth: true
                        spacing: 6
                        LText {
                            text: qsTr("Pace")
                            font.pixelSize: 12
                            color: Theme.textMuted
                            height: 28
                            rightPadding: 4
                            verticalAlignment: Text.AlignVCenter
                        }
                        LButton {
                            objectName: "readingPaceAuto"
                            implicitHeight: 28
                            text: qsTr("By length")
                            variant: root.controller && root.controller.readingPace === 0 ? "primary" : "default"
                            onClicked: root.controller.readingPace = 0
                        }
                        LButton {
                            objectName: "readingPaceDown"
                            implicitHeight: 28
                            text: "−"
                            Accessible.name: qsTr("Slower: fewer seconds")
                            tip: qsTr("Slower: fewer seconds")
                            enabled: root.controller !== null && root.controller.readingSlideSeconds > 5
                            onClicked: root.controller.readingPace = Math.max(5, root.controller.readingSlideSeconds - 5)
                        }
                        LText {
                            objectName: "readingPaceValue"
                            height: 28
                            verticalAlignment: Text.AlignVCenter
                            font.pixelSize: 12
                            color: Theme.text
                            text: root.controller ? qsTr("%1 s a slide").arg(root.controller.readingSlideSeconds) : ""
                        }
                        LButton {
                            objectName: "readingPaceUp"
                            implicitHeight: 28
                            text: "+"
                            Accessible.name: qsTr("More seconds a slide")
                            tip: qsTr("More seconds a slide")
                            enabled: root.controller !== null && root.controller.readingSlideSeconds < 60
                            onClicked: root.controller.readingPace = Math.min(60, root.controller.readingSlideSeconds + 5)
                        }
                    }
                    // How far through this slide's time (operator only).
                    Rectangle {
                        objectName: "readingProgress"
                        Layout.fillWidth: true
                        Layout.preferredHeight: 4
                        radius: 2
                        color: Theme.border
                        visible: root.controller !== null && root.controller.readingOn
                        Rectangle {
                            id: readingBar
                            height: parent.height
                            radius: 2
                            color: Theme.accent
                            property real progress: 0
                            width: parent.width * progress
                        }
                        Timer {
                            interval: 100
                            repeat: true
                            running: parent.visible && root.visible
                            triggeredOnStart: true
                            onTriggered: readingBar.progress = root.controller.readingProgress()
                        }
                    }
                    LText {
                        objectName: "readingStatus"
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        font.pixelSize: 11
                        color: Theme.textMuted
                        text: root.controller === null ? ""
                              : root.controller.readingOn ? root.readingStatusText
                              : root.controller.readingCanStart ? qsTr("Moves the passage on the screen to its next slide by itself and stops at the last. Next, Previous, Black or another item stops it.")
                              : qsTr("Show a passage of more than one slide to use it.")
                        Timer {
                            interval: 500
                            repeat: true
                            running: root.controller !== null && root.controller.readingOn && root.visible
                            onTriggered: root.readingStatusText = root.controller.readingStatus
                        }
                    }
                }
                }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 14
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                spacing: 8
                LButton {
                    objectName: "scripturePrevious"
                    text: qsTr("‹ Previous")
                    tip: qsTr("Previous live slide (Page Up)")
                    enabled: root.scripture.liveSlide >= 0
                    onClicked: root.scripture.goPrevious()
                }
                LButton {
                    objectName: "scriptureNext"
                    text: qsTr("Next ›")
                    tip: qsTr("Next live slide (Page Down)")
                    enabled: root.scripture.liveSlide >= 0
                    onClicked: root.scripture.goNext()
                }
                Item { Layout.fillWidth: true }
                LButton {
                    objectName: "scriptureAddToPlan"
                    text: qsTr("Add to plan")
                    enabled: root.scripture.label !== ""
                    onClicked: root.scripture.addToPlan()
                }
                LButton {
                    objectName: "scripturePreviewButton"
                    text: qsTr("Preview")
                    tip: qsTr("Enter")
                    enabled: root.scripture.label !== ""
                    onClicked: root.scripture.preview()
                }
                LButton {
                    objectName: "scriptureShowNow"
                    text: qsTr("Show live")
                    tip: qsTr("Shift+Enter, or Enter twice")
                    variant: "primary"
                    enabled: root.scripture.label !== ""
                    onClicked: { root.scripture.showNow(); root.clickSelects = true }
                }
            }
        }
    }

    // All translations, grouped by language, with a filter. A click outside
    // or Escape closes it.
    MouseArea {
        anchors.fill: parent
        visible: root.listMode !== ""
        z: 50
        onClicked: { root.listMode = ""; root.listFilter = "" }
    }
    Rectangle {
        objectName: "translationList"
        visible: root.listMode !== ""
        z: 51
        x: 20
        y: 120
        width: Math.min(520, root.width - 40)
        height: Math.min(listColumn.implicitHeight + 16, root.height - y - 20)
        radius: 8
        color: Theme.window
        border.color: Theme.border
        onVisibleChanged: if (visible) listFilterField.focusInput()
        ColumnLayout {
            id: listColumn
            anchors.fill: parent
            anchors.margins: 8
            spacing: 6
            SearchField {
                id: listFilterField
                objectName: "translationFilter"
                inputName: "translationFilterText"
                Layout.fillWidth: true
                placeholder: root.listMode === "second" ? qsTr("Side by side with… (type to filter)")
                                                         : qsTr("Type a language or name to filter")
                text: root.listFilter
                onTextChanged: root.listFilter = text
                onAccepted: {
                    const rows = root.listRows().filter(r => !r.heading)
                    if (rows.length > 0)
                        root.pickFromList(rows[0].index)
                }
            }
            ListView {
                id: translationListView
                Layout.fillWidth: true
                Layout.preferredHeight: Math.min(contentHeight, 420)
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                model: root.listMode !== "" ? root.listRows() : []
                delegate: Rectangle {
                    id: listRow
                    required property var modelData
                    objectName: modelData.heading ? "translationHeading-" + modelData.language : "translationItem-" + modelData.id
                    width: translationListView.width
                    height: modelData.heading ? 26 : 34
                    radius: 6
                    color: !modelData.heading && rowMouse.containsMouse ? Theme.raised : "transparent"
                    readonly property bool chosen: !modelData.heading
                                                   && modelData.index === (root.listMode === "second" ? root.scripture.secondTranslation
                                                                                                      : root.scripture.translation)
                    SectionLabel {
                        visible: listRow.modelData.heading
                        anchors.left: parent.left
                        anchors.leftMargin: 8
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 4
                        text: listRow.modelData.language.toUpperCase()
                    }
                    RowLayout {
                        visible: !listRow.modelData.heading
                        anchors.fill: parent
                        anchors.leftMargin: 16
                        anchors.rightMargin: 8
                        spacing: 10
                        LText {
                            Layout.preferredWidth: 110
                            text: listRow.modelData.abbreviation
                            font.weight: listRow.chosen ? Font.Bold : Font.DemiBold
                            color: listRow.chosen ? Theme.chosenText : Theme.text
                        }
                        LText {
                            Layout.fillWidth: true
                            text: listRow.modelData.title
                            font.pixelSize: 12
                            color: Theme.textMuted
                        }
                    }
                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        enabled: !listRow.modelData.heading
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.pickFromList(listRow.modelData.index)
                    }
                }
            }
        }
        Keys.onEscapePressed: { root.listMode = ""; root.listFilter = "" }
    }

    Loader {
        id: folderDialog
        active: false
        sourceComponent: FolderDialog {
            title: qsTr("Add a Bible from a folder (USFM files, or OpenLP books.csv and verses.csv)")
            Component.onCompleted: open()
            onAccepted: {
                root.scripture.addBible(selectedFolder)
                folderDialog.active = false
            }
            onRejected: folderDialog.active = false
        }
    }
    Loader {
        id: fileDialog
        active: false
        sourceComponent: FileDialog {
            title: qsTr("Add a Bible from a file")
            nameFilters: [qsTr("Bibles (*.xml *.xmm *.usfx *.csv)"), qsTr("All files (*)")]
            Component.onCompleted: open()
            onAccepted: {
                root.scripture.addBible(selectedFile)
                fileDialog.active = false
            }
            onRejected: fileDialog.active = false
        }
    }
}
