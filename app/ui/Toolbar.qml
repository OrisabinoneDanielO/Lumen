import QtQuick
import QtQuick.Layouts
import QtQuick.Window

// Top toolbar, in groups: logo | Show/Edit | plan name | Timers, Props,
// Message | Clear ▾ (Background, Slide, Props, Message, All), Logo, Black |
// output status lights (click Main to turn the output on or off).
Rectangle {
    id: root

    required property QtObject controller
    // The running timer, e.g. "Sermon 24:13" (empty when none runs).
    property string timerSummary
    signal timersRequested()
    signal messageRequested()
    signal searchRequested()
    signal stageRequested()
    signal propsRequested()
    signal streamRequested()
    // Main clicked while the output is on: the window asks before turning it off.
    signal outputOffRequested()
    property bool streamConnected: false
    // Whether the stage display is up (batch 13).
    property bool stageConnected: false

    implicitHeight: 58
    // Escape, or a popover opening: the Clear menu goes (true if it was open).
    function closeMenus() {
        const open = clearMenu.visible
        clearMenu.visible = false
        return open
    }
    // With glass (Plan ▾ → Appearance → Glass) the bar itself is clear and
    // its groups float as separate clear-glass capsules (brand, Show/Edit,
    // Timers/Props/Message, the Clear/Logo/Black group, the output lights),
    // as in design/mockups/Appearance.html. Without glass, the solid bar.
    color: Theme.panelFill

    // Narrower windows: first the F-key hints go (the keys still work, are
    // named for screen readers and are shown in the Clear menu), then the
    // name next to the logo goes. Every button and the output lights stay on
    // screen, with their full words. Translations are often longer than
    // English: the widths where this happens move by how much wider the
    // translated labels are.
    // Where the popovers that open from the bar sit: under their button.
    readonly property Item timersItem: timersButton
    readonly property Item propsItem: propsButton
    readonly property Item messageItem: messageButton
    readonly property bool compact: width < 1500 + extraLong
    readonly property bool narrow: width < 1320 + extraLong
    // Smaller than the bar's words allow for (the window's minimum is wider;
    // this is a screen smaller than that): the outputs show only their
    // lights (named for screen readers), so no button is ever cut off.
    readonly property bool crowded: width < 940 + extraLong
    FontMetrics {
        id: metrics
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontCaption
    }
    function widthOf(texts) {
        return texts.reduce((sum, t) => sum + metrics.advanceWidth(t), 0)
    }
    readonly property real extraLong: Math.max(0,
        widthOf([qsTr("Show"), qsTr("Edit"), qsTr("Timers"), qsTr("Props"), qsTr("Message"), qsTr("Clear"),
                 qsTr("Logo"), qsTr("Black"), qsTr("Main"), qsTr("Stage"), qsTr("Stream")])
        - widthOf(["Show", "Edit", "Timers", "Props", "Message", "Clear", "Logo", "Black", "Main", "Stage",
                   "Stream"]))
    // Space around and between the groups: less on narrow windows.
    readonly property int edge: narrow ? Theme.space3 : Theme.space4
    readonly property int gap: narrow ? Theme.space2 + 2 : Theme.space4
    // The capsules' own padding (glass only): brand, the two button groups
    // and the lights.
    readonly property real capsuleExtra: 2 * 14 + 2 * 4 + 2 * 4 + 2 * 14
    onWidthChanged: if (clearMenu.visible) clearMenu.visible = false

    Rectangle {
        visible: !Theme.glass // glass has its own rim
        anchors.bottom: parent.bottom
        width: parent.width
        height: 1
        color: Theme.border
    }

    component BarButton: LButton { capsule: true }

    component ModeButton: Rectangle {
        id: modeButton
        property string label
        property string mode
        // Said under the button after a moment's hover (what the mode is for).
        property string hint
        readonly property bool active: root.controller.mode === mode

        width: modeLabel.implicitWidth + 28
        height: Theme.controlSmall + 2
        radius: Theme.glass ? height / 2 : Theme.controlRadius - 2
        color: active ? (Theme.glass ? Theme.glassSegmentOn : Theme.border) : "transparent"
        Accessible.role: Accessible.RadioButton
        Accessible.name: label
        Accessible.checked: active
        Accessible.description: hint
        Accessible.onPressAction: root.controller.mode = modeButton.mode
        activeFocusOnTab: true
        Keys.onReturnPressed: root.controller.mode = modeButton.mode
        Keys.onEnterPressed: root.controller.mode = modeButton.mode
        Rectangle {
            objectName: "focusRing"
            visible: modeButton.activeFocus
            anchors.fill: parent
            anchors.margins: 0
            radius: modeButton.radius
            color: "transparent"
            border.width: Theme.focusRingWidth
            border.color: Theme.focusRing
        }

        LText {
            id: modeLabel
            anchors.centerIn: parent
            text: modeButton.label
            font.weight: modeButton.active ? Font.DemiBold : Font.Normal
            color: modeButton.active ? Theme.text : Theme.textMuted
        }
        MouseArea {
            id: modeMouse
            anchors.fill: parent
            hoverEnabled: modeButton.hint !== ""
            cursorShape: Qt.PointingHandCursor
            onClicked: root.controller.mode = modeButton.mode
        }
        Timer {
            id: hintDelay
            interval: 600
            running: modeMouse.containsMouse
        }
        Rectangle {
            objectName: modeButton.objectName + "Hint"
            visible: modeButton.hint !== "" && modeMouse.containsMouse && !hintDelay.running
            z: 100
            x: 0
            y: modeButton.height + 8
            width: Math.min(300, hintText.implicitWidth + 20)
            height: hintText.implicitHeight + 14
            radius: Theme.controlRadius - 2
            color: Theme.popupFill
            border.color: Theme.popupStroke
            LText {
                id: hintText
                anchors.fill: parent
                anchors.margins: 7
                text: modeButton.hint
                wrapMode: Text.WordWrap
                font.pixelSize: Theme.fontCaption
                color: Theme.text
            }
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: root.edge
        anchors.rightMargin: root.edge
        spacing: root.gap

        Capsule {
            id: brand
            objectName: "brandCapsule"
            spacing: 8
            padding: 6
            sidePadding: 14
            LumenLogo {
                anchors.verticalCenter: parent.verticalCenter
            }
            LText {
                anchors.verticalCenter: parent.verticalCenter
                visible: !root.narrow
                text: "Lumen"
                font.pixelSize: Theme.fontTitle
                font.bold: true
            }
        }

        // Show / Edit mode switch. Edit stays hidden until editing works
        // (experimental/editor setting).
        Rectangle {
            id: modeSwitch
            objectName: "modeSwitch"
            implicitWidth: modes.implicitWidth + 8
            implicitHeight: modes.implicitHeight + 8
            radius: Theme.glass ? height / 2 : Theme.controlRadius
            color: Theme.glass ? Theme.clear : Theme.window
            border.color: Theme.glass ? Theme.clear : Theme.border
            // With glass, a capsule of its own.
            Loader {
                anchors.fill: parent
                z: -1
                active: Theme.glass
                sourceComponent: GlassPanel { kind: "capsule" }
            }

            Row {
                id: modes
                anchors.centerIn: parent
                spacing: 2

                ModeButton {
                    objectName: "showMode"
                    label: qsTr("Show")
                    mode: "show"
                    hint: qsTr("Run the service: send slides to the screens.")
                }
                ModeButton {
                    objectName: "editMode"
                    label: qsTr("Edit")
                    mode: "edit"
                    hint: qsTr("Design slides (text, pictures, shapes, clocks), arrange a song's parts, set a slide's background. Nothing here reaches the screen. To type a song's words, use New song… or Edit words….")
                    visible: root.controller.editAvailable
                }
            }
        }

        ColumnLayout {
            spacing: 2
            Layout.fillWidth: true
            Layout.minimumWidth: root.narrow ? 40 : 80

            LText {
                Layout.fillWidth: true
                text: root.controller.planName
                font.weight: Font.DemiBold
            }
            LText {
                Layout.fillWidth: true
                text: root.controller.planDetail
                font.pixelSize: Theme.fontCaption
                color: Theme.textMuted
            }
        }

        // Two groups (each its own capsule with glass), spaced as one row
        // without it.
        Row {
            spacing: Theme.glass ? 8 : 6
          Capsule {
            id: talkCapsule
            objectName: "talkCapsule"
            spacing: 6
            // The quick finder (a magnifying glass, drawn: no font has to
            // have the sign).
            BarButton {
                objectName: "searchButton"
                implicitWidth: Theme.controlNormal
                tip: qsTr("Find anything (Ctrl+K)")
                Accessible.name: qsTr("Find anything")
                onClicked: root.searchRequested()
                Rectangle {
                    x: parent.width / 2 - 7
                    y: parent.height / 2 - 7
                    width: 11
                    height: 11
                    radius: 5.5
                    color: "transparent"
                    border.width: 2
                    border.color: Theme.text
                }
                Rectangle {
                    x: parent.width / 2 + 1
                    y: parent.height / 2 + 3
                    width: 7
                    height: 2
                    rotation: 45
                    color: Theme.text
                }
            }
            BarButton {
                id: timersButton
                objectName: "timersButton"
                text: root.timerSummary !== "" ? root.timerSummary : qsTr("Timers")
                onClicked: root.timersRequested()
            }
            BarButton {
                id: propsButton
                objectName: "propsButton"
                text: qsTr("Props")
                onClicked: root.propsRequested()
            }
            BarButton {
                id: messageButton
                objectName: "messageButton"
                text: qsTr("Message")
                variant: root.controller.messageShown !== "" ? "primary" : "default"
                onClicked: root.messageRequested()
            }
          }
            Item { visible: !Theme.glass; width: 6; height: 1 }
          Capsule {
            id: clearCapsule
            objectName: "clearCapsule"
            spacing: 6
            BarButton {
                id: clearMenuButton
                objectName: "clearMenuButton"
                text: qsTr("Clear") + " \u25BE"
                variant: clearMenu.visible ? "primary" : "default"
                Accessible.name: qsTr("Clear")
                onClicked: clearMenu.visible = !clearMenu.visible
            }
            BarButton {
                id: logoButton
                objectName: "logo"
                text: qsTr("Logo"); hint: "F6"; showHint: !root.compact
                variant: root.controller.logoOn ? "primary" : "default"
                onClicked: root.controller.toggleLogo()
            }
            BarButton {
                id: blackButton
                objectName: "black"
                text: qsTr("Black"); hint: "F7"; showHint: !root.compact
                variant: root.controller.blackOn ? "primary" : "black"
                onClicked: root.controller.toggleBlack()
            }
          }
        }

        // Main, Stage (batch 13) and Stream (batch 15): click Main to turn
        // the output off or on, Stage or Stream for their settings.
        Capsule {
            id: outputs
            objectName: "outputsCapsule"
            spacing: root.narrow ? Theme.space2 : Theme.space3
            padding: 8
            sidePadding: 14

            Repeater {
                model: [
                    { name: qsTr("Main"), connected: root.controller.outputConnected,
                      tip: qsTr("Main output: click to turn it on or off") },
                    { name: qsTr("Stage"), connected: root.stageConnected,
                      tip: qsTr("Stage display: click for its settings") },
                    { name: qsTr("Stream"), connected: root.streamConnected,
                      tip: qsTr("Stream output: click for its settings") }
                ]

                delegate: Row {
                    id: output
                    required property var modelData
                    required property int index
                    objectName: "output-" + index
                    spacing: 6
                    Accessible.role: Accessible.StaticText
                    Accessible.name: modelData.name + (modelData.connected ? qsTr(" connected")
                                                                           : qsTr(" not connected"))

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 8
                        height: 8
                        radius: 4
                        color: output.modelData.connected ? Theme.ok : Theme.unknown
                        Loader {
                            anchors.fill: parent
                            active: outputHover.hovered
                            sourceComponent: LToolTip { text: output.modelData.tip }
                        }
                    }
                    LText {
                        visible: !root.crowded
                        text: output.modelData.name
                        font.pixelSize: Theme.fontCaption
                        color: Theme.textMuted
                    }
                    // Main turns the output on and off; Stage opens the stage
                    // display's settings.
                    TapHandler {
                        onTapped: output.index === 0 ? (root.controller.outputConnected ? root.outputOffRequested()
                                                                                        : root.controller.toggleOutput())
                                  : output.index === 1 ? root.stageRequested() : root.streamRequested()
                    }
                    HoverHandler {
                        id: outputHover
                        cursorShape: Qt.PointingHandCursor
                    }
                }
            }
        }
    }

    // Anything outside the menu closes it (a click on the toolbar goes on to
    // the button under it).
    MouseArea {
        id: clearDismiss
        parent: root.Window.contentItem
        z: 1000.5 // over a popover, and Main's click-away area, under the menu
        anchors.fill: parent
        enabled: clearMenu.visible
        visible: enabled
        acceptedButtons: Qt.AllButtons
        onPressed: mouse => {
            const m = clearMenu.mapFromItem(clearDismiss, mouse.x, mouse.y)
            const t = root.mapFromItem(clearDismiss, mouse.x, mouse.y)
            if ((m.x >= 0 && m.y >= 0 && m.x < clearMenu.width && m.y < clearMenu.height)
                    || (t.x >= 0 && t.y >= 0 && t.x < root.width && t.y < root.height)) {
                mouse.accepted = false
                return
            }
            clearMenu.visible = false
        }
    }

    // Clear ▾: what to take off the screen. Each item keeps the name of the
    // button it replaced (clearBackground...), and F1 to F5 still work.
    GlassPopup {
        id: clearMenu
        objectName: "clearMenu"
        visible: false
        // Over every popover (the Message popover opens in the same place)
        // and Main's click-away area, so its items always get the click.
        parent: root.Window.contentItem
        z: 1001
        onVisibleChanged: if (visible) place()
        function place() {
            const p = clearMenuButton.mapToItem(parent, clearMenuButton.width / 2, 0)
            const below = root.mapToItem(parent, 0, root.height).y
            x = Math.max(8, Math.min(parent.width - width - 8, p.x - width / 2))
            y = below + 4
        }
        width: clearColumn.implicitWidth + 2 * Theme.space2
        height: clearColumn.implicitHeight + 2 * Theme.space2
        solidRadius: Theme.controlRadius
        growFrom: Item.Top

        Column {
            id: clearColumn
            anchors.centerIn: parent
            spacing: Theme.space1
            readonly property real widest: Math.max(...[qsTr("Background"), qsTr("Slide"), qsTr("Props"),
                                                        qsTr("Message"), qsTr("All")].map(t => metrics.advanceWidth(t)))
                                           + metrics.advanceWidth("F1") + 5 + 2 * Theme.controlPadding
            Repeater {
                model: [
                    { layer: "background", name: qsTr("Background"), object: "clearBackground", hint: "F1" },
                    { layer: "slide", name: qsTr("Slide"), object: "clearSlide", hint: "F2" },
                    { layer: "props", name: qsTr("Props"), object: "clearProps", hint: "F3" },
                    { layer: "messages", name: qsTr("Message"), object: "clearMessages", hint: "F4" },
                    { layer: "all", name: qsTr("All"), object: "clearAll", hint: "F5" }
                ]
                delegate: Item {
                    id: entry
                    required property var modelData
                    objectName: "clearMenu-" + modelData.layer
                    width: clearColumn.widest
                    height: Theme.controlNormal
                    LButton {
                        anchors.fill: parent
                        objectName: entry.modelData.object
                        text: entry.modelData.name
                        hint: entry.modelData.hint
                        variant: entry.modelData.layer === "all" ? "danger" : "default"
                        Accessible.name: qsTr("Clear") + " " + entry.modelData.name + " (" + entry.modelData.hint + ")"
                        onClicked: {
                            if (entry.modelData.layer === "all")
                                root.controller.clearAll()
                            else
                                root.controller.clearLayer(entry.modelData.layer)
                            clearMenu.visible = false
                        }
                    }
                }
            }
        }
    }
}
