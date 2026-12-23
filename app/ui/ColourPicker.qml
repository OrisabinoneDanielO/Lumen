import QtQuick
import QtQuick.Controls.Basic // not the native style: macOS's needs QApplication and crashed here
import QtQuick.Layouts

// Every colour, not only the few dots: 24 ready colours that read well on a
// projector, a free picker (shade square and hue strip), a #RRGGBB box, the
// last 8 colours used and the church's saved colours (kept on this PC).
// open(item, colour) shows it under item; picked(colour) gives "#RRGGBB".
Popup {
    id: picker
    property string current: "#FFFFFF"
    property real hue: 0
    property real sat: 0
    property real val: 1
    signal picked(string colour)

    readonly property var presets: [
        "#FFFFFF", "#FFF8E7", "#FFE7A3", "#FFD54F", "#F2C38B", "#F08A24",
        "#FF7043", "#E5484D", "#C62828", "#F48FB1", "#D81B60", "#AB47BC",
        "#7E57C2", "#BFD3FF", "#5B8DEF", "#1E88E5", "#0D47A1", "#4DD0E1",
        "#26A69A", "#A5D6A7", "#70AD47", "#2E7D32", "#9E9E9E", "#000000"]

    // Kept in the app's settings by C++ (ColourStore).
    QtObject {
        id: store
        property string recent: ColourStore.read("recent")
        property string saved: ColourStore.read("saved")
        onRecentChanged: ColourStore.write("recent", recent)
        onSavedChanged: ColourStore.write("saved", saved)
    }
    function list(json) { try { const l = JSON.parse(json); return Array.isArray(l) ? l : [] } catch (e) { return [] } }
    property var recent: list(store.recent)
    property var saved: list(store.saved)

    function hex(c) {
        const s = String(c).toUpperCase()
        return s.length === 9 ? "#" + s.substring(3) : s // "#AARRGGBB" from Qt
    }
    function setFrom(colour) {
        const c = Qt.color(colour)
        current = hex(c)
        if (c.hsvSaturation > 0)
            hue = Math.max(0, c.hsvHue)
        sat = c.hsvSaturation
        val = c.hsvValue
        hexField.text = current
    }
    function choose(colour) {
        const c = hex(colour)
        setFrom(c)
        const r = [c].concat(recent.filter(x => x !== c)).slice(0, 8)
        recent = r
        store.recent = JSON.stringify(r)
        picked(c)
    }
    function fromShade() { choose(Qt.hsva(hue, sat, val, 1)) }
    function save() {
        if (saved.indexOf(current) >= 0)
            return
        saved = saved.concat([current]).slice(-12)
        store.saved = JSON.stringify(saved)
    }
    function forget(colour) {
        saved = saved.filter(x => x !== colour)
        store.saved = JSON.stringify(saved)
    }
    function openUnder(item, colour) {
        // Positioned in its own parent's coordinates (it stays owned by the
        // colour row; never moved onto the overlay, which macOS tears down
        // first), but kept inside the window.
        setFrom(colour || "#FFFFFF")
        const o = Overlay.overlay
        const p = item.mapToItem(o, 0, item.height + 4)
        const ox = Math.max(8, Math.min(p.x, o.width - width - 8))
        const oy = p.y + height + 8 > o.height ? Math.max(8, p.y - item.height - height - 8) : p.y
        const local = o.mapToItem(parent, ox, oy)
        x = local.x
        y = local.y
        open()
    }

    width: 284
    padding: Theme.popoverPadding
    modal: false
    focus: true
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    // The same solid surface as a popover (Basic style: drawn here, not by the platform).
    background: Rectangle { color: Theme.window; border.color: Theme.border; radius: Theme.glassPopupRadius - 6 }

    component Dot: Rectangle {
        id: dot
        property string colour
        property string name
        signal chosen()
        objectName: name
        width: 24
        height: 24
        radius: 12
        color: colour
        border.width: picker.current === colour ? 3 : 1
        border.color: picker.current === colour ? Theme.next : Theme.border
        Accessible.role: Accessible.Button
        Accessible.name: colour
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: dot.chosen()
        }
    }

    contentItem: ColumnLayout {
        objectName: "colourPicker" // the popup's own object has no item for tests to find
        spacing: Theme.popoverGap
        PopoverHeader {
            title: qsTr("Colours").toUpperCase()
            onCloseRequested: picker.close()
        }
        Grid {
            columns: 8
            spacing: 6
            Repeater {
                model: picker.presets
                delegate: Dot {
                    required property string modelData
                    colour: modelData
                    name: "colourPreset-" + modelData.substring(1)
                    onChosen: picker.choose(modelData)
                }
            }
        }

        // The shade square (left to right: grey to full colour; top to
        // bottom: light to dark) and the hue strip under it.
        Rectangle {
            id: shade
            objectName: "colourShade"
            Layout.fillWidth: true
            Layout.preferredHeight: 110
            radius: 6
            color: Qt.hsva(picker.hue, 1, 1, 1)
            Rectangle {
                anchors.fill: parent
                radius: 6
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "#FFFFFFFF" }
                    GradientStop { position: 1; color: "#00FFFFFF" }
                }
            }
            Rectangle {
                anchors.fill: parent
                radius: 6
                gradient: Gradient {
                    GradientStop { position: 0; color: "#00000000" }
                    GradientStop { position: 1; color: "#FF000000" }
                }
            }
            Rectangle {
                x: picker.sat * shade.width - width / 2
                y: (1 - picker.val) * shade.height - height / 2
                width: 12
                height: 12
                radius: 6
                color: "transparent"
                border.color: picker.val > 0.5 ? "black" : "white"
                border.width: 2
            }
            MouseArea {
                anchors.fill: parent
                function at(m) {
                    picker.sat = Math.max(0, Math.min(1, m.x / width))
                    picker.val = Math.max(0, Math.min(1, 1 - m.y / height))
                }
                onPressed: m => at(m)
                onPositionChanged: m => at(m)
                onReleased: picker.fromShade()
            }
        }
        Rectangle {
            id: hueStrip
            objectName: "colourHue"
            Layout.fillWidth: true
            Layout.preferredHeight: 16
            radius: 8
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "#FF0000" }
                GradientStop { position: 0.17; color: "#FFFF00" }
                GradientStop { position: 0.33; color: "#00FF00" }
                GradientStop { position: 0.5; color: "#00FFFF" }
                GradientStop { position: 0.67; color: "#0000FF" }
                GradientStop { position: 0.83; color: "#FF00FF" }
                GradientStop { position: 1.0; color: "#FF0000" }
            }
            Rectangle {
                x: picker.hue * hueStrip.width - width / 2
                width: 6
                height: parent.height
                radius: 3
                color: "transparent"
                border.color: "white"
                border.width: 2
            }
            MouseArea {
                anchors.fill: parent
                function at(m) {
                    picker.hue = Math.max(0, Math.min(0.999, m.x / width))
                    if (picker.sat === 0)
                        picker.sat = 1
                    if (picker.val === 0)
                        picker.val = 1
                }
                onPressed: m => at(m)
                onPositionChanged: m => at(m)
                onReleased: picker.fromShade()
            }
        }

        RowLayout {
            spacing: Theme.space2
            Rectangle {
                width: 24
                height: 24
                radius: 6
                color: Qt.hsva(picker.hue, picker.sat, picker.val, 1)
                border.color: Theme.border
            }
            TextField {
                id: hexField
                objectName: "colourHex"
                Layout.fillWidth: true
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                color: Theme.text
                placeholderText: "#RRGGBB"
                placeholderTextColor: Theme.textPlaceholder
                selectionColor: Theme.next
                selectedTextColor: Theme.textOnNext
                leftPadding: 10
                rightPadding: 10
                implicitHeight: Theme.controlSmall
                background: Rectangle {
                    radius: Theme.controlRadius
                    color: Theme.sunken
                    border.color: hexField.activeFocus ? Theme.next : Theme.border
                }
                validator: RegularExpressionValidator { regularExpression: /#?[0-9A-Fa-f]{0,6}/ }
                onAccepted: {
                    const t = text.startsWith("#") ? text : "#" + text
                    if (/^#[0-9A-Fa-f]{6}$/.test(t))
                        picker.choose(t)
                }
            }
            LButton {
                size: "small"
                objectName: "colourSave"
                text: qsTr("Save")
                onClicked: picker.save()
            }
        }

        LText { visible: picker.recent.length > 0; text: qsTr("Recent"); font.pixelSize: Theme.fontCaption; color: Theme.textMuted }
        Flow {
            visible: picker.recent.length > 0
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            spacing: 6
            Repeater {
                model: picker.recent
                delegate: Dot {
                    required property string modelData
                    colour: modelData
                    name: "colourRecent-" + modelData.substring(1)
                    onChosen: picker.choose(modelData)
                }
            }
        }
        LText {
            text: picker.saved.length > 0 ? qsTr("Saved (right-click to remove)") : qsTr("Saved: none yet")
            font.pixelSize: Theme.fontCaption
            color: Theme.textMuted
        }
        Flow {
            visible: picker.saved.length > 0
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            spacing: 6
            Repeater {
                model: picker.saved
                delegate: Dot {
                    id: savedDot
                    required property string modelData
                    colour: modelData
                    name: "colourSaved-" + modelData.substring(1)
                    onChosen: picker.choose(modelData)
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.RightButton
                        onClicked: picker.forget(savedDot.modelData)
                    }
                }
            }
        }
    }
}
