import QtQuick
import QtQuick.Layouts

// Top toolbar: logo, Show/Edit switch, plan name, Timers and Message
// (batch 12), Clear buttons, Logo, Black and output status lights (click
// Main to turn the output on or off).
Rectangle {
    id: root

    required property QtObject controller
    // The running timer, e.g. "Sermon 24:13" (empty when none runs).
    property string timerSummary
    signal timersRequested()
    signal messageRequested()
    signal stageRequested()
    signal propsRequested()
    signal streamRequested()
    // Main clicked while the output is on: the window asks before turning it off.
    signal outputOffRequested()
    property bool streamConnected: false
    // Whether the stage display is up (batch 13).
    property bool stageConnected: false

    implicitHeight: 58
    // With glass (Plan ▾ → Appearance → Glass) the bar itself is clear and
    // its groups float as separate clear-glass capsules (brand, Show/Edit,
    // Timers/Props/Message, the Clear/Logo/Black group, the output lights),
    // as in design/mockups/Appearance.html. Without glass, the solid bar.
    color: Theme.panelFill

    // Narrower windows: first the F-key hints go (the keys still work and
    // are named for screen readers), then the Clear buttons shorten to
    // "Clear: BG Slide Props Msg All" and the name next to the logo goes.
    // Every button and the output lights stay on screen.
    // Translations are often longer than English: the widths where this
    // happens move by how much wider the translated labels are, and a third
    // step ("tight", never needed in English) uses short words.
    // Where the popovers that open from the bar sit: under their button.
    readonly property Item timersItem: timersButton
    readonly property Item propsItem: propsButton
    readonly property Item messageItem: messageButton
    readonly property bool compact: width < 1500 + extraLong
    readonly property bool narrow: width < 1320 + extraLong
    readonly property bool tight: width < 1024 + extraShort
    FontMetrics {
        id: metrics
        font.family: Theme.fontFamily
        font.pixelSize: 12
    }
    function widthOf(texts) {
        return texts.reduce((sum, t) => sum + metrics.advanceWidth(t), 0)
    }
    readonly property real extraLong: Math.max(0,
        widthOf([qsTr("Show"), qsTr("Edit"), qsTr("Timers"), qsTr("Props"), qsTr("Message"), qsTr("Clear BG"),
                 qsTr("Clear Slide"), qsTr("Clear Props"), qsTr("Clear Msg"), qsTr("Clear All"), qsTr("Logo"),
                 qsTr("Black"), qsTr("Main"), qsTr("Stage"), qsTr("Stream")])
        - widthOf(["Show", "Edit", "Timers", "Props", "Message", "Clear BG", "Clear Slide", "Clear Props",
                   "Clear Msg", "Clear All", "Logo", "Black", "Main", "Stage", "Stream"]))
    readonly property real extraShort: Math.max(0,
        widthOf([qsTr("Show"), qsTr("Edit"), qsTr("Timers"), qsTr("Props"), qsTr("Message"), qsTr("Clear"),
                 qsTr("BG"), qsTr("Slide"), qsTr("Props"), qsTr("Msg"), qsTr("All"), qsTr("Logo"), qsTr("Black"),
                 qsTr("Main"), qsTr("Stage"), qsTr("Stream")])
        - widthOf(["Show", "Edit", "Timers", "Props", "Message", "Clear", "BG", "Slide", "Props", "Msg", "All",
                   "Logo", "Black", "Main", "Stage", "Stream"]))

    // Last resort, for a window narrower than the steps above allow for
    // (a long translation, a font that measures wider on some computer):
    // Clear BG, Slide, Props and Msg fold into a "Clear" menu. Clear All,
    // Logo, Black and the output lights always stay on the bar. Worked out
    // from the label widths, not from where the buttons ended up, so it
    // never flips back and forth.
    readonly property real clearGroupWidth: {
        const labels = root.narrow ? [qsTr("BG"), qsTr("Slide"), qsTr("Props"), qsTr("Msg")]
                                   : [qsTr("Clear BG"), qsTr("Clear Slide"), qsTr("Clear Props"), qsTr("Clear Msg")]
        const hint = root.compact ? 0 : metrics.advanceWidth("F1") + 5
        return labels.reduce((sum, t) => sum + metrics.advanceWidth(t) + hint + 24 + 6, 0)
               + (root.narrow && !root.tight ? metrics.advanceWidth(qsTr("Clear")) + 6 : 0)
    }
    readonly property real neededWidth: 2 * edge + 4 * gap + brand.implicitWidth + modeSwitch.implicitWidth
        + (root.narrow ? 40 : 80) + timersButton.implicitWidth + propsButton.implicitWidth
        + messageButton.implicitWidth + 2 * 6 + 6 + 6 + 6 + clearGroupWidth + clearAllButton.implicitWidth
        + logoButton.implicitWidth + blackButton.implicitWidth + 2 * 6 + outputs.implicitWidth
        + (Theme.glass ? capsuleExtra : 0)
    // The capsules' own padding (glass only): brand, the two button groups
    // and the lights.
    readonly property real capsuleExtra: 2 * 14 + 2 * 4 + 2 * 4 + 2 * 14
    readonly property bool clearsFolded: width > 0 && neededWidth > width
    // Space around and between the groups: less on narrow windows.
    readonly property int edge: narrow ? 12 : 16
    readonly property int gap: narrow ? 10 : 16
    onClearsFoldedChanged: if (!clearsFolded) clearMenu.visible = false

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
        height: 30
        radius: Theme.glass ? height / 2 : 6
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
            radius: 6
            color: Theme.popupFill
            border.color: Theme.popupStroke
            LText {
                id: hintText
                anchors.fill: parent
                anchors.margins: 7
                text: modeButton.hint
                wrapMode: Text.WordWrap
                font.pixelSize: 12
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
                font.pixelSize: 16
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
            radius: Theme.glass ? height / 2 : 8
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
                font.pixelSize: 12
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
            BarButton {
                id: timersButton
                objectName: "timersButton"
                text: root.timerSummary !== "" ? root.timerSummary
                      : root.tight ? qsTr("Timers", "toolbar, short") : qsTr("Timers")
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
                text: root.tight ? qsTr("Msg") : qsTr("Message")
                variant: root.controller.messageShown !== "" ? "primary" : "default"
                onClicked: root.messageRequested()
            }
          }
            Item { visible: !Theme.glass; width: 6; height: 1 }
          Capsule {
            id: clearCapsule
            objectName: "clearCapsule"
            spacing: 6
            LText {
                visible: root.narrow && !root.tight && !root.clearsFolded
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Clear")
                font.pixelSize: 12
                color: Theme.textMuted
            }
            BarButton {
                objectName: "clearBackground"
                visible: !root.clearsFolded
                text: root.narrow ? qsTr("BG") : qsTr("Clear BG"); hint: "F1"; showHint: !root.compact
                onClicked: root.controller.clearLayer("background")
            }
            BarButton {
                objectName: "clearSlide"
                visible: !root.clearsFolded
                text: root.narrow ? qsTr("Slide") : qsTr("Clear Slide"); hint: "F2"; showHint: !root.compact
                onClicked: root.controller.clearLayer("slide")
            }
            BarButton {
                objectName: "clearProps"
                visible: !root.clearsFolded
                text: root.narrow ? qsTr("Props") : qsTr("Clear Props"); hint: "F3"; showHint: !root.compact
                onClicked: root.controller.clearLayer("props")
            }
            BarButton {
                objectName: "clearMessages"
                visible: !root.clearsFolded
                text: root.narrow ? qsTr("Msg") : qsTr("Clear Msg"); hint: "F4"; showHint: !root.compact
                onClicked: root.controller.clearLayer("messages")
            }
            BarButton {
                id: clearMenuButton
                objectName: "clearMenuButton"
                visible: root.clearsFolded
                text: qsTr("Clear") + " \u25BE"
                variant: clearMenu.visible ? "primary" : "default"
                onClicked: clearMenu.visible = !clearMenu.visible
            }
            BarButton {
                id: clearAllButton
                objectName: "clearAll"
                text: root.narrow ? qsTr("All") : qsTr("Clear All"); hint: "F5"; showHint: !root.compact; variant: "warn"
                onClicked: root.controller.clearAll()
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
            spacing: root.tight ? 6 : root.narrow ? 8 : 12
            padding: 8
            sidePadding: 14

            Repeater {
                model: [
                    { name: root.tight ? qsTr("Main", "toolbar, short") : qsTr("Main"), connected: root.controller.outputConnected },
                    { name: root.tight ? qsTr("Stage", "toolbar, short") : qsTr("Stage"), connected: root.stageConnected },
                    { name: root.tight ? qsTr("Stream", "toolbar, short") : qsTr("Stream"), connected: root.streamConnected }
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
                    }
                    LText {
                        text: output.modelData.name
                        font.pixelSize: 12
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
                        cursorShape: Qt.PointingHandCursor
                    }
                }
            }
        }
    }

    // The folded Clear buttons (see clearsFolded), under "Clear \u25BE".
    GlassPopup {
        id: clearMenu
        objectName: "clearMenu"
        visible: false
        z: 20
        x: Math.max(8, Math.min(root.width - width - 8,
                                clearMenuButton.mapToItem(root, 0, 0).x + clearMenuButton.width / 2 - width / 2))
        y: root.height + 4
        width: clearColumn.implicitWidth + 16
        height: clearColumn.implicitHeight + 16
        solidRadius: 8
        growFrom: Item.Top

        Column {
            id: clearColumn
            anchors.centerIn: parent
            spacing: 4
            Repeater {
                model: [
                    { layer: "background", name: qsTr("Clear BG"), hint: "F1" },
                    { layer: "slide", name: qsTr("Clear Slide"), hint: "F2" },
                    { layer: "props", name: qsTr("Clear Props"), hint: "F3" },
                    { layer: "messages", name: qsTr("Clear Msg"), hint: "F4" }
                ]
                delegate: LButton {
                    required property var modelData
                    objectName: "clearMenu-" + modelData.layer
                    width: Math.max(implicitWidth, clearColumn.widest)
                    text: modelData.name
                    hint: modelData.hint
                    onClicked: {
                        root.controller.clearLayer(modelData.layer)
                        clearMenu.visible = false
                    }
                }
            }
            readonly property real widest: Math.max(...[qsTr("Clear BG"), qsTr("Clear Slide"), qsTr("Clear Props"),
                                                        qsTr("Clear Msg")].map(t => metrics.advanceWidth(t)))
                                           + metrics.advanceWidth("F1") + 5 + 24
        }
    }
}
