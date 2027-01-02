import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import Lumen.Slides

// The theme editor (Library > Themes). Changes show at once in the preview,
// drawn exactly as the audience output draws it, over the theme's background
// (a colour, a picture, or a motion video's first picture) and with words
// the operator picks; Save applies them to every item using the theme.
Item {
    id: root

    required property QtObject themes
    signal closed()

    visible: false
    anchors.fill: parent
    z: 50

    function show() {
        root.themes.refresh() // another part of the window may have changed a theme
        visible = true
        dialog.forceActiveFocus()
    }
    function close() {
        leaveThen(function() {
            root.visible = false
            root.confirmingDelete = false
            root.closed()
        })
    }

    // Unsaved changes are never dropped without asking: Save, Discard, or
    // keep editing.
    property var pendingLeave: null
    // A theme's menu (it is chosen first): Duplicate, default, Delete (which
    // asks, as the button does).
    function openThemeMenu(index, x, y, keyboard) {
        const entry = themeRows.itemAt(index)
        if (!entry)
            return
        themeMenu.popup(entry, x, y, keyboard, [
            { name: "themeMenuDuplicate", text: qsTr("Duplicate theme"), run: () => root.themes.duplicate() },
            { name: "themeMenuDefault", text: qsTr("Make default"), enabled: !root.themes.isDefault,
              run: () => root.themes.makeDefault() },
            { name: "themeMenuDelete", text: qsTr("Delete theme…"), danger: true, enabled: root.themes.canDelete,
              run: () => root.confirmingDelete = true }
        ])
    }
    ContextMenu {
        id: themeMenu
        objectName: "themeMenu"
    }
    function leaveThen(action) {
        if (!root.themes.dirty) {
            action()
            return
        }
        pendingLeave = action
    }
    function finishLeave(save) {
        const action = pendingLeave
        pendingLeave = null
        if (save)
            root.themes.save()
        else
            root.themes.revert()
        if (action)
            action()
    }

    // Save on a theme with a background that is not the default asks once
    // whether to use it for every song or scripture (themes asked about).
    property bool askingForAll: false
    property var askedAbout: []
    function saveTheme() {
        const kind = root.themes.appliesTo
        if (!root.themes.isDefault && root.themes.hasBackground && (kind === "song" || kind === "scripture")
                && root.askedAbout.indexOf(root.themes.name) < 0) {
            root.askingForAll = true
            return
        }
        root.themes.save()
    }
    function answerForAll(forAll) {
        root.askedAbout = root.askedAbout.concat([root.themes.name])
        root.askingForAll = false
        if (forAll)
            root.themes.makeDefault()
        root.themes.save()
    }

    // Delete theme asks first.
    property bool confirmingDelete: false

    // The fine settings of the looks, shown by "More…".
    property bool moreLooks: false
    // The preview over a bundled busy picture (the theme is not changed).
    property bool busyPicture: false

    function kindName(kind) {
        return kind === "song" ? qsTr("Songs")
             : kind === "scripture" ? qsTr("Scripture")
             : kind === "lower_third" ? qsTr("Lower thirds") : kind
    }

    function chooseBackgroundFile() {
        // Nobody can use a file window without a screen (tests, CI).
        if (Qt.platform.pluginName === "offscreen")
            return
        backgroundDialog.active = true
    }

    readonly property var s: themes.style
    readonly property bool scripture: themes.appliesTo === "scripture"

    // A row of mutually exclusive choices.
    component Choice: LButton {
        property var value
        property var selected
        variant: value === selected ? "primary" : "default"
    }
    // An on/off choice (Bold, Italic, ALL CAPS).
    component Toggle: LButton {
        property bool on: false
        variant: on ? "primary" : "default"
    }
    // "#RRGGBB" from a stored colour ("#AARRGGBB" or a colour value).
    function rgb(c) {
        const t = String(c || "").toUpperCase()
        return t.length === 9 ? "#" + t.substring(3) : t
    }
    component Swatch: Rectangle {
        property color swatch
        property bool chosen: false
        signal picked()
        width: 26
        height: 26
        radius: 13
        color: swatch
        border.width: chosen ? 2 : 1
        border.color: chosen ? Theme.accent : Theme.border
        Accessible.role: Accessible.Button
        Accessible.name: String(swatch)
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: parent.picked()
        }
    }
    // A labelled line of choices; they wrap within the form's width.
    component Field: Item {
        property string label
        default property alias content: holder.data
        width: form.width
        height: Math.max(fieldLabel.implicitHeight + 7, holder.height)
        LText {
            id: fieldLabel
            y: 7
            width: 104
            text: parent.label
            font.pixelSize: Theme.fontCaption
            color: Theme.textMuted
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
        }
        Flow {
            id: holder
            x: 112
            width: parent.width - 112
            spacing: 6
        }
    }
    // A ready-made look: sets several settings at once.
    component Look: LButton {
        property string look
        objectName: "themeLook-" + look
        variant: root.themes.look === look ? "primary" : "default"
        onClicked: root.themes.applyLook(look)
    }
    component Heading: SectionLabel {
        topPadding: 8
    }
    component Stepper: Row {
        property string key
        property real value
        property real step: 4
        property int decimals: 0
        property string suffix: " px"
        spacing: 6
        LButton {
            implicitWidth: 30
            text: "−"
            Accessible.name: qsTr("Smaller")
            tip: qsTr("Smaller")
            onClicked: root.themes.setStyleValue(parent.key, parent.value - parent.step)
        }
        LText {
            width: 52
            height: 30
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: Number(parent.value).toFixed(parent.decimals) + parent.suffix
        }
        LButton {
            implicitWidth: 30
            text: "+"
            Accessible.name: qsTr("Bigger")
            tip: qsTr("Bigger")
            onClicked: root.themes.setStyleValue(parent.key, parent.value + parent.step)
        }
    }
    // A small muted note under a row's choices.
    component Note: LText {
        font.pixelSize: Theme.fontCaption
        color: Theme.textMuted
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
    }

    Rectangle {
        anchors.fill: parent
        color: Theme.scrimSoft
        MouseArea {
            anchors.fill: parent
            onClicked: root.close()
        }
    }

    Rectangle {
        id: dialog
        objectName: "themeDialog"
        anchors.centerIn: parent
        width: Math.min(1180, parent.width - 48)
        height: Math.min(720, parent.height - 48)
        radius: Theme.glass ? Theme.glassPopupRadius : 12
        // With glass, a glass dialog (more opaque than the panels); the
        // preview keeps the slide's real colours.
        color: Theme.glass ? Theme.clear : Theme.panel
        border.color: Theme.glass ? Theme.clear : Theme.border
        Loader {
            anchors.fill: parent
            z: -1
            active: Theme.glass && root.visible
            sourceComponent: GlassPanel { kind: "popup"; radius: dialog.radius }
        }
        Accessible.role: Accessible.Dialog
        Accessible.name: qsTr("Themes")
        Keys.onEscapePressed: {
            if (root.confirmingDelete)
                root.confirmingDelete = false
            else if (root.pendingLeave !== null)
                root.pendingLeave = null
            else
                root.close()
        }

        // Narrow windows (1024 wide): a narrower list and form, so the
        // preview keeps a useful size.
        readonly property bool narrow: width < 1100
        readonly property int listWidth: narrow ? 184 : 220
        readonly property int formWidth: narrow ? 384 : 440

        MouseArea { anchors.fill: parent }

        // Leaving with unsaved changes: ask.
        GlassPopup {
            objectName: "themeUnsaved"
            visible: root.pendingLeave !== null
            z: 30
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 20
            width: Math.min(parent.width - 40, unsavedRow.implicitWidth + 32)
            height: unsavedRow.implicitHeight + 24
            growFrom: Item.Bottom
            border.color: Theme.warnBorder
            RowLayout {
                id: unsavedRow
                anchors.centerIn: parent
                spacing: 8
                LText {
                    text: qsTr("Save the changes to \"%1\"?").arg(root.themes.name)
                    font.pixelSize: Theme.fontBody
                }
                LButton {
                    objectName: "themeUnsavedSave"
                    text: qsTr("Save")
                    variant: "primary"
                    onClicked: root.finishLeave(true)
                }
                LButton {
                    objectName: "themeUnsavedDiscard"
                    text: qsTr("Discard")
                    variant: "warn"
                    onClicked: root.finishLeave(false)
                }
                LButton {
                    objectName: "themeUnsavedKeep"
                    text: qsTr("Keep editing")
                    onClicked: root.pendingLeave = null
                }
            }
        }

        // Delete theme: ask first.
        GlassPopup {
            objectName: "themeDeleteConfirm"
            visible: root.confirmingDelete
            z: 30
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 20
            width: Math.min(parent.width - 40, 560)
            height: deleteColumn.implicitHeight + 24
            growFrom: Item.Bottom
            border.color: Theme.warnBorder
            ColumnLayout {
                id: deleteColumn
                anchors.centerIn: parent
                width: parent.width - 32
                spacing: 8
                LText {
                    Layout.fillWidth: true
                    text: qsTr("Delete the theme \"%1\"? Songs and items that use it go back to the default theme.")
                          .arg(root.themes.name)
                          + (root.themes.isDefault ? " " + qsTr("Another theme for %1 becomes the default.")
                                                         .arg(root.kindName(root.themes.appliesTo).toLowerCase()) : "")
                    font.pixelSize: Theme.fontBody
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                }
                RowLayout {
                    Layout.alignment: Qt.AlignRight
                    spacing: 8
                    LButton {
                        objectName: "themeDeleteYes"
                        text: qsTr("Delete")
                        variant: "warn"
                        onClicked: {
                            root.confirmingDelete = false
                            root.themes.deleteTheme()
                        }
                    }
                    LButton {
                        objectName: "themeDeleteNo"
                        text: qsTr("Keep it")
                        onClicked: root.confirmingDelete = false
                    }
                }
            }
        }

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 12
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                LText {
                    Layout.fillWidth: true
                    text: qsTr("Themes")
                    font.pixelSize: 15
                    font.bold: true
                }
                LButton {
                    implicitWidth: 36
                    variant: "ghost"
                    text: "✕"
                    fontSize: 16
                    Accessible.name: qsTr("Close")
                    tip: qsTr("Close")
                    onClicked: root.close()
                }
            }
            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }

            Item {
                id: body
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true

                // Theme list, and New / Duplicate / Delete under it.
                Item {
                    id: listColumn
                    x: 12
                    y: 12
                    width: dialog.listWidth
                    height: parent.height - 24

                    Flickable {
                        width: parent.width
                        height: parent.height - listButtons.height - 8
                        clip: true
                        contentHeight: list.height
                        boundsBehavior: Flickable.StopAtBounds
                        Column {
                            id: list
                            width: parent.width
                            spacing: 2
                            Repeater {
                                id: themeRows
                                model: root.themes.themes
                                delegate: Rectangle {
                                    id: entry
                                    required property var modelData
                                    required property int index
                                    objectName: "theme-" + index
                                    width: list.width
                                    height: 46
                                    radius: 8
                                    color: index === root.themes.current ? Theme.selected : Theme.clear
                                    Accessible.role: Accessible.ListItem
                                    Accessible.name: modelData.name
                                    Column {
                                        x: 10
                                        anchors.verticalCenter: parent.verticalCenter
                                        spacing: 2
                                        LText {
                                            width: entry.width - 20
                                            text: entry.modelData.name
                                            font.weight: Font.Medium
                                        }
                                        LText {
                                            width: entry.width - 20
                                            text: qsTr("For %1").arg(root.kindName(entry.modelData.appliesTo).toLowerCase())
                                                  + (entry.modelData.isDefault ? qsTr(" · default") : "")
                                            font.pixelSize: Theme.fontCaption
                                            color: Theme.textMuted
                                        }
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.leaveThen(function() { root.themes.select(entry.index) })
                                    }
                                    ContextArea {
                                        onRequested: (x, y, keyboard) => root.leaveThen(function() {
                                            root.themes.select(entry.index)
                                            root.openThemeMenu(entry.index, x, y, keyboard)
                                        })
                                    }
                                }
                            }
                        }
                    }

                    Column {
                        id: listButtons
                        anchors.bottom: parent.bottom
                        width: parent.width
                        spacing: 6
                        LButton {
                            objectName: "newTheme"
                            tip: qsTr("Make a new theme")
                            width: parent.width
                            text: qsTr("New theme")
                            onClicked: root.leaveThen(function() { root.themes.newTheme("") })
                        }
                        LButton {
                            objectName: "duplicateTheme"
                            tip: qsTr("Copy this theme")
                            width: parent.width
                            text: qsTr("Duplicate theme")
                            onClicked: root.leaveThen(function() { root.themes.duplicate() })
                        }
                        LButton {
                            objectName: "deleteTheme"
                            tip: root.themes.canDelete ? qsTr("Delete this theme") : ""
                            width: parent.width
                            text: qsTr("Delete theme…")
                            variant: root.themes.canDelete ? "warn" : "default"
                            opacity: root.themes.canDelete ? 1 : 0.5
                            Accessible.description: root.themes.canDelete ? "" : deleteNote.text
                            onClicked: {
                                if (root.themes.canDelete)
                                    root.confirmingDelete = true
                            }
                        }
                        Note {
                            id: deleteNote
                            objectName: "deleteThemeNote"
                            width: parent.width
                            visible: !root.themes.canDelete && root.themes.current >= 0
                            text: qsTr("The only theme for %1 can't be deleted.")
                                  .arg(root.kindName(root.themes.appliesTo).toLowerCase())
                        }
                    }
                }
                Rectangle { x: listColumn.x + listColumn.width + 12; width: 1; height: parent.height; color: Theme.border }

                // Settings.
                Flickable {
                    id: formFlick
                    objectName: "themeForm"
                    x: listColumn.x + listColumn.width + 32
                    y: 0
                    width: dialog.formWidth
                    height: parent.height
                    clip: true
                    contentHeight: form.height + 32
                    boundsBehavior: Flickable.StopAtBounds

                    Column {
                        id: form
                        y: 14
                        width: parent.width
                        spacing: 10

                        Field {
                            label: qsTr("Name")
                            Rectangle {
                                width: Math.min(280, form.width - 112)
                                height: 32
                                radius: 6
                                color: Theme.window
                                border.color: nameInput.activeFocus ? Theme.accent : Theme.border
                                TextInput {
                                    id: nameInput
                                    objectName: "themeName"
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 10
                                    verticalAlignment: TextInput.AlignVCenter
                                    clip: true
                                    color: Theme.text
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontBody
                                    text: root.themes.name
                                    onEditingFinished: root.themes.name = text
                                }
                            }
                        }
                        Field {
                            objectName: "themeForRow"
                            label: qsTr("For")
                            Repeater {
                                model: ["song", "scripture", "lower_third"]
                                delegate: Choice {
                                    required property string modelData
                                    objectName: "themeFor-" + modelData
                                    text: root.kindName(modelData)
                                    value: modelData
                                    selected: root.themes.appliesTo
                                    // A default theme stays with its kind.
                                    opacity: root.themes.isDefault && modelData !== root.themes.appliesTo ? 0.5 : 1
                                    onClicked: root.themes.setAppliesTo(modelData)
                                }
                            }
                            Note {
                                objectName: "themeForNote"
                                width: parent.width
                                visible: root.themes.isDefault
                                text: qsTr("The default theme for %1. Make another theme the default to use this one for something else.")
                                      .arg(root.kindName(root.themes.appliesTo).toLowerCase())
                            }
                        }

                        Heading { text: qsTr("WORDS") }
                        Field {
                            label: qsTr("Font")
                            Column {
                                spacing: 4
                                Rectangle {
                                    width: 220
                                    height: 30
                                    radius: 6
                                    color: Theme.window
                                    border.color: fontSearch.activeFocus ? Theme.next : Theme.border
                                    TextInput {
                                        id: fontSearch
                                        objectName: "themeFontSearch"
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        verticalAlignment: TextInput.AlignVCenter
                                        color: Theme.text
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.fontCaption
                                        clip: true
                                    }
                                    LText {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        verticalAlignment: Text.AlignVCenter
                                        visible: fontSearch.text === "" && !fontSearch.activeFocus
                                        text: root.themes.fontName
                                        color: Theme.textMuted
                                        font.pixelSize: Theme.fontCaption
                                        elide: Text.ElideRight
                                    }
                                }
                                ListView {
                                    id: fontListView
                                    objectName: "themeFontList"
                                    width: 220
                                    height: 120
                                    clip: true
                                    boundsBehavior: Flickable.StopAtBounds
                                    model: root.themes.fontList.filter(function(row) {
                                        return row.name.toLowerCase().indexOf(fontSearch.text.toLowerCase()) >= 0
                                    })
                                    section.property: "group"
                                    section.delegate: LText {
                                        required property string section
                                        width: fontListView.width
                                        height: 22
                                        verticalAlignment: Text.AlignVCenter
                                        leftPadding: 6
                                        text: section === "bundled" ? qsTr("Bundled") : qsTr("On this PC")
                                        font.pixelSize: Theme.fontCaption
                                        font.weight: Font.Medium
                                        color: Theme.textMuted
                                    }
                                    delegate: Rectangle {
                                        required property var modelData
                                        objectName: "themeFont-" + modelData.name
                                        width: fontListView.width
                                        height: 26
                                        radius: 4
                                        color: modelData.name === root.s.font ? Theme.accent : (hover.containsMouse ? Theme.border : "transparent")
                                        LText {
                                            anchors.fill: parent
                                            anchors.leftMargin: 6
                                            verticalAlignment: Text.AlignVCenter
                                            text: modelData.name
                                            color: modelData.name === root.s.font ? Theme.textOnAccent : Theme.text
                                            font.pixelSize: Theme.fontCaption
                                            elide: Text.ElideRight
                                        }
                                        MouseArea {
                                            id: hover
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: root.themes.setStyleValue("font", modelData.name)
                                        }
                                    }
                                }
                                LText {
                                    objectName: "themeFontMissing"
                                    visible: root.themes.fontMissing
                                    width: 220
                                    wrapMode: Text.WordWrap
                                    elide: Text.ElideNone
                                    text: qsTr("%1 is not installed on this PC: Noto Sans is used instead").arg(root.themes.fontName)
                                    font.pixelSize: Theme.fontCaption
                                    color: Theme.warnText
                                }
                            }
                        }
                        Field {
                            label: qsTr("Style")
                            Toggle {
                                objectName: "themeBold"
                                tip: qsTr("Make the words bold")
                                text: qsTr("Bold")
                                on: root.s.weight >= 600
                                onClicked: root.themes.setStyleValue("bold", !(root.s.weight >= 600))
                            }
                            Toggle {
                                objectName: "themeItalic"
                                tip: qsTr("Make the words italic")
                                text: qsTr("Italic")
                                on: root.s.italic === true
                                onClicked: root.themes.setStyleValue("italic", !(root.s.italic === true))
                            }
                            Toggle {
                                objectName: "themeUppercase"
                                tip: qsTr("Show the words in capital letters")
                                text: qsTr("ALL CAPS")
                                on: root.s.uppercase === true
                                onClicked: root.themes.setStyleValue("uppercase", !(root.s.uppercase === true))
                            }
                        }
                        Field {
                            label: qsTr("Largest size")
                            Stepper { objectName: "themeMaxSize"; key: "maxSize"; value: root.s.maxSize || 72 }
                        }
                        Field {
                            label: qsTr("Smallest size")
                            Stepper { key: "minSize"; value: root.s.minSize || 40 }
                        }
                        Field {
                            label: qsTr("Line spacing")
                            Stepper {
                                objectName: "themeLineHeight"
                                key: "lineHeight"
                                value: root.s.lineHeight || 1.2
                                step: 0.1
                                decimals: 1
                                suffix: "×"
                            }
                        }
                        // Two-language songs: how the second language line is drawn.
                        Field {
                            label: qsTr("Second language")
                            visible: root.themes.appliesTo === "song"
                            Toggle {
                                objectName: "themeSecondUppercase"
                                tip: qsTr("Show the second language in capital letters")
                                text: qsTr("ALL CAPS")
                                on: root.s.secondUppercase === true
                                onClicked: root.themes.setStyleValue("secondUppercase", !(root.s.secondUppercase === true))
                            }
                        }
                        Field {
                            label: qsTr("Second language spacing")
                            visible: root.themes.appliesTo === "song"
                            Stepper {
                                objectName: "themeSecondLineHeight"
                                key: "secondLineHeight"
                                value: root.s.secondLineHeight || root.s.lineHeight || 1.2
                                step: 0.1
                                decimals: 1
                                suffix: "×"
                            }
                        }
                        Field {
                            label: qsTr("Colour")
                            ColourSwatches {
                                name: "themeColour"
                                colours: ["#FFFFFF", "#FFE7A3", "#BFD3FF", "#F2C38B", "#000000"]
                                current: root.rgb(root.s.colour)
                                onPicked: c => root.themes.setStyleValue("colour", c)
                            }
                        }
                        Field {
                            label: qsTr("Outline colour")
                            visible: (root.s.outline || 0) > 0
                            ColourSwatches {
                                name: "themeOutlineColour"
                                colours: ["#000000", "#171A20", "#FFFFFF"]
                                current: root.rgb(root.s.outlineColour)
                                onPicked: c => root.themes.setStyleValue("outlineColour", c)
                            }
                        }
                        Field {
                            label: qsTr("Align")
                            Choice { text: qsTr("Left"); tip: qsTr("Line the words up on the left"); value: "left"; selected: root.s.align; onClicked: root.themes.setStyleValue("align", "left") }
                            Choice { text: qsTr("Centre"); tip: qsTr("Centre the words"); value: "center"; selected: root.s.align; onClicked: root.themes.setStyleValue("align", "center") }
                            Choice { text: qsTr("Right"); tip: qsTr("Line the words up on the right"); value: "right"; selected: root.s.align; onClicked: root.themes.setStyleValue("align", "right") }
                        }
                        Field {
                            label: qsTr("Position")
                            Choice { text: qsTr("Top"); tip: qsTr("Put the words at the top"); value: "top"; selected: root.s.valign; onClicked: root.themes.setStyleValue("valign", "top") }
                            Choice { text: qsTr("Middle"); tip: qsTr("Put the words in the middle"); value: "middle"; selected: root.s.valign; onClicked: root.themes.setStyleValue("valign", "middle") }
                            Choice { text: qsTr("Bottom"); tip: qsTr("Put the words at the bottom"); value: "bottom"; selected: root.s.valign; onClicked: root.themes.setStyleValue("valign", "bottom") }
                        }
                        Field {
                            label: qsTr("Outline")
                            Choice { text: qsTr("Off"); tip: qsTr("No line round the letters"); value: 0; selected: root.s.outline; onClicked: root.themes.setStyleValue("outline", 0) }
                            Choice { text: qsTr("Thin"); tip: qsTr("A thin line round the letters"); value: 2; selected: root.s.outline; onClicked: root.themes.setStyleValue("outline", 2) }
                            Choice { text: qsTr("Thick"); tip: qsTr("A thick line round the letters"); value: 4; selected: root.s.outline; onClicked: root.themes.setStyleValue("outline", 4) }
                        }
                        Field {
                            label: qsTr("Shadow")
                            Choice { objectName: "themeShadowOn"; tip: qsTr("Put a shadow behind the words"); text: qsTr("On"); value: true; selected: root.s.shadow; onClicked: root.themes.setStyleValue("shadow", true) }
                            Choice { text: qsTr("Off"); tip: qsTr("No shadow"); value: false; selected: root.s.shadow; onClicked: root.themes.setStyleValue("shadow", false) }
                        }
                        // Over pictures and video: a soft band behind the words when they
                        // would be hard to read (Help), or light or dark words picked too.
                        Field {
                            label: qsTr("Keep readable")
                            Choice { objectName: "themeReadableOff"; tip: qsTr("Leave the words as you set them"); text: qsTr("Off"); value: "off"; selected: root.s.readable || "help"; onClicked: root.themes.setStyleValue("readable", "off") }
                            Choice { objectName: "themeReadableHelp"; tip: qsTr("Outline, shadow or a band when the words are hard to read"); text: qsTr("Help"); value: "help"; selected: root.s.readable || "help"; onClicked: root.themes.setStyleValue("readable", "help") }
                            Choice { objectName: "themeReadableAuto"; tip: qsTr("Also pick light or dark words to suit the picture"); text: qsTr("Choose for me"); value: "auto"; selected: root.s.readable || "help"; onClicked: root.themes.setStyleValue("readable", "auto") }
                        }
                        Heading { text: qsTr("LOOKS OVER PICTURES AND VIDEO") }
                        Field {
                            objectName: "themeLooks"
                            label: qsTr("Ready made")
                            Look { look: "easyworship"; tip: qsTr("White words with a strong outline and shadow"); text: qsTr("Like EasyWorship") }
                            Look { look: "softShadow"; tip: qsTr("A soft shadow behind the words"); text: qsTr("Soft shadow") }
                            Look { look: "box"; tip: qsTr("A box behind each line"); text: qsTr("Box behind lines") }
                            Look { look: "dim"; tip: qsTr("Darken the picture behind the words"); text: qsTr("Dim the video") }
                            Look { look: "blur"; tip: qsTr("Blur the picture behind the words"); text: qsTr("Blur the video") }
                            Look { look: "off"; tip: qsTr("No extra help behind the words"); text: qsTr("Off") }
                            Toggle {
                                objectName: "themeLooksMore"
                                tip: qsTr("Show the finer settings of the look")
                                text: qsTr("More…")
                                on: root.moreLooks
                                onClicked: root.moreLooks = !root.moreLooks
                            }
                        }
                        Field {
                            label: ""
                            RemoveButton {
                                objectName: "themeLookForAll"
                                label: qsTr("Use this look for every theme")
                                Accessible.name: armed ? qsTr("Click again to change every theme") : label
                                onConfirmed: root.themes.useLookForAll()
                            }
                        }
                        Field {
                            label: qsTr("Shadow distance")
                            visible: root.moreLooks
                            Stepper { objectName: "themeShadowDistance"; key: "shadowDistance"; value: root.s.shadowDistance !== undefined ? root.s.shadowDistance : 4; step: 1 }
                        }
                        Field {
                            label: qsTr("Shadow blur")
                            visible: root.moreLooks
                            Stepper { objectName: "themeShadowBlur"; key: "shadowBlur"; value: root.s.shadowBlur !== undefined ? root.s.shadowBlur : 3; step: 1 }
                        }
                        Field {
                            label: qsTr("Shadow strength")
                            visible: root.moreLooks
                            Stepper { objectName: "themeShadowOpacity"; key: "shadowOpacity"; value: root.s.shadowOpacity !== undefined ? root.s.shadowOpacity : 0.75; step: 0.05; decimals: 2; suffix: "" }
                        }
                        Field {
                            label: qsTr("Outline strength")
                            visible: root.moreLooks
                            Stepper { objectName: "themeOutlineOpacity"; key: "outlineOpacity"; value: root.s.outlineOpacity !== undefined ? root.s.outlineOpacity : 1; step: 0.05; decimals: 2; suffix: "" }
                        }
                        Field {
                            label: qsTr("Box strength")
                            visible: root.moreLooks
                            Stepper { objectName: "themeLineBoxOpacity"; key: "lineBoxOpacity"; value: root.s.lineBoxOpacity !== undefined ? root.s.lineBoxOpacity : 0.8; step: 0.05; decimals: 2; suffix: "" }
                        }
                        Field {
                            label: qsTr("Dim behind words")
                            visible: root.moreLooks
                            Stepper { objectName: "themeBackdropDim"; key: "backdropDim"; value: root.s.backdropDim || 0; step: 0.05; decimals: 2; suffix: "" }
                        }
                        Field {
                            label: qsTr("Margins")
                            Choice { text: qsTr("Narrow"); tip: qsTr("Words may go nearer the edges"); value: 0.03; selected: Math.round((root.s.safeArea ? root.s.safeArea.x : 0.05) * 100) / 100; onClicked: root.themes.setStyleValue("margin", 0.03) }
                            Choice { text: qsTr("Normal"); tip: qsTr("The usual space round the words"); value: 0.05; selected: Math.round((root.s.safeArea ? root.s.safeArea.x : 0.05) * 100) / 100; onClicked: root.themes.setStyleValue("margin", 0.05) }
                            Choice { text: qsTr("Wide"); tip: qsTr("More space round the words"); value: 0.1; selected: Math.round((root.s.safeArea ? root.s.safeArea.x : 0.05) * 100) / 100; onClicked: root.themes.setStyleValue("margin", 0.1) }
                        }

                        Heading { text: qsTr("BACKGROUND") }
                        Field {
                            label: qsTr("Colour")
                            Choice {
                                objectName: "themeBackgroundNone"
                                tip: qsTr("No background of its own")
                                text: qsTr("None")
                                value: "none"
                                selected: root.themes.backgroundKind
                                onClicked: root.themes.clearBackground()
                            }
                            ColourSwatches {
                                name: "themeBackground"
                                colours: ["#000000", "#14213D", "#1B1F2B", "#23262D", "#2E1F3A"]
                                current: root.themes.backgroundKind === "colour" ? root.rgb(root.themes.background) : ""
                                onPicked: c => root.themes.setBackgroundColour(c)
                            }
                        }
                        Field {
                            label: qsTr("Picture or video")
                            Repeater {
                                model: root.themes.mediaChoices
                                delegate: Rectangle {
                                    id: thumb
                                    required property var modelData
                                    required property int index
                                    objectName: "themeBackgroundMedia-" + index
                                    readonly property bool chosen: root.themes.backgroundPath === modelData.path
                                    width: 60
                                    height: 34
                                    radius: 4
                                    color: Theme.sunken
                                    border.width: chosen ? 2 : 1
                                    border.color: chosen ? Theme.accent : Theme.border
                                    Accessible.role: Accessible.Button
                                    Accessible.name: (modelData.kind === "video" ? qsTr("Motion video: %1") : qsTr("Picture: %1"))
                                                     .arg(modelData.title)
                                    Image {
                                        anchors.fill: parent
                                        anchors.margins: thumb.border.width
                                        source: String(thumb.modelData.thumbnail) !== "" ? thumb.modelData.thumbnail
                                              : thumb.modelData.kind === "image" ? "file:" + thumb.modelData.path : ""
                                        sourceSize: Qt.size(120, 68)
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                        clip: true
                                    }
                                    // A video: a small play mark.
                                    Rectangle {
                                        visible: thumb.modelData.kind === "video"
                                        anchors.right: parent.right
                                        anchors.bottom: parent.bottom
                                        anchors.margins: 3
                                        width: 14
                                        height: 12
                                        radius: 3
                                        color: Theme.slideButton
                                        LText {
                                            anchors.centerIn: parent
                                            text: "▶"
                                            font.pixelSize: 7
                                            color: Theme.textOnSlideButton
                                        }
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: root.themes.setBackgroundMedia(thumb.modelData.row)
                                    }
                                }
                            }
                            LButton {
                                objectName: "themeBackgroundFile"
                                tip: qsTr("Use a picture or video from this computer")
                                text: qsTr("From a file…")
                                onClicked: root.chooseBackgroundFile()
                            }
                            Note {
                                objectName: "themeBackgroundName"
                                width: parent.width
                                text: root.themes.backgroundKind === "video" ? qsTr("Motion video: %1").arg(root.themes.backgroundName)
                                    : root.themes.backgroundKind === "image" ? qsTr("Picture: %1").arg(root.themes.backgroundName)
                                    : root.themes.backgroundKind === "colour" ? qsTr("A colour")
                                    : qsTr("None: black, or the background already on screen")
                            }
                        }

                        Heading { text: qsTr("REFERENCE / CREDITS LINE") }
                        Field {
                            label: qsTr("Where")
                            Choice { objectName: "themeFooter-below"; tip: qsTr("Show the reference under the words"); text: qsTr("Below the words"); value: "below"; selected: root.s.footerPosition; onClicked: root.themes.setStyleValue("footerPosition", "below") }
                            Choice { objectName: "themeFooter-above"; tip: qsTr("Show the reference over the words"); text: qsTr("Above the words"); value: "above"; selected: root.s.footerPosition; onClicked: root.themes.setStyleValue("footerPosition", "above") }
                            Choice { objectName: "themeFooter-none"; tip: qsTr("Hide the reference and copyright line"); text: qsTr("Off"); value: "none"; selected: root.s.footerPosition; onClicked: root.themes.setStyleValue("footerPosition", "none") }
                        }
                        Field {
                            label: qsTr("Placed")
                            Choice {
                                objectName: "themeFollows-on"
                                tip: qsTr("Keep the line close to the words")
                                text: qsTr("Right by the words")
                                value: true
                                selected: root.scripture || root.s.footerFollowsText === true
                                onClicked: root.themes.setStyleValue("footerFollowsText", true)
                            }
                            Choice {
                                objectName: "themeFollows-off"
                                tip: qsTr("Keep the line at the edge of the screen")
                                text: qsTr("At the edge of the screen")
                                value: false
                                selected: root.scripture || root.s.footerFollowsText === true
                                opacity: root.scripture ? 0.5 : 1
                                onClicked: {
                                    if (!root.scripture)
                                        root.themes.setStyleValue("footerFollowsText", false)
                                }
                            }
                            Note {
                                width: parent.width
                                visible: root.scripture
                                text: qsTr("Scripture: the reference is always right by the verse.")
                            }
                        }
                        Field {
                            label: qsTr("Size")
                            Stepper { objectName: "themeFooterSize"; key: "footerSize"; value: root.s.footerSize || 28; step: 2 }
                        }
                        Field {
                            label: qsTr("Colour")
                            ColourSwatches {
                                name: "themeFooterColour"
                                colours: ["#C9CED6", "#F2C38B", "#FFFFFF", "#FFE7A3"]
                                current: root.rgb(root.s.footerColour)
                                onPicked: c => root.themes.setStyleValue("footerColour", c)
                            }
                        }
                    }
                }
                Rectangle { id: previewLine; x: formFlick.x + formFlick.width + 16; width: 1; height: parent.height; color: Theme.border }

                // Preview.
                Flickable {
                    id: previewFlick
                    objectName: "themePreviewColumn"
                    x: previewLine.x + 17
                    y: 0
                    width: parent.width - x - 16
                    height: parent.height
                    clip: true
                    contentHeight: previewColumn.height + 28
                    boundsBehavior: Flickable.StopAtBounds
                    Column {
                        id: previewColumn
                        y: 14
                        width: parent.width
                        spacing: 10

                        SectionLabel { text: qsTr("PREVIEW") }
                        Rectangle {
                            id: preview
                            objectName: "themePreview"
                            width: parent.width
                            height: Math.round(width * 9 / 16)
                            color: root.themes.backgroundKind === "colour" ? root.themes.background : Theme.slideBackground
                            border.color: Theme.border
                            clip: true

                            Item {
                                id: previewBehind
                                anchors.fill: parent
                                // A picture, or a motion video's first picture.
                                Image {
                                    objectName: "themePreviewPicture"
                                    anchors.fill: parent
                                    visible: root.themes.backgroundKind === "image" || root.themes.backgroundKind === "video"
                                    source: visible ? root.themes.backgroundPicture : ""
                                    sourceSize: Qt.size(640, 360)
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                }
                                Image {
                                    objectName: "themePreviewBusy"
                                    anchors.fill: parent
                                    visible: root.busyPicture
                                    source: visible ? Qt.resolvedUrl("images/sample-backdrop.png") : ""
                                    sourceSize: Qt.size(640, 360)
                                    fillMode: Image.PreserveAspectCrop
                                }
                            }
                            SlideContent {
                                anchors.fill: parent
                                kind: "text"
                                text: root.themes.previewText
                                style: root.themes.previewStyle
                                footer: root.themes.previewFooter
                                layerName: "slide"
                                backdropPicture: root.busyPicture || root.themes.backgroundKind === "image"
                                                 || root.themes.backgroundKind === "video"
                                backdropSource: backdropPicture ? previewBehind : null
                            }
                            // Safe area guide.
                            Rectangle {
                                readonly property var area: root.s.safeArea || ({ x: 0.05, y: 0.05, w: 0.9, h: 0.9 })
                                x: area.x * preview.width
                                y: area.y * preview.height
                                width: area.w * preview.width
                                height: area.h * preview.height
                                color: Theme.clear
                                border.color: Theme.slideGuideStrong
                                border.width: 1
                            }
                            // Says a motion video plays here (operator only).
                            Rectangle {
                                visible: root.themes.backgroundKind === "video"
                                anchors.left: parent.left
                                anchors.top: parent.top
                                anchors.margins: 6
                                width: videoNote.implicitWidth + 12
                                height: 18
                                radius: 4
                                color: Theme.slideButton
                                LText {
                                    id: videoNote
                                    anchors.centerIn: parent
                                    text: qsTr("▶ Motion video")
                                    font.pixelSize: 10
                                    color: Theme.textOnSlideButton
                                }
                            }
                        }

                        Toggle {
                            objectName: "themeBusyPicture"
                            tip: qsTr("Try the theme over a busy picture")
                            text: qsTr("Show over a busy picture")
                            width: Math.min(implicitWidth, previewColumn.width)
                            on: root.busyPicture
                            onClicked: root.busyPicture = !root.busyPicture
                        }

                        LText {
                            text: qsTr("Words to try it with")
                            font.pixelSize: Theme.fontCaption
                            color: Theme.textMuted
                        }
                        Flow {
                            width: parent.width
                            spacing: 6
                            Repeater {
                                model: root.themes.sampleChoices
                                delegate: Choice {
                                    required property string modelData
                                    required property int index
                                    objectName: "themeSample-" + index
                                    implicitHeight: 28
                                    fontSize: 11
                                    width: Math.min(implicitWidth, previewColumn.width)
                                    text: modelData
                                    value: index
                                    selected: root.themes.sample
                                    onClicked: root.themes.sample = index
                                }
                            }
                        }

                        LText {
                            width: parent.width
                            wrapMode: Text.WordWrap
                            elide: Text.ElideNone
                            font.pixelSize: Theme.fontCaption
                            color: root.themes.isDefault ? Theme.textMuted : Theme.warnText
                            text: root.themes.isDefault
                                  ? qsTr("The default theme for %1. Saving updates every item that uses it.")
                                    .arg(root.kindName(root.themes.appliesTo).toLowerCase())
                                  : qsTr("Not used for all %1: only the default theme is. This one is used only by items you give it. To use it for all, make it the default.")
                                    .arg(root.kindName(root.themes.appliesTo).toLowerCase())
                            // Plain about who it reaches (a background set on a
                            // theme that is not the default reached nothing).
                        }
                        LButton {
                            objectName: "makeDefaultTheme"
                            tip: qsTr("New %1 will use this theme").arg(root.kindName(root.themes.appliesTo).toLowerCase())
                            visible: !root.themes.isDefault
                            text: qsTr("Make default for %1").arg(root.kindName(root.themes.appliesTo).toLowerCase())
                            width: Math.min(implicitWidth, previewColumn.width)
                            onClicked: root.themes.makeDefault()
                        }
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: Theme.border }
            // Use this theme (and its background) for every song or scripture?
            ColumnLayout {
                objectName: "themeForAllQuestion"
                Layout.fillWidth: true
                visible: root.askingForAll
                spacing: 6
                LText {
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    font.pixelSize: Theme.fontCaption
                    text: qsTr("Use this theme and its background for all %1?").arg(root.kindName(root.themes.appliesTo).toLowerCase())
                }
                Flow {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    spacing: 6
                    LButton {
                        objectName: "themeForAllYes"
                        variant: "primary"
                        text: qsTr("Use for all %1").arg(root.kindName(root.themes.appliesTo).toLowerCase())
                        onClicked: root.answerForAll(true)
                    }
                    LButton {
                        objectName: "themeForAllNo"
                        text: qsTr("Only items I give it")
                        onClicked: root.answerForAll(false)
                    }
                }
            }
            RowLayout {
                Layout.fillWidth: true
                Layout.margins: 12
                Layout.leftMargin: 20
                Layout.rightMargin: 20
                spacing: 8
                LText {
                    Layout.fillWidth: true
                    visible: root.themes.dirty
                    text: qsTr("Unsaved changes")
                    font.pixelSize: Theme.fontCaption
                    color: Theme.warnHint
                }
                Item { Layout.fillWidth: true; visible: !root.themes.dirty }
                LButton {
                    objectName: "revertTheme"
                    tip: qsTr("Go back to the theme as last saved")
                    text: qsTr("Revert")
                    opacity: root.themes.dirty ? 1 : 0.5
                    onClicked: root.themes.revert()
                }
                LButton {
                    objectName: "saveTheme"
                    tip: qsTr("Save the theme")
                    text: qsTr("Save")
                    variant: "primary"
                    opacity: root.themes.dirty ? 1 : 0.5
                    onClicked: root.saveTheme()
                }
            }
        }
    }

    Loader {
        id: backgroundDialog
        active: false
        sourceComponent: FileDialog {
            title: qsTr("Choose a picture or video for the background")
            nameFilters: [qsTr("Pictures and videos (*.png *.jpg *.jpeg *.webp *.bmp *.gif *.mp4 *.m4v *.mov *.webm *.mkv *.avi *.mpg *.mpeg *.wmv)")]
            Component.onCompleted: open()
            onAccepted: {
                const file = selectedFile
                backgroundDialog.active = false
                root.themes.setBackgroundFile(file)
            }
            onRejected: backgroundDialog.active = false
        }
    }
}
