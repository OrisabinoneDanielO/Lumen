import QtQuick
import QtQuick.Layouts

// Messages (batch 12, basic): a line of text in the banner at the top of the
// output ("Parent of child 42, please come to the nursery"), shown over the
// slides without touching them. Recent messages can be shown again with a
// click. Templates with fields (batch 14): pick one, fill in its fields and
// show it; any message can scroll as a ticker instead.
//
// How it looks (top or bottom, size, text and banner colours, how
// see-through the banner is, still or scrolling and how fast) is chosen
// under Look and kept for next time (OperatorController.messageOptions);
// a message on the screen takes a new look when it is shown again.
GlassPopup {
    id: root
    ContextMenu {
        id: rowMenu
        objectName: "messageMenu"
    }


    required property QtObject controller
    property QtObject templates: null
    signal closeRequested()
    growFrom: Item.TopRight

    readonly property var options: controller.messageOptions
    readonly property bool ticker: options.ticker === true
    property int templateRow: -1
    property var fieldValues: ({})
    readonly property var templateFields: templates && templateRow >= 0 ? templates.fields(templateRow) : []
    // The Look choices, opened from the Look button.
    property bool styling: false

    function focusInput() { input.focusInput() }

    width: Theme.popoverNarrow
    height: Math.min(column.implicitHeight + 24, roomBelow)

    component Small: LButton {
        size: "small"
    }
    // A label at the start of a Look row.
    component RowLabel: LText {
        Layout.preferredWidth: 72
        font.pixelSize: Theme.fontCaption
        color: Theme.textMuted
        elide: Text.ElideRight
    }

    Flickable {
        id: flick
        anchors.fill: parent
        anchors.margins: Theme.popoverPadding
        contentWidth: width
        contentHeight: column.implicitHeight
        clip: true
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

    ColumnLayout {
        id: column
        width: flick.width
        spacing: 8

        PopoverHeader {
            title: qsTr("MESSAGE")
            onCloseRequested: root.closeRequested()
        }
        LText {
            Layout.fillWidth: true
            visible: root.controller.messageShown !== ""
            text: qsTr("On screen: %1").arg(root.controller.messageShown)
            font.pixelSize: Theme.fontCaption
            color: Theme.liveText
        }
        // Templates with fields.
        Flow {
            Layout.fillWidth: true
            visible: root.templates !== null
            spacing: 6
            Repeater {
                model: root.templates ? root.templates.templates : null
                delegate: LButton {
                    size: "small"
                    required property int index
                    required property string name
                    objectName: "messageTemplate-" + index
                    text: name
                    variant: root.templateRow === index ? "primary" : "default"
                    onClicked: {
                        root.fieldValues = ({})
                        root.templateRow = root.templateRow === index ? -1 : index
                    }
                }
            }
        }
        LText {
            Layout.fillWidth: true
            visible: root.templateRow >= 0
            text: root.templateRow >= 0 ? root.templates.templates.get(root.templateRow).text : ""
            wrapMode: Text.WordWrap
            font.pixelSize: Theme.fontCaption
            color: Theme.textMuted
        }
        Repeater {
            model: root.templateFields
            delegate: SearchField {
                required property string modelData
                required property int index
                objectName: "messageField-" + index
                inputName: "messageFieldText-" + index
                Layout.fillWidth: true
                placeholder: modelData
                onTextChanged: {
                    const values = root.fieldValues
                    values[modelData] = text
                    root.fieldValues = values
                }
                onAccepted: showButton.clicked()
            }
        }
        SearchField {
            id: input
            objectName: "messageInput"
            inputName: "messageText"
            Layout.fillWidth: true
            placeholder: qsTr("Message to show over the slides")
            visible: root.templateRow < 0
            onAccepted: showButton.clicked()
            onEscaped: root.closeRequested()
        }
        // Where it shows, always in view (kept for next time).
        RowLayout {
            spacing: 4
            RowLabel { text: qsTr("Where") }
            Repeater {
                model: [{ value: "top", label: qsTr("Top") }, { value: "bottom", label: qsTr("Bottom") }]
                delegate: Small {
                    required property var modelData
                    objectName: "messagePlace-" + modelData.value
                    text: modelData.label
                    variant: root.options.place === modelData.value ? "primary" : "default"
                    onClicked: root.controller.setMessageOption("place", modelData.value)
                }
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            // Still or scrolling (a ticker); kept for next time.
            LButton {
                objectName: "messageStill"
                text: qsTr("Still")
                variant: !root.ticker ? "primary" : "default"
                onClicked: root.controller.setMessageOption("ticker", false)
            }
            LButton {
                objectName: "messageTicker"
                text: qsTr("Scroll")
                variant: root.ticker ? "primary" : "default"
                onClicked: root.controller.setMessageOption("ticker", true)
            }
            LButton {
                objectName: "messageLook"
                // Narrower (its words a little smaller) when a translation
                // would push Show past the popover's side.
                Layout.fillWidth: true
                Layout.minimumWidth: 70
                Layout.maximumWidth: implicitWidth
                text: qsTr("Colours & size…")
                variant: root.styling ? "primary" : "default"
                onClicked: root.styling = !root.styling
            }
            Item { Layout.fillWidth: true }
            LButton {
                objectName: "messageHide"
                text: qsTr("Hide")
                onClicked: root.controller.hideMessage()
            }
            LButton {
                id: showButton
                objectName: "messageShow"
                text: qsTr("Show")
                variant: "primary"
                onClicked: {
                    if (root.templateRow >= 0)
                        root.templates.show(root.templateRow, root.fieldValues, root.ticker)
                    else if (root.controller.showMessage(input.text, root.ticker))
                        input.text = ""
                }
            }
        }
        // How fast a scrolling message moves (kept for next time).
        RowLayout {
            spacing: 4
            enabled: root.ticker
            opacity: enabled ? 1 : 0.5
            RowLabel { text: qsTr("Scroll speed") }
            Repeater {
                model: [{ value: "slow", label: qsTr("Slow") }, { value: "normal", label: qsTr("Normal") },
                        { value: "fast", label: qsTr("Fast") }]
                delegate: Small {
                    required property var modelData
                    objectName: "messageSpeed-" + modelData.value
                    text: modelData.label
                    variant: root.options.speed === modelData.value ? "primary" : "default"
                    onClicked: root.controller.setMessageOption("speed", modelData.value)
                }
            }
        }
        // How messages look: kept for next time.
        ColumnLayout {
            objectName: "messageLookOptions"
            Layout.fillWidth: true
            visible: root.styling
            spacing: 6
            RowLayout {
                spacing: 4
                RowLabel { text: qsTr("Size") }
                Repeater {
                    model: [{ value: "s", label: qsTr("S") }, { value: "m", label: qsTr("M") }, { value: "l", label: qsTr("L") }]
                    delegate: Small {
                        required property var modelData
                        objectName: "messageSize-" + modelData.value
                        text: modelData.label
                        variant: root.options.size === modelData.value ? "primary" : "default"
                        onClicked: root.controller.setMessageOption("size", modelData.value)
                    }
                }
            }
            Repeater {
                model: [{ key: "textColour", label: qsTr("Text") }, { key: "boxColour", label: qsTr("Background") }]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 8
                    RowLabel { text: modelData.label }
                    ColourSwatches {
                        name: "messageColour-" + modelData.key
                        current: root.options[modelData.key] || ""
                        onPicked: colour => root.controller.setMessageOption(modelData.key, colour)
                    }
                    Small {
                        objectName: "messageColourReset-" + modelData.key
                        visible: (root.options[modelData.key] || "") !== ""
                        text: qsTr("Default")
                        variant: "ghost"
                        onClicked: root.controller.setMessageOption(modelData.key, "")
                    }
                }
            }
            // How solid the banner is: see-through over a picture or video.
            RowLayout {
                spacing: 4
                RowLabel { text: qsTr("See-through") }
                Repeater {
                    model: [100, 75, 50, 25, 0]
                    delegate: Small {
                        required property int modelData
                        objectName: "messageBoxOpacity-" + modelData
                        text: modelData === 100 ? qsTr("Solid") : modelData === 0 ? qsTr("None") : modelData + "%"
                        variant: root.options.boxOpacity === modelData ? "primary" : "default"
                        onClicked: root.controller.setMessageOption("boxOpacity", String(modelData))
                    }
                }
            }
        }
        // Why Show did nothing (a template field left empty).
        LText {
            objectName: "messageProblem"
            Layout.fillWidth: true
            visible: root.templateRow >= 0 && root.templates !== null && root.templates.message !== ""
            text: root.templates ? root.templates.message : ""
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            color: Theme.warnText
            font.pixelSize: Theme.fontCaption
        }
        // The alert queue: urgent lines that wait their turn and show one at
        // a time over everything, each a few times.
        SectionLabel { text: qsTr("ALERT QUEUE") }
        LText {
            Layout.fillWidth: true
            text: qsTr("Type above, then add to the queue. Each alert shows in turn over the slides and video, a few times, then the next.")
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            font.pixelSize: Theme.fontCaption
            color: Theme.textMuted
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 4
            Small {
                objectName: "alertAdd"
                text: qsTr("Add to queue")
                variant: "primary"
                enabled: root.templateRow < 0
                onClicked: {
                    if (root.controller.addAlert(input.text))
                        input.text = ""
                }
            }
            Small {
                objectName: "alertClear"
                visible: root.controller.alertQueue.length > 0
                text: qsTr("Clear queue")
                onClicked: root.controller.clearAlerts()
            }
        }
        RowLayout {
            spacing: 4
            RowLabel { text: qsTr("Repeat") }
            Repeater {
                model: [1, 2, 3, 5]
                delegate: Small {
                    required property int modelData
                    objectName: "alertRepeat-" + modelData
                    text: qsTr("%1×").arg(modelData)
                    variant: root.controller.alertRepeat === modelData ? "primary" : "default"
                    onClicked: root.controller.alertRepeat = modelData
                }
            }
        }
        RowLayout {
            spacing: 4
            RowLabel { text: qsTr("Show for") }
            Repeater {
                model: [5, 8, 12, 20]
                delegate: Small {
                    required property int modelData
                    objectName: "alertSeconds-" + modelData
                    text: qsTr("%1 s").arg(modelData)
                    variant: root.controller.alertSeconds === modelData ? "primary" : "default"
                    onClicked: root.controller.alertSeconds = modelData
                }
            }
        }
        Repeater {
            model: root.controller.alertQueue
            delegate: Item {
                id: alertRow
                required property string modelData
                required property int index
                Layout.fillWidth: true
                implicitHeight: rowLayout.implicitHeight
                RowLayout {
                    id: rowLayout
                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: 4
                    LText {
                        objectName: "alertItem-" + alertRow.index
                        Layout.fillWidth: true
                        text: alertRow.index === 0 && root.controller.alertOnScreen
                              ? qsTr("On screen (%1 of %2): %3").arg(root.controller.alertShownTimes).arg(root.controller.alertRepeat).arg(alertRow.modelData)
                              : alertRow.modelData
                        font.pixelSize: Theme.fontCaption
                        color: alertRow.index === 0 && root.controller.alertOnScreen ? Theme.liveText : Theme.text
                    }
                    LButton {
                        size: "small"
                        objectName: "alertRemove-" + alertRow.index
                        text: "✕"
                        variant: "ghost"
                        onClicked: root.controller.removeAlert(alertRow.index)
                        tip: qsTr("Remove")
                    }
                }
                ContextArea {
                    onRequested: (x, y, keyboard) => rowMenu.popup(alertRow, x, y, keyboard, [
                        { name: "alertMenuRemove", text: qsTr("Remove"), danger: true,
                          run: () => root.controller.removeAlert(alertRow.index) }
                    ])
                }
            }
        }
        SectionLabel {
            visible: root.controller.recentMessages.length > 0
            text: qsTr("RECENT")
        }
        Repeater {
            model: root.controller.recentMessages
            delegate: Rectangle {
                id: recent
                required property string modelData
                required property int index
                objectName: "recentMessage-" + index
                Layout.fillWidth: true
                implicitHeight: 30
                radius: 6
                color: recentMouse.containsMouse ? Theme.raised : "transparent"
                LText {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    verticalAlignment: Text.AlignVCenter
                    text: recent.modelData
                    font.pixelSize: Theme.fontCaption
                }
                MouseArea {
                    id: recentMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: root.controller.showMessage(recent.modelData, root.ticker)
                }
                ContextArea {
                    onRequested: (x, y, keyboard) => rowMenu.popup(recent, x, y, keyboard, [
                        { name: "recentMenuShow", text: qsTr("Show"),
                          run: () => root.controller.showMessage(recent.modelData, root.ticker) }
                    ])
                }
            }
        }
    }
    }
}
