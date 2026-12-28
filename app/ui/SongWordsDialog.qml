import QtQuick
import QtQuick.Layouts
import Lumen.Slides

// The song words dialog, laid out as design/mockups/SongWords.html: a new
// song typed or pasted in (Library > New song), or a song's words edited
// (Edit words on a library song or a plan item). Lumen reads the words as
// they are typed (SongWordsController, C++: the importer's rules and the
// library's slide split) and shows the parts beside them, and each slide in
// the song's theme. Slide design stays in Edit mode.
Item {
    id: root
    // A part's name in its colour: the pale tint made for dark panels, or in
    // Light a darker shade that reads on the light panels.
    function partText(colour, paleColour) {
        return Theme.dark ? paleColour : Qt.darker(colour, 1.7)
    }

    required property QtObject controller
    readonly property QtObject words: controller ? controller.songWords : null
    signal closed()

    anchors.fill: parent
    z: 900
    visible: words !== null && words.open
    objectName: "songWordsDialog"

    property string tab: "words"
    property string openPicker: "" // "theme", "font", "background" or ""

    onVisibleChanged: {
        if (visible) {
            Motion.windowOpened() // nothing animates while it opens
            tab = "words"
            openPicker = ""
            wordsEdit.text = root.words.text
            wordsEdit.cursorPosition = 0
            if (root.words.editing)
                wordsEdit.forceActiveFocus()
            else
                titleField.input.forceActiveFocus()
            wordsFlick.contentY = 0
        } else {
            root.closed()
        }
    }

    function save() {
        if (root.words.canSave)
            root.words.save()
    }
    function cancel() {
        root.words.cancel()
    }
    // The line the caret is on, and the slide it shows.
    function caretLine() {
        const t = wordsEdit.text
        let n = 0
        const end = Math.min(wordsEdit.cursorPosition, t.length)
        for (let i = 0; i < end; ++i)
            if (t.charCodeAt(i) === 10)
                ++n
        return n
    }
    function followCaret() {
        const s = root.words.slideAtLine(caretLine())
        if (s >= 0)
            root.words.slide = s
    }
    function gotoSlide(index) {
        const count = root.words.slides.length
        if (count === 0)
            return
        const i = Math.max(0, Math.min(count - 1, index))
        root.words.slide = i
        const line = root.words.lineOfSlide(i)
        const starts = root.words.lineStarts
        if (line >= 0 && line < starts.length && root.tab === "words") {
            wordsEdit.cursorPosition = Math.min(starts[line], wordsEdit.length)
            const y = lineTop(line)
            if (y < wordsFlick.contentY + 20 || y > wordsFlick.contentY + wordsFlick.height - 60)
                wordsFlick.contentY = Math.max(0, Math.min(y - 80, wordsFlick.contentHeight - wordsFlick.height))
            wordsEdit.forceActiveFocus()
        }
        root.words.slide = i
    }
    function replaceWords(result) {
        wordsEdit.text = result.text
        wordsEdit.cursorPosition = Math.min(result.cursor, wordsEdit.length)
        root.words.text = result.text
        root.words.flush()
        wordsEdit.forceActiveFocus()
    }
    // Where a line of the words box is (follows wrapping and scrolling).
    function lineTop(line) {
        void (wordsEdit.contentHeight + wordsEdit.width)
        const starts = root.words.lineStarts
        if (line < 0 || starts.length === 0)
            return wordsEdit.topPadding
        const at = Math.min(starts[Math.min(line, starts.length - 1)], wordsEdit.length)
        return wordsEdit.positionToRectangle(at).y
    }
    function lineBottom(line) {
        void (wordsEdit.contentHeight + wordsEdit.width)
        const starts = root.words.lineStarts
        if (line < 0 || starts.length === 0)
            return wordsEdit.topPadding + 24
        const next = line + 1 < starts.length ? starts[line + 1] - 1 : wordsEdit.length
        const r = wordsEdit.positionToRectangle(Math.min(Math.max(next, 0), wordsEdit.length))
        return r.y + r.height
    }
    function lineWidth(line) {
        void (wordsEdit.contentHeight + wordsEdit.width)
        const starts = root.words.lineStarts
        if (line < 0 || line >= starts.length)
            return 0
        const next = line + 1 < starts.length ? starts[line + 1] - 1 : wordsEdit.length
        return wordsEdit.positionToRectangle(Math.min(next, wordsEdit.length)).x - wordsEdit.leftPadding
    }
    function colourAlpha(c, a) {
        const q = Qt.color(c)
        return Qt.rgba(q.r, q.g, q.b, a)
    }

    readonly property var current: words && words.slide < words.slides.length ? words.slides[words.slide] : null
    readonly property var look: words ? words.look : ({})

    Shortcut {
        sequences: ["Ctrl+Return", "Ctrl+Enter"]
        enabled: root.visible
        onActivated: root.save()
    }
    Shortcut {
        sequence: "Escape"
        enabled: root.visible
        onActivated: root.openPicker !== "" ? root.openPicker = "" : root.cancel()
    }
    Shortcut {
        sequence: "Alt+PgDown"
        enabled: root.visible
        onActivated: root.gotoSlide(root.words.slide + 1)
    }
    Shortcut {
        sequence: "Alt+PgUp"
        enabled: root.visible
        onActivated: root.gotoSlide(root.words.slide - 1)
    }

    // A button in the dialog's toolbar.
    component Tool: LButton {
        property bool on: false
        property bool own: false // differs from the theme: marked
        implicitHeight: 32
        radius: 6
        fontSize: 12
        border.color: on ? Theme.accent : Theme.border
        color: on ? Theme.border : Theme.raised
        Rectangle {
            visible: parent.own
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 1
            height: 2
            color: Theme.accent
        }
    }
    component Field: ColumnLayout {
        property string label
        property alias text: input.text
        property alias input: input
        property string placeholder
        property int fontSize: 13
        property bool bold: false
        spacing: 4
        LText {
            text: parent.label
            font.pixelSize: 11
            color: Theme.textMuted
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: parent.fontSize > 14 ? 38 : 34
            radius: 6
            color: Theme.raised
            border.color: input.activeFocus ? Theme.accent : Theme.border
            TextInput {
                id: input
                anchors.fill: parent
                anchors.leftMargin: 10
                anchors.rightMargin: 10
                verticalAlignment: TextInput.AlignVCenter
                color: Theme.text
                selectionColor: Theme.accent
                selectByMouse: true
                clip: true
                font.family: Theme.fontFamily
                font.pixelSize: parent.parent.fontSize
                font.weight: parent.parent.bold ? Font.DemiBold : Font.Normal
            }
            LText {
                anchors.fill: input
                verticalAlignment: Text.AlignVCenter
                visible: input.text === ""
                text: parent.parent.placeholder
                color: Theme.textPlaceholder
                font.pixelSize: 13
            }
        }
    }
    component Separator: Rectangle {
        implicitWidth: 1
        implicitHeight: 24
        color: Theme.border
    }
    component Chip: LButton {
        implicitHeight: 24
        radius: 6
        fontSize: 11
    }
    // A slide drawn as the output draws it: the background, then the words.
    component SlidePicture: Rectangle {
        id: picture
        property var slide: null
        property string emptyText: ""
        readonly property var bg: root.words ? root.words.backgroundView : ({})
        color: bg.colour || Theme.slideBackground
        clip: true
        Image {
            anchors.fill: parent
            visible: source.toString() !== ""
            source: picture.bg.image || ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }
        SlideContent {
            anchors.fill: parent
            kind: picture.slide && picture.slide.text !== "" ? "text" : "empty"
            text: picture.slide ? picture.slide.text : ""
            style: picture.slide ? picture.slide.style : ({})
            footer: picture.slide ? picture.slide.footer : ""
            layerName: "slide"
        }
        LText {
            anchors.centerIn: parent
            width: parent.width - 40
            visible: !picture.slide && picture.emptyText !== ""
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: picture.emptyText
            color: Theme.slideEmptyText
            font.pixelSize: Math.max(10, parent.height * 0.05)
        }
    }

    // The main window, dimmed.
    Rectangle {
        anchors.fill: parent
        color: Theme.scrimDialog
        MouseArea {
            anchors.fill: parent
            onClicked: root.openPicker = ""
            onWheel: wheel => wheel.accepted = true
        }
    }

    Rectangle {
        id: dialog
        objectName: "songWordsBox"
        anchors.centerIn: parent
        width: Math.min(1236, parent.width - 24)
        height: Math.min(968, parent.height - 24)
        radius: 12
        color: Theme.glass ? Theme.panelFill : Theme.window
        border.color: Theme.border
        clip: true
        // Glass (Plan ▾ → Appearance → Glass): the dialog is one glass panel
        // over the main window's backdrop, like the Scripture window.
        Loader {
            anchors.fill: parent
            z: -1
            active: Theme.glass && root.visible // only while open
            sourceComponent: GlassPanel { radius: 12 }
        }
        Accessible.role: Accessible.Dialog
        Accessible.name: root.words && root.words.editing ? qsTr("Edit song") : qsTr("New song")
        readonly property bool compact: width < 1300

        MouseArea {
            anchors.fill: parent
            onClicked: root.openPicker = ""
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 1
            spacing: 0

            // Header.
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 40
                color: Theme.panelFill
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 12
                    SectionLabel {
                        objectName: "songWordsWhat"
                        text: root.words && root.words.editing ? qsTr("EDIT SONG") : qsTr("NEW SONG")
                    }
                    LText {
                        Layout.fillWidth: true
                        font.pixelSize: 12
                        color: Theme.textMuted
                        text: !root.words ? ""
                              : !root.words.editing ? qsTr("Saved to the song library")
                              : root.words.planUses === 1 ? qsTr("In the library · used once in the open plan")
                              : root.words.planUses > 1 ? qsTr("In the library · used %1 times in the open plan").arg(root.words.planUses)
                              : qsTr("In the library")
                    }
                    LText {
                        font.pixelSize: 11
                        color: Theme.textMuted
                        text: qsTr("Ctrl+Enter saves · Esc cancels")
                    }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
            }

            // Title, author, copyright, CCLI.
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: details.implicitHeight + 22
                color: Theme.panelFill
                RowLayout {
                    id: details
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    anchors.topMargin: 10
                    spacing: 10
                    Field {
                        id: titleField
                        Layout.fillWidth: true
                        Layout.preferredWidth: 22
                        label: qsTr("Title")
                        placeholder: qsTr("Song title")
                        fontSize: 17
                        bold: true
                        text: root.words ? root.words.title : ""
                        Component.onCompleted: input.objectName = "songWordsTitle"
                        Connections {
                            target: titleField.input
                            function onTextEdited() { root.words.title = titleField.text }
                        }
                    }
                    Field {
                        id: authorField
                        Layout.fillWidth: true
                        Layout.preferredWidth: 14
                        label: qsTr("Author")
                        placeholder: qsTr("Words by")
                        text: root.words ? root.words.author : ""
                        Component.onCompleted: input.objectName = "songWordsAuthor"
                        Connections {
                            target: authorField.input
                            function onTextEdited() { root.words.author = authorField.text }
                        }
                    }
                    Field {
                        id: copyrightField
                        Layout.fillWidth: true
                        Layout.preferredWidth: 16
                        label: qsTr("Copyright")
                        placeholder: qsTr("© year, holder")
                        text: root.words ? root.words.copyright : ""
                        Component.onCompleted: input.objectName = "songWordsCopyright"
                        Connections {
                            target: copyrightField.input
                            function onTextEdited() { root.words.copyright = copyrightField.text }
                        }
                    }
                    Field {
                        id: ccliField
                        Layout.fillWidth: true
                        Layout.preferredWidth: 7
                        label: qsTr("CCLI song no.")
                        placeholder: qsTr("Optional")
                        text: root.words ? root.words.ccli : ""
                        Component.onCompleted: input.objectName = "songWordsCcli"
                        Connections {
                            target: ccliField.input
                            function onTextEdited() { root.words.ccli = ccliField.text }
                        }
                    }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
            }

            // Toolbar: tabs, theme and background, the song's own look, slide size.
            Rectangle {
                id: toolbar
                Layout.fillWidth: true
                implicitHeight: bar.implicitHeight + 16
                color: Theme.panelFill
                z: 5
                Flow {
                    id: bar
                    objectName: "songWordsToolbar"
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    anchors.topMargin: 8
                    spacing: 8

                    Rectangle {
                        width: tabsRow.implicitWidth + 6
                        height: 32
                        radius: 8
                        color: Theme.window
                        border.color: Theme.border
                        Row {
                            id: tabsRow
                            anchors.centerIn: parent
                            spacing: 2
                            Repeater {
                                model: [{ key: "words", name: qsTr("Words"), tip: qsTr("Type or edit the words") },
                                        { key: "slides", name: qsTr("Slides"), tip: qsTr("See each slide") }]
                                delegate: LButton {
                                    required property var modelData
                                    objectName: "songWordsTab-" + modelData.key
                                    tip: modelData.tip
                                    implicitHeight: 26
                                    radius: 6
                                    fontSize: 13
                                    border.width: 0
                                    color: root.tab === modelData.key ? Theme.border : "transparent"
                                    text: modelData.key === "slides" && root.words && root.words.slides.length > 0
                                          ? modelData.name + " (" + root.words.slides.length + ")" : modelData.name
                                    onClicked: {
                                        root.tab = modelData.key
                                        if (modelData.key === "words")
                                            wordsEdit.forceActiveFocus()
                                    }
                                }
                            }
                        }
                    }
                    Separator {}
                    Row {
                        spacing: 6
                        LText { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Theme"); font.pixelSize: 11; color: Theme.textMuted }
                        Tool {
                            id: themeButton
                            objectName: "songWordsTheme"
                            tip: qsTr("Choose the theme")
                            width: dialog.compact ? 136 : 160
                            text: (root.words && root.words.theme >= 0 && root.words.theme < root.words.themes.length
                                   ? root.words.themes[root.words.theme].name : qsTr("None")) + "  ▾"
                            onClicked: root.openPicker = root.openPicker === "theme" ? "" : "theme"
                        }
                        Tool {
                            id: backgroundButton
                            objectName: "songWordsBackground"
                            tip: qsTr("Choose what is behind the words")
                            own: root.look.backgroundOwn === true
                            width: dialog.compact ? 136 : 160
                            text: (root.words ? root.words.backgroundName : "") + "  ▾"
                            onClicked: root.openPicker = root.openPicker === "background" ? "" : "background"
                        }
                    }
                    Separator {}
                    Row {
                        spacing: 4
                        Tool {
                            id: fontButton
                            objectName: "songWordsFont"
                            tip: qsTr("Choose the font")
                            width: dialog.compact ? 108 : 118
                            own: root.look.fontOwn === true
                            text: (root.look.font || "") + "  ▾"
                            onClicked: root.openPicker = root.openPicker === "font" ? "" : "font"
                        }
                        Row {
                            spacing: 2
                            Tool {
                                objectName: "songWordsSmaller"
                                tip: qsTr("Smaller text")
                                width: 32
                                text: "−"
                                Accessible.name: qsTr("Smaller")
                                onClicked: root.words.setStyle("size", (root.look.size || 72) - 4)
                            }
                            Tool {
                                objectName: "songWordsSize"
                                width: 56
                                own: root.look.sizeOwn === true
                                text: qsTr("%1 px").arg(root.look.size || 0)
                                enabled: false
                                opacity: 1
                            }
                            Tool {
                                objectName: "songWordsLarger"
                                tip: qsTr("Bigger text")
                                width: 32
                                text: "+"
                                Accessible.name: qsTr("Larger")
                                onClicked: root.words.setStyle("size", (root.look.size || 72) + 4)
                            }
                        }
                        Tool {
                            objectName: "songWordsBold"
                            tip: qsTr("Make the words bold")
                            width: 32
                            text: "B"
                            on: root.look.bold === true
                            own: root.look.boldOwn === true
                            Accessible.name: qsTr("Bold")
                            onClicked: root.words.setStyle("bold", !root.look.bold)
                        }
                        Tool {
                            objectName: "songWordsItalic"
                            tip: qsTr("Make the words italic")
                            width: 32
                            text: "I"
                            on: root.look.italic === true
                            own: root.look.italicOwn === true
                            Accessible.name: qsTr("Italic")
                            onClicked: root.words.setStyle("italic", !root.look.italic)
                        }
                        Row {
                            spacing: 2
                            Repeater {
                                model: [{ key: "left", name: qsTr("Align left"), glyph: "⯇" },
                                        { key: "center", name: qsTr("Centre"), glyph: "≡" },
                                        { key: "right", name: qsTr("Align right"), glyph: "⯈" }]
                                delegate: Tool {
                                    required property var modelData
                                    objectName: "songWordsAlign-" + modelData.key
                                    tip: modelData.name
                                    width: 32
                                    text: ""
                                    on: root.look.align === modelData.key
                                    own: on && root.look.alignOwn === true
                                    Accessible.name: modelData.name
                                    onClicked: root.words.setStyle("align", modelData.key)
                                    // Lines drawn as the alignment.
                                    Column {
                                        anchors.centerIn: parent
                                        spacing: 2
                                        Repeater {
                                            model: [12, 8, 11]
                                            delegate: Rectangle {
                                                required property int modelData
                                                width: modelData
                                                height: 1.6
                                                color: Theme.text
                                                x: parent.parent.modelData.key === "left" ? 0
                                                   : parent.parent.modelData.key === "right" ? 12 - modelData : (12 - modelData) / 2
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        Tool {
                            objectName: "songWordsThemeLook"
                            tip: qsTr("Drop this song's own look and use the theme's")
                            visible: root.words !== null && root.words.ownLook || root.look.backgroundOwn === true
                            text: qsTr("Use theme look")
                            onClicked: root.words.useThemeLook()
                        }
                    }
                    Separator {}
                    Row {
                        spacing: 6
                        LText { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Slide size"); font.pixelSize: 11; color: Theme.textMuted }
                        Row {
                            spacing: 2
                            Repeater {
                                model: [{ lines: 2, name: qsTr("2 lines") },
                                        { lines: 4, name: qsTr("4 lines") },
                                        { lines: 0, name: qsTr("Fit screen") }]
                                delegate: Tool {
                                    required property var modelData
                                    objectName: "songWordsLines-" + modelData.lines
                                    tip: qsTr("How much goes on each slide")
                                    text: modelData.name
                                    on: root.words !== null && root.words.linesPerSlide === modelData.lines
                                    onClicked: root.words.linesPerSlide = modelData.lines
                                }
                            }
                        }
                    }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }

                // Pickers, under their buttons.
                Rectangle {
                    id: picker
                    objectName: "songWordsPicker"
                    visible: root.openPicker !== ""
                    z: 20
                    readonly property Item anchorItem: root.openPicker === "theme" ? themeButton
                                                      : root.openPicker === "font" ? fontButton : backgroundButton
                    x: Math.min(anchorItem.mapToItem(toolbar, 0, 0).x, toolbar.width - width - 8)
                    y: anchorItem.mapToItem(toolbar, 0, anchorItem.height).y + 6
                    width: root.openPicker === "background" ? 320 : Math.max(200, anchorItem.width)
                    height: Math.min(pickerColumn.implicitHeight + 20, root.height * 0.6)
                    radius: 10
                    color: Theme.panelFill
                    border.color: Theme.border
                    MouseArea { anchors.fill: parent }
                    Flickable {
                        anchors.fill: parent
                        anchors.margins: 10
                        contentHeight: pickerColumn.implicitHeight
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        Column {
                            id: pickerColumn
                            width: parent.width
                            spacing: 4
                            Repeater {
                                model: root.openPicker === "theme" && root.words ? root.words.themes : []
                                delegate: LButton {
                                    required property var modelData
                                    required property int index
                                    objectName: "songWordsThemeChoice-" + index
                                    width: pickerColumn.width
                                    implicitHeight: 30
                                    radius: 6
                                    text: modelData.name
                                    variant: root.words.theme === index ? "primary" : "default"
                                    onClicked: { root.words.theme = index; root.openPicker = "" }
                                }
                            }
                            Repeater {
                                model: root.openPicker === "font" && root.words ? root.words.fonts : []
                                delegate: LButton {
                                    required property string modelData
                                    objectName: "songWordsFontChoice-" + modelData
                                    width: pickerColumn.width
                                    implicitHeight: 30
                                    radius: 6
                                    text: modelData
                                    variant: root.look.font === modelData ? "primary" : "default"
                                    onClicked: { root.words.setStyle("font", modelData); root.openPicker = "" }
                                }
                            }
                            SectionLabel {
                                visible: root.openPicker === "background"
                                text: qsTr("BACKGROUND")
                            }
                            Flow {
                                visible: root.openPicker === "background"
                                width: pickerColumn.width
                                spacing: 8
                                Rectangle {
                                    objectName: "songWordsBackground-theme"
                                    width: (pickerColumn.width - 16) / 3
                                    height: width * 9 / 16
                                    radius: 6
                                    color: Theme.slideThemeSwatch
                                    border.width: root.words && root.words.background < 0 && !root.look.backgroundOwn ? 2 : 1
                                    border.color: border.width > 1 ? Theme.accent : Theme.border
                                    LText {
                                        anchors.fill: parent
                                        anchors.margins: 4
                                        verticalAlignment: Text.AlignBottom
                                        wrapMode: Text.WordWrap
                                        font.pixelSize: 10
                                        text: qsTr("Theme's")
                                        color: Theme.slideText
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        onClicked: { root.words.background = -1; root.openPicker = "" }
                                    }
                                }
                                Repeater {
                                    model: root.openPicker === "background" && root.words ? root.words.backgrounds : []
                                    delegate: Rectangle {
                                        required property var modelData
                                        required property int index
                                        objectName: "songWordsBackground-" + index
                                        width: (pickerColumn.width - 16) / 3
                                        height: width * 9 / 16
                                        radius: 6
                                        color: Theme.slideBackground
                                        clip: true
                                        border.width: root.words.background === index ? 2 : 1
                                        border.color: border.width > 1 ? Theme.accent : Theme.border
                                        Image {
                                            anchors.fill: parent
                                            anchors.margins: 1
                                            source: modelData.thumbnail || ""
                                            fillMode: Image.PreserveAspectCrop
                                            asynchronous: true
                                        }
                                        LText {
                                            anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.bottom: parent.bottom
                                            anchors.margins: 4
                                            font.pixelSize: 10
                                            style: Text.Outline
                                            styleColor: Theme.slideTextOutline
                                            color: Theme.slideText
                                            text: modelData.name + (modelData.kind === "video" ? qsTr(" · loop") : "")
                                        }
                                        MouseArea {
                                            anchors.fill: parent
                                            onClicked: { root.words.background = index; root.openPicker = "" }
                                        }
                                    }
                                }
                            }
                            LText {
                                visible: root.openPicker === "background"
                                width: pickerColumn.width
                                wrapMode: Text.WordWrap
                                font.pixelSize: 11
                                color: Theme.textMuted
                                text: root.words && root.words.backgrounds.length === 0
                                      ? qsTr("Import pictures or motion loops in the Media tab to choose one here.")
                                      : qsTr("Pictures and loops from the media library. Picking one keeps it with this song.")
                            }
                        }
                    }
                }
            }

            // Body: the words (or slides) on the left, the preview on the right.
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 200

                readonly property int rightWidth: Math.round(Math.min(588, Math.max(320, width * 0.46)))

                // Words.
                Item {
                    id: wordsPane
                    objectName: "songWordsWordsPane"
                    visible: root.tab === "words"
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: parent.width - parent.rightWidth - 1

                    // Name the part (as the Edit-mode buttons do), and a break.
                    Rectangle {
                        id: labelRow
                        width: parent.width
                        height: labelFlow.implicitHeight + 16
                        color: Theme.window
                        Flow {
                            id: labelFlow
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            spacing: 4
                            LText {
                                height: 24
                                verticalAlignment: Text.AlignVCenter
                                text: qsTr("Name the part")
                                font.pixelSize: 11
                                color: Theme.textMuted
                                rightPadding: 4
                            }
                            Repeater {
                                model: [{ key: "Verse", name: qsTr("+ Verse") }, { key: "Chorus", name: qsTr("+ Chorus") },
                                        { key: "Pre-chorus", name: qsTr("+ Pre-chorus") }, { key: "Bridge", name: qsTr("+ Bridge") },
                                        { key: "Tag", name: qsTr("+ Tag") }, { key: "Ending", name: qsTr("+ Ending") }]
                                delegate: Chip {
                                    required property var modelData
                                    objectName: "songWordsLabel-" + modelData.key
                                    tip: qsTr("Name the part at the cursor")
                                    text: modelData.name
                                    onClicked: root.replaceWords(root.words.insertLabel(wordsEdit.text, wordsEdit.cursorPosition, modelData.key))
                                }
                            }
                            Chip {
                                objectName: "songWordsBreak"
                                tip: qsTr("Start a new slide at the cursor")
                                text: qsTr("Break slide here")
                                onClicked: root.replaceWords(root.words.insertBreak(wordsEdit.text, wordsEdit.cursorPosition))
                            }
                        }
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                    }

                    Flickable {
                        id: wordsFlick
                        anchors.top: labelRow.bottom
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        clip: true
                        contentWidth: width
                        contentHeight: Math.max(wordsEdit.implicitHeight, height)
                        boundsBehavior: Flickable.StopAtBounds
                        // Keeps the caret in view while typing.
                        function ensureVisible(r) {
                            if (contentY >= r.y)
                                contentY = r.y
                            else if (contentY + height <= r.y + r.height)
                                contentY = r.y + r.height - height
                        }

                        // Gutter: the parts Lumen reads.
                        Rectangle {
                            id: gutter
                            objectName: "songWordsGutter"
                            width: 118
                            height: wordsFlick.contentHeight
                            color: Theme.sunken
                            Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.border }

                            Repeater {
                                model: root.words ? root.words.marks : []
                                delegate: Item {
                                    required property var modelData
                                    x: 8
                                    y: root.lineTop(modelData.line)
                                    width: gutter.width - 16
                                    height: 38
                                    LText { text: modelData.label; font.pixelSize: 11; font.weight: Font.DemiBold; color: Theme.textMuted; height: 24; verticalAlignment: Text.AlignVCenter }
                                    LText { y: 22; text: qsTr("not a slide"); font.pixelSize: 10; color: Theme.textMuted }
                                }
                            }
                            Repeater {
                                model: root.words ? root.words.parts : []
                                delegate: Item {
                                    id: entry
                                    required property var modelData
                                    required property int index
                                    objectName: "songWordsPart-" + index
                                    readonly property bool active: root.current !== null && root.current.part === index
                                    x: 0
                                    y: root.lineTop(modelData.firstLine)
                                    width: gutter.width
                                    height: Math.max(24, root.lineBottom(modelData.lastLine) - y)
                                    Rectangle {
                                        x: parent.width - 9
                                        y: 2
                                        width: 3
                                        height: parent.height - 4
                                        radius: 2
                                        color: entry.modelData.colour
                                        opacity: entry.active ? 1 : 0.55
                                    }
                                    LText {
                                        x: 8
                                        width: parent.width - 42
                                        height: 24
                                        verticalAlignment: Text.AlignVCenter
                                        text: entry.modelData.label
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        color: root.partText(entry.modelData.colour, entry.modelData.textColour)
                                    }
                                    Column {
                                        x: 8
                                        y: 22
                                        width: parent.width - 20
                                        LText {
                                            width: parent.width
                                            visible: text !== ""
                                            font.pixelSize: 10
                                            color: entry.modelData.kind === "section" ? Theme.accentText : Theme.textMuted
                                            font.weight: entry.modelData.kind === "missing" || entry.modelData.slideCount > 1 && entry.modelData.kind === "section" ? Font.DemiBold : Font.Normal
                                            text: entry.modelData.kind === "repeat" ? (entry.modelData.sameWords ? qsTr("↻ same words") : qsTr("↻ plays again"))
                                                  : entry.modelData.kind === "missing" ? qsTr("no words yet")
                                                  : entry.modelData.slideCount > 1 ? qsTr("%1 slides").arg(entry.modelData.slideCount) : ""
                                        }
                                        LText {
                                            width: parent.width
                                            visible: entry.modelData.kind === "section" && entry.modelData.namedByLumen
                                            font.pixelSize: 10
                                            color: Theme.textMuted
                                            text: qsTr("named by Lumen")
                                        }
                                        LText {
                                            width: parent.width
                                            visible: entry.modelData.chords
                                            font.pixelSize: 10
                                            color: Theme.textMuted
                                            text: qsTr("chords")
                                        }
                                    }
                                    // Slide numbers, at the line each slide starts on.
                                    Repeater {
                                        model: entry.modelData.slides
                                        delegate: Rectangle {
                                            required property var modelData
                                            readonly property bool on: root.words.slide === modelData.number - 1
                                            x: entry.width - 14 - width
                                            y: root.lineTop(modelData.line) - entry.y + 3
                                            width: Math.max(18, pillText.implicitWidth + 8)
                                            height: 18
                                            radius: 9
                                            color: on ? Theme.accent : Theme.raised
                                            border.color: on ? Theme.accent : Theme.border
                                            LText {
                                                id: pillText
                                                anchors.centerIn: parent
                                                text: parent.modelData.number
                                                font.pixelSize: 10
                                                font.weight: Font.DemiBold
                                                color: parent.on ? Theme.textOnAccent : Theme.textMuted
                                            }
                                        }
                                    }
                                    Rectangle {
                                        visible: entry.modelData.kind === "repeat" && entry.modelData.slideCount > 0
                                        readonly property bool on: entry.active
                                        x: entry.width - 14 - width
                                        y: 3
                                        width: Math.max(18, repeatText.implicitWidth + 8)
                                        height: 18
                                        radius: 9
                                        color: on ? Theme.accent : Theme.raised
                                        border.color: on ? Theme.accent : Theme.border
                                        LText {
                                            id: repeatText
                                            anchors.centerIn: parent
                                            text: entry.modelData.slideCount > 1
                                                  ? (entry.modelData.firstSlide + 1) + "–" + (entry.modelData.firstSlide + entry.modelData.slideCount)
                                                  : (entry.modelData.firstSlide + 1)
                                            font.pixelSize: 10
                                            font.weight: Font.DemiBold
                                            color: parent.on ? Theme.textOnAccent : Theme.textMuted
                                        }
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            if (entry.modelData.firstSlide >= 0)
                                                root.gotoSlide(entry.modelData.firstSlide)
                                            else {
                                                const starts = root.words.lineStarts
                                                wordsEdit.cursorPosition = Math.min(starts[entry.modelData.firstLine] || 0, wordsEdit.length)
                                                wordsEdit.forceActiveFocus()
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Bands behind the words: the part and slide shown, and where slides break.
                        Item {
                            id: bands
                            x: gutter.width
                            width: wordsFlick.width - gutter.width
                            height: wordsFlick.contentHeight
                            Repeater {
                                model: root.words ? root.words.parts : []
                                delegate: Item {
                                    id: band
                                    required property var modelData
                                    required property int index
                                    readonly property bool active: root.current !== null && root.current.part === index
                                    anchors.fill: parent
                                    Rectangle {
                                        visible: band.active
                                        width: parent.width
                                        y: root.lineTop(band.modelData.firstLine)
                                        height: root.lineBottom(band.modelData.lastLine) - y
                                        color: root.colourAlpha(band.modelData.colour, 0.07)
                                    }
                                    Rectangle {
                                        visible: band.modelData.headerLine >= 0
                                        x: 12
                                        y: root.lineTop(band.modelData.headerLine) + 1
                                        width: root.lineWidth(band.modelData.headerLine) + 12
                                        height: 22
                                        radius: 5
                                        color: root.colourAlpha(band.modelData.colour, 0.28)
                                    }
                                    // A repeat shown: the whole part.
                                    Rectangle {
                                        visible: band.active && band.modelData.kind !== "section"
                                        width: parent.width
                                        y: root.lineTop(band.modelData.firstLine)
                                        height: root.lineBottom(band.modelData.lastLine) - y
                                        color: Theme.selected
                                        Rectangle { width: 2; height: parent.height; color: Theme.accent }
                                    }
                                }
                            }
                            // The slide shown, and the breaks.
                            Repeater {
                                model: root.words ? root.words.slides : []
                                delegate: Item {
                                    id: cut
                                    required property var modelData
                                    required property int index
                                    readonly property bool shown: !modelData.repeat
                                    readonly property int startLine: modelData.firstLine
                                    readonly property int endLine: {
                                        const next = index + 1 < root.words.slides.length ? root.words.slides[index + 1] : null
                                        if (next && next.part === modelData.part && !next.repeat)
                                            return next.firstLine - 1
                                        const part = root.words.parts[modelData.part]
                                        return part ? part.lastLine : modelData.firstLine
                                    }
                                    anchors.fill: parent
                                    visible: shown
                                    Rectangle {
                                        visible: root.words.slide === cut.index
                                        width: parent.width
                                        y: root.lineTop(cut.startLine)
                                        height: Math.max(24, root.lineBottom(cut.endLine) - y)
                                        color: Theme.selected
                                        Rectangle { width: 2; height: parent.height; color: Theme.accent }
                                    }
                                    Rectangle {
                                        visible: cut.modelData.index > 0
                                        x: 12
                                        width: parent.width - 24
                                        y: root.lineTop(cut.startLine) - 1
                                        height: 1
                                        color: cut.modelData.forced ? Theme.textPlaceholder : Theme.accentLine
                                        Rectangle {
                                            anchors.right: parent.right
                                            y: -8
                                            width: cutText.implicitWidth + 12
                                            height: 14
                                            radius: 7
                                            color: Theme.raised
                                            LText {
                                                id: cutText
                                                anchors.centerIn: parent
                                                font.pixelSize: 10
                                                color: Theme.textMuted
                                                text: cut.modelData.forced ? qsTr("your break · slide %1").arg(cut.modelData.number)
                                                                           : qsTr("auto split · slide %1").arg(cut.modelData.number)
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        TextEdit {
                            id: wordsEdit
                            objectName: "songWordsText"
                            x: gutter.width
                            width: wordsFlick.width - gutter.width
                            height: Math.max(implicitHeight, wordsFlick.height)
                            topPadding: 14
                            bottomPadding: 40
                            leftPadding: 18
                            rightPadding: 18
                            wrapMode: TextEdit.Wrap
                            textFormat: TextEdit.PlainText
                            color: Theme.text
                            selectionColor: Theme.accent
                            selectByMouse: true
                            persistentSelection: true
                            font.family: Theme.fontFamily
                            font.pixelSize: 14
                            tabStopDistance: 32
                            Accessible.name: qsTr("Song words")
                            onTextChanged: {
                                if (root.words && root.words.text !== text)
                                    root.words.text = text
                            }
                            onCursorPositionChanged: {
                                if (activeFocus)
                                    root.followCaret()
                            }
                            onCursorRectangleChanged: if (activeFocus) wordsFlick.ensureVisible(cursorRectangle)
                            Keys.onPressed: event => {
                                // Ctrl+Enter saves (the shortcut), not a new line.
                                if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                                        && (event.modifiers & Qt.ControlModifier)) {
                                    root.save()
                                    event.accepted = true
                                }
                            }
                            LText {
                                x: wordsEdit.leftPadding
                                y: wordsEdit.topPadding
                                width: wordsEdit.width - wordsEdit.leftPadding - wordsEdit.rightPadding
                                visible: wordsEdit.text === ""
                                wrapMode: Text.WordWrap
                                elide: Text.ElideNone
                                lineHeight: 1.3
                                color: Theme.textPlaceholder
                                font.pixelSize: 14
                                text: qsTr("Type or paste the words.\n\nLeave a blank line between parts.\nStart a part with a label such as Verse 1 or Chorus, or leave it out and Lumen names it.")
                            }
                        }
                    }
                }

                // Slides, in play order (read-only).
                Item {
                    id: slidesPane
                    objectName: "songWordsSlidesPane"
                    visible: root.tab === "slides"
                    anchors.left: parent.left
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: parent.width - parent.rightWidth - 1
                    Rectangle {
                        id: slidesNote
                        width: parent.width
                        height: slidesNoteText.implicitHeight + 16
                        color: Theme.window
                        LText {
                            id: slidesNoteText
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: 12
                            wrapMode: Text.WordWrap
                            font.pixelSize: 11
                            color: Theme.textMuted
                            text: qsTr("Slides come from the words. Edit the words to change them; extra boxes, images and timing are in Edit mode.")
                        }
                        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.border }
                    }
                    Flickable {
                        anchors.top: slidesNote.bottom
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        clip: true
                        contentHeight: slidesColumn.implicitHeight + 28
                        boundsBehavior: Flickable.StopAtBounds
                        Column {
                            id: slidesColumn
                            x: 16
                            y: 14
                            width: parent.width - 32
                            spacing: 16
                            LText {
                                visible: !root.words || root.words.slides.length === 0
                                text: qsTr("No slides yet. Type the words on the Words tab.")
                                color: Theme.textMuted
                            }
                            Flow {
                                width: parent.width
                                spacing: 10
                                Repeater {
                                    model: root.tab === "slides" && root.words ? root.words.slides : []
                                    delegate: Rectangle {
                                        id: thumb
                                        required property var modelData
                                        required property int index
                                        objectName: "songWordsThumb-" + index
                                        width: (slidesColumn.width - 20) / 3
                                        height: thumbColumn.implicitHeight + 12
                                        radius: 8
                                        color: Theme.panelFill
                                        border.width: 2
                                        border.color: root.words.slide === index ? Theme.accent : Theme.border
                                        Column {
                                            id: thumbColumn
                                            x: 6
                                            y: 6
                                            width: parent.width - 12
                                            spacing: 4
                                            Row {
                                                spacing: 6
                                                Rectangle { width: 8; height: 8; radius: 2; color: thumb.modelData.colour; anchors.verticalCenter: parent.verticalCenter }
                                                LText { text: thumb.modelData.number; font.pixelSize: 11; font.weight: Font.DemiBold }
                                                LText { text: thumb.modelData.label; font.pixelSize: 11; color: root.partText(thumb.modelData.colour, thumb.modelData.textColour) }
                                                LText {
                                                    font.pixelSize: 11
                                                    color: thumb.modelData.repeat ? Theme.textMuted : Theme.warnText
                                                    text: thumb.modelData.repeat ? qsTr("↻ again")
                                                          : thumb.modelData.of > 1 ? (thumb.modelData.index + 1) + "/" + thumb.modelData.of : ""
                                                }
                                            }
                                            SlidePicture {
                                                width: parent.width
                                                height: Math.round(width * 9 / 16)
                                                radius: 4
                                                slide: thumb.modelData
                                                opacity: thumb.modelData.repeat ? 0.55 : 1
                                            }
                                        }
                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: root.gotoSlide(thumb.index)
                                        }
                                    }
                                }
                            }
                            LText {
                                width: parent.width
                                visible: root.words !== null && root.words.slides.length > 0
                                wrapMode: Text.WordWrap
                                elide: Text.ElideNone
                                font.pixelSize: 12
                                color: Theme.textMuted
                                text: qsTr("Numbers follow the play order. A part that plays again shows its slides again, dimmed: they are the same slides, so changing the words changes both.")
                            }
                        }
                    }
                }

                Rectangle {
                    x: parent.width - parent.rightWidth - 1
                    width: 1
                    height: parent.height
                    color: Theme.border
                }

                // Right: the preview, play order and how Lumen reads the words.
                Rectangle {
                    id: right
                    objectName: "songWordsRight"
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    width: parent.rightWidth
                    color: Theme.panelFill
                    Flickable {
                        anchors.fill: parent
                        clip: true
                        contentHeight: rightColumn.implicitHeight + 28
                        boundsBehavior: Flickable.StopAtBounds
                        Column {
                            id: rightColumn
                            x: 16
                            y: 14
                            width: parent.width - 32
                            spacing: 12

                            RowLayout {
                                width: parent.width
                                spacing: 8
                                LText {
                                    objectName: "songWordsWhere"
                                    Layout.fillWidth: true
                                    font.pixelSize: 12
                                    textFormat: Text.StyledText
                                    text: !root.current ? "<font color='" + Theme.textMuted + "'>" + qsTr("No slides yet") + "</font>"
                                          : qsTr("Slide <b>%1</b> of %2").arg(root.current.number).arg(root.words.slides.length)
                                            + " · <b><font color='" + root.partText(root.current.colour, root.current.textColour) + "'>" + root.current.label + "</font></b>"
                                            + (root.current.of > 1 ? " · " + qsTr("part %1 of %2").arg(root.current.index + 1).arg(root.current.of) : "")
                                            + (root.current.repeat ? " · <font color='" + Theme.textMuted + "'>" + qsTr("plays again") + "</font>" : "")
                                }
                                Tool {
                                    objectName: "songWordsPrev"
                                    tip: qsTr("Previous slide")
                                    width: 32
                                    text: "‹"
                                    enabled: root.current !== null && root.words.slide > 0
                                    Accessible.name: qsTr("Previous slide")
                                    onClicked: root.gotoSlide(root.words.slide - 1)
                                }
                                Tool {
                                    objectName: "songWordsNext"
                                    tip: qsTr("Next slide")
                                    width: 32
                                    text: "›"
                                    enabled: root.current !== null && root.words.slide < root.words.slides.length - 1
                                    Accessible.name: qsTr("Next slide")
                                    onClicked: root.gotoSlide(root.words.slide + 1)
                                }
                            }
                            SlidePicture {
                                objectName: "songWordsPreview"
                                width: parent.width
                                height: Math.round(width * 9 / 16)
                                radius: 6
                                border.color: Theme.border
                                slide: root.current
                                emptyText: wordsEdit.text.trim() !== "" ? qsTr("No words to show yet") : qsTr("Type or paste the words on the left")
                            }
                            Column {
                                width: parent.width
                                spacing: 6
                                Repeater {
                                    model: (root.words ? root.words.warnings : []).concat(
                                               root.current && root.current.tooFull
                                               ? [qsTr("This slide is too full for the chosen size, so its text is shown smaller. Choose a smaller slide size or add a --- break.")] : [])
                                    delegate: Rectangle {
                                        required property string modelData
                                        objectName: "songWordsWarning"
                                        width: parent.width
                                        height: warnText.implicitHeight + 16
                                        radius: 8
                                        color: Theme.warnBackground
                                        LText {
                                            id: warnText
                                            anchors.fill: parent
                                            anchors.margins: 8
                                            wrapMode: Text.WordWrap
                                            elide: Text.ElideNone
                                            font.pixelSize: 12
                                            color: Theme.warnText
                                            text: parent.modelData
                                        }
                                    }
                                }
                            }
                            SectionLabel { text: qsTr("PLAY ORDER") }
                            Flow {
                                width: parent.width
                                spacing: 4
                                LText {
                                    visible: !root.words || root.words.slides.length === 0
                                    text: qsTr("Appears as you type.")
                                    font.pixelSize: 12
                                    color: Theme.textMuted
                                }
                                Repeater {
                                    model: root.words ? root.words.parts : []
                                    delegate: Rectangle {
                                        id: chip
                                        required property var modelData
                                        required property int index
                                        visible: modelData.firstSlide >= 0
                                        width: chipRow.implicitWidth + 16
                                        height: 24
                                        radius: 6
                                        color: Theme.raised
                                        border.color: root.current !== null && root.current.part === index ? Theme.accent : Theme.border
                                        Row {
                                            id: chipRow
                                            anchors.centerIn: parent
                                            spacing: 5
                                            Rectangle { width: 8; height: 8; radius: 2; color: chip.modelData.colour; anchors.verticalCenter: parent.verticalCenter }
                                            LText { text: chip.modelData.label; font.pixelSize: 11 }
                                        }
                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: root.gotoSlide(chip.modelData.firstSlide)
                                        }
                                    }
                                }
                            }
                            SectionLabel { text: qsTr("HOW LUMEN READS THE WORDS") }
                            Rectangle {
                                width: parent.width
                                height: rules.implicitHeight + 20
                                radius: 8
                                color: Theme.window
                                border.color: Theme.border
                                Column {
                                    id: rules
                                    x: 12
                                    y: 10
                                    width: parent.width - 24
                                    spacing: 6
                                    Repeater {
                                        model: [qsTr("A blank line ends a part. The gutter shows each part, its name and its slide numbers."),
                                                qsTr("A line such as Verse 2, [Chorus], V3: or Bridge names the part under it. A part with no name becomes the next verse; words written out again become the chorus."),
                                                qsTr("A name on its own (Chorus) plays that part again without copying it. A name used again with different words becomes a new part (Chorus 2)."),
                                                qsTr("A part too long for one slide is shared over more slides. Type --- to choose where it breaks."),
                                                qsTr("Chords in [G]brackets or on a line above are kept for the stage display, never shown to the audience.")]
                                        delegate: LText {
                                            required property string modelData
                                            width: rules.width
                                            wrapMode: Text.WordWrap
                                            elide: Text.ElideNone
                                            font.pixelSize: 12
                                            lineHeight: 1.2
                                            color: Theme.textMuted
                                            text: "• " + modelData
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Footer.
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: 56
                color: Theme.panelFill
                Rectangle { width: parent.width; height: 1; color: Theme.border }
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 16
                    spacing: 12
                    Row {
                        id: planCheck
                        objectName: "songWordsPlanCheck"
                        readonly property bool shown: root.words !== null && (root.words.editing ? root.words.planUses > 0 : true)
                        readonly property bool checked: root.words !== null && (root.words.editing ? root.words.applyToPlan : root.words.addToPlan)
                        visible: shown
                        spacing: 8
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 18
                            height: 18
                            radius: 4
                            color: planCheck.checked ? Theme.accent : Theme.raised
                            border.color: planCheck.checked ? Theme.accent : Theme.border
                            LText { anchors.centerIn: parent; text: "✓"; visible: planCheck.checked; color: Theme.textOnAccent; font.pixelSize: 12; font.weight: Font.Bold }
                        }
                        LText {
                            anchors.verticalCenter: parent.verticalCenter
                            text: root.words && root.words.editing ? qsTr("Apply changes to items in plan") : qsTr("Add to the plan after the selected item")
                        }
                        LText {
                            anchors.verticalCenter: parent.verticalCenter
                            font.pixelSize: 12
                            color: Theme.textMuted
                            text: !root.words ? ""
                                  : root.words.editing ? (root.words.planUses === 1 ? qsTr("(1 place in the open plan)") : qsTr("(%1 places in the open plan)").arg(root.words.planUses))
                                  : root.words.addAfter !== "" ? qsTr("(after \"%1\")").arg(root.words.addAfter) : qsTr("(at the end)")
                        }
                        HoverHandler { cursorShape: Qt.PointingHandCursor }
                        TapHandler {
                            onTapped: {
                                if (root.words.editing)
                                    root.words.applyToPlan = !root.words.applyToPlan
                                else
                                    root.words.addToPlan = !root.words.addToPlan
                            }
                        }
                    }
                    Item { Layout.fillWidth: true }
                    LText {
                        objectName: "songWordsStatus"
                        Layout.maximumWidth: dialog.width * 0.35
                        font.pixelSize: 12
                        color: root.words && root.words.message !== "" ? Theme.warnText : Theme.textMuted
                        text: root.words ? (root.words.message !== "" ? root.words.message : root.words.summary) : ""
                    }
                    LButton {
                        objectName: "songWordsCancel"
                        tip: qsTr("Close without saving")
                        text: qsTr("Cancel")
                        onClicked: root.cancel()
                    }
                    LButton {
                        objectName: "songWordsSave"
                        tip: root.words && root.words.editing ? qsTr("Save the changes to the song") : qsTr("Add the song to the library")
                        variant: "primary"
                        color: Theme.accent
                        labelColor: Theme.textOnAccent
                        text: root.words && root.words.editing ? qsTr("Save") : qsTr("Add song")
                        enabled: root.words !== null && root.words.canSave
                        onClicked: root.save()
                    }
                }
            }
        }
    }

    // The caret follows the words as they are read again (a part named, a
    // slide added).
    Connections {
        target: root.words
        function onAnalysisChanged() {
            if (wordsEdit.activeFocus)
                root.followCaret()
        }
        function onTextChanged() {
            if (wordsEdit.text !== root.words.text)
                wordsEdit.text = root.words.text
        }
    }
}
