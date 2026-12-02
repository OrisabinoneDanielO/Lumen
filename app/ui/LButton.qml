import QtQuick

// Button styled as in the mockups: default, primary, ghost and danger variants.
Rectangle {
    id: root

    property string text
    property string hint            // keyboard shortcut shown after the label, e.g. "F1"
    property bool showHint: true    // false: only named (screen readers), not shown
    property string variant: "default" // default | warn | black | primary | ghost
    property int fontSize: 12
    // Words on the button; a button given another fill sets its own.
    property color labelColor: variant === "primary" ? Theme.textOnLive
                             : variant === "warn" ? Theme.warnText
                             : variant === "black" ? Theme.textOnBlackButton : Theme.text
    // In a glass capsule (Capsule.qml): with glass the plain button's own
    // fill and border go and it becomes a pill on the capsule; primary, warn
    // and black keep their fills. Without glass, nothing changes.
    property bool capsule: false
    readonly property bool inCapsule: capsule && Theme.glass
    // The corner size (a pill in a glass capsule).
    property real solidRadius: 8
    // Presses to 97% (Motion). Off for Previous/Next: going live never
    // animates.
    property bool pressMotion: true
    signal clicked

    implicitWidth: labelText.implicitWidth + (hintText.visible ? hintText.implicitWidth + label.spacing : 0) + 24
    implicitHeight: 36
    radius: inCapsule ? height / 2 : solidRadius
    color: {
        switch (variant) {
        case "warn": return Theme.warnBackground;
        case "black": return Theme.blackButton;
        case "primary": return Theme.live;
        case "ghost": return "transparent";
        default: return root.inCapsule ? "transparent" : Theme.raised;
        }
    }
    border.width: variant === "primary" || inCapsule ? 0 : 1
    border.color: variant === "warn" ? Theme.warnBorder : Theme.border

    Accessible.role: Accessible.Button
    Accessible.name: hint !== "" ? text + " (" + hint + ")" : text
    Accessible.onPressAction: root.clicked()

    // The keyboard: Tab reaches it, Enter or Return presses it. Space is
    // left alone (it reaches the window: Space always means Next slide).
    activeFocusOnTab: true
    Keys.onReturnPressed: event => { root.clicked(); event.accepted = true }
    Keys.onEnterPressed: event => { root.clicked(); event.accepted = true }

    Row {
        id: label
        anchors.centerIn: parent
        spacing: 5

        // Squeezed by its layout (a longer translation): the words shrink a
        // little to fit rather than run out of the button.
        LText {
            id: labelText
            width: Math.min(implicitWidth, Math.max(0, root.width - 24 - (hintText.visible ? hintText.implicitWidth + label.spacing : 0)))
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: Math.max(8, root.fontSize - 3)
            text: root.text
            font.pixelSize: root.fontSize
            font.weight: root.variant === "primary" ? Font.Bold
                       : root.variant === "warn" ? Font.DemiBold : Font.Normal
            color: root.labelColor
        }
        LText {
            id: hintText
            visible: root.hint !== "" && root.showHint
            text: root.hint
            font.pixelSize: root.fontSize
            color: root.variant === "warn" ? Theme.warnHint
                 : root.variant === "black" ? Theme.hintOnBlackButton : Theme.textMuted
        }
    }

    // Feedback: lighter while pointed at, darker while pressed, faded when
    // it cannot be used, so every click visibly lands. The veil fades in and
    // out (Motion.fast); the button presses to 97%.
    opacity: enabled ? 1 : 0.45
    Rectangle {
        objectName: "buttonVeil"
        anchors.fill: parent
        radius: root.radius
        color: buttonArea.pressed ? Theme.pressVeil : Theme.hoverVeil
        opacity: buttonArea.pressed || buttonArea.containsMouse ? 1 : 0
        Behavior on opacity {
            NumberAnimation { duration: Motion.fast; easing.type: Easing.Bezier; easing.bezierCurve: Motion.curve }
        }
    }
    scale: buttonArea.pressed && root.pressMotion && Motion.enabled ? Motion.pressScale : 1
    Behavior on scale {
        enabled: root.pressMotion
        NumberAnimation { duration: Motion.fast; easing.type: Easing.Bezier; easing.bezierCurve: Motion.curve }
    }

    // Keyboard focus: a 2 px ring on the button's edge (inside it, so a
    // scrolling list's edge never cuts it off) with a thin line of the
    // window's colour inside, so it shows on any fill, in both modes and on
    // glass.
    Rectangle {
        objectName: "focusRing"
        visible: root.activeFocus
        anchors.fill: parent
        radius: root.radius
        color: "transparent"
        border.width: Theme.focusRingWidth
        border.color: Theme.focusRing
        Rectangle {
            anchors.fill: parent
            anchors.margins: Theme.focusRingWidth
            radius: Math.max(0, parent.radius - Theme.focusRingWidth)
            color: "transparent"
            border.width: 1
            border.color: Theme.window
        }
    }

    MouseArea {
        id: buttonArea
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
