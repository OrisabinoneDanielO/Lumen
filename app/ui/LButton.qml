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
    signal clicked

    implicitWidth: labelText.implicitWidth + (hintText.visible ? hintText.implicitWidth + label.spacing : 0) + 24
    implicitHeight: 36
    radius: 8
    color: {
        switch (variant) {
        case "warn": return Theme.warnBackground;
        case "black": return Theme.blackButton;
        case "primary": return Theme.live;
        case "ghost": return "transparent";
        default: return Theme.raised;
        }
    }
    border.width: variant === "primary" ? 0 : 1
    border.color: variant === "warn" ? Theme.warnBorder : Theme.border

    Accessible.role: Accessible.Button
    Accessible.name: hint !== "" ? text + " (" + hint + ")" : text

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
    // it cannot be used, so every click visibly lands.
    opacity: enabled ? 1 : 0.45
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: buttonArea.pressed ? Theme.pressVeil : buttonArea.containsMouse ? Theme.hoverVeil : "transparent"
    }

    MouseArea {
        id: buttonArea
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: root.clicked()
    }
}
