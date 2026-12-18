import QtQuick
import QtQuick.Layouts

// The Layout popover (toolbar): show or hide the panels, the built-in
// layouts (Standard, Live focus, Compact), the operator's own saved layouts,
// "Save layout as…" and "Reset layout". `host` is the main window, which owns
// the panels (showPlan, setPanel, applyPreset, ...).
GlassPopup {
    id: root

    required property var host
    signal closeRequested()

    width: Math.min(300, host.width - 24)
    height: Math.min(column.implicitHeight + 16, roomBelow)
    solidRadius: 8
    growFrom: Item.TopLeft
    clip: true

    component Row30: Rectangle {
        id: entry
        property string text
        property bool checked: false
        property bool tick: false // draws a check mark column
        signal triggered()
        width: parent ? parent.width : 0
        height: Math.max(30, label.implicitHeight + 10)
        radius: 6
        color: mouse.containsMouse ? Theme.raised : "transparent"
        Accessible.role: tick ? Accessible.CheckBox : Accessible.MenuItem
        Accessible.name: text
        Accessible.checked: checked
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
            id: label
            anchors.left: parent.left
            anchors.leftMargin: 10
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            text: (entry.tick ? (entry.checked ? "✓ " : "  ") : "") + entry.text
            font.pixelSize: 12
            font.weight: entry.checked && !entry.tick ? Font.DemiBold : Font.Normal
        }
        MouseArea {
            id: mouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: entry.triggered()
        }
    }

    function saveNow() {
        if (root.host.saveLayoutAs(nameField.text)) {
            nameField.text = ""
            nameField.leave()
        }
    }

    Flickable {
        anchors.fill: parent
        anchors.margins: 8
        contentHeight: column.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Column {
            id: column
            width: parent.width
            spacing: 2

            SectionLabel {
                text: qsTr("PANELS")
                leftPadding: 10
                bottomPadding: 2
            }
            Repeater {
                model: [{ name: "plan", label: qsTr("Service plan") },
                        { name: "preview", label: qsTr("Preview and Live") },
                        { name: "library", label: qsTr("Library") },
                        { name: "mini", label: qsTr("Small live tile") },
                        { name: "libpreview", label: qsTr("Library preview") }]
                delegate: Row30 {
                    required property var modelData
                    objectName: "layoutPanel-" + modelData.name
                    tick: true
                    text: modelData.label
                    checked: modelData.name === "plan" ? root.host.showPlan
                           : modelData.name === "preview" ? root.host.showPreview
                           : modelData.name === "library" ? root.host.showLibrary
                           : modelData.name === "libpreview" ? root.host.libPreviewVisible
                           : root.host.miniVisible
                    onTriggered: root.host.setPanel(modelData.name, !checked)
                }
            }
            LText {
                width: parent.width
                leftPadding: 10
                rightPadding: 10
                text: qsTr("The slides always stay. Hiding Preview and Live shows the small live tile.")
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: 11
                color: Theme.textMuted
            }

            Item { width: 1; height: 6 }
            SectionLabel {
                text: qsTr("LAYOUTS")
                leftPadding: 10
                bottomPadding: 2
            }
            Repeater {
                model: root.host.layoutPresets
                delegate: Row30 {
                    required property var modelData
                    objectName: "layout-" + modelData.id
                    text: modelData.name
                    checked: root.host.layoutMatches(modelData)
                    tick: true
                    onTriggered: root.host.applyPreset(modelData.id)
                }
            }
            Repeater {
                model: root.host.savedLayoutNames
                delegate: Item {
                    id: saved
                    required property string modelData
                    required property int index
                    width: column.width
                    height: 30
                    Row30 {
                        objectName: "layoutSaved-" + saved.index
                        anchors.left: parent.left
                        anchors.right: removeButton.left
                        anchors.rightMargin: 4
                        text: saved.modelData
                        tick: true
                        checked: root.host.layoutMatches(root.host.appearance.savedLayout(saved.modelData))
                        onTriggered: root.host.applySaved(saved.modelData)
                    }
                    RemoveButton {
                        id: removeButton
                        objectName: "layoutRemove-" + saved.index
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        implicitWidth: 64
                        onConfirmed: root.host.deleteSavedLayout(saved.modelData)
                    }
                }
            }

            Item { width: 1; height: 6 }
            RowLayout {
                width: parent.width
                spacing: 6
                SearchField {
                    id: nameField
                    objectName: "layoutName"
                    inputName: "layoutNameText"
                    Layout.fillWidth: true
                    Layout.minimumWidth: 60
                    placeholder: qsTr("Layout name")
                    onAccepted: root.saveNow()
                    onEscaped: root.closeRequested()
                }
                LButton {
                    objectName: "layoutSave"
                    text: qsTr("Save layout as…")
                    implicitHeight: 32
                    radius: 6
                    fontSize: 12
                    variant: "primary"
                    enabled: nameField.text.trim() !== ""
                    opacity: enabled ? 1 : 0.5
                    onClicked: root.saveNow()
                }
            }
            Item { width: 1; height: 4 }
            Row30 {
                objectName: "layoutReset"
                text: qsTr("Reset layout")
                onTriggered: root.host.resetLayout()
            }
            // The plan's menu (Language, Screens, Remote, Updates…) lives on
            // the plan: with the plan hidden, this brings it back and opens it.
            Row30 {
                objectName: "layoutPlanMenu"
                visible: !root.host.showPlan
                text: qsTr("Plan menu (language, screens, remote…)")
                onTriggered: root.host.openPlanMenu()
            }
        }
    }
}
