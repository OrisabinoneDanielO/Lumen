import QtQuick
import QtQuick.Window

// The one menu of Lumen's lists and grids (right-click, the Menu key,
// Shift+F10, and the library's "+" and "⋯"). It opens at the pointer, stays
// inside the window, and closes on Escape or a click outside; the arrows,
// Home, End and Tab move between its entries, Enter picks one.
//
// Either give popup() a list of entries ({ name, text, run, enabled, visible,
// danger, confirm, detail }), or declare ContextMenuEntry items inside it.
//
// It is drawn over the whole window it was asked from (also the Scripture
// window), so nothing cuts it off.
GlassPopup {
    id: root

    default property alias content: column.data
    property var entries: []
    property real atX: 0
    property real atY: 0
    // Opened from a button: above it, right edges together.
    property bool above: false
    property Item owner: null // where it was declared
    property Item returnFocus: null

    function popup(item, x, y, keyboard, list) {
        const w = item.Window.window
        if (!w)
            return
        if (!owner)
            owner = parent
        visible = false
        entries = list === undefined ? [] : list
        returnFocus = w.activeFocusItem
        parent = w.contentItem
        const at = item.mapToItem(parent, x, y)
        above = false
        atX = at.x
        atY = at.y
        visible = true
        keys.forceActiveFocus()
        if (keyboard)
            step(1)
    }
    // Above a button (the library's "+" and "⋯"); again closes it.
    function popupAbove(button) {
        if (visible) {
            close()
            return
        }
        popup(button, button.width, 0, false)
        above = true
    }
    function close() {
        visible = false
    }

    // The entries (and buttons) the keyboard can stop on, top to bottom.
    function stops(item, found) {
        for (let i = 0; i < item.children.length; ++i) {
            const child = item.children[i]
            if (!child.visible || !child.enabled)
                continue
            if (child.activeFocusOnTab)
                found.push(child)
            else
                stops(child, found)
        }
        return found
    }
    function step(by) {
        const list = stops(column, [])
        if (list.length === 0)
            return
        const at = list.findIndex(i => i.activeFocus)
        const to = at < 0 ? (by > 0 ? 0 : list.length - 1) : (at + by + list.length) % list.length
        list[to].forceActiveFocus(Qt.TabFocusReason)
    }

    objectName: "contextMenu"
    visible: false
    z: 2000 // over the popovers and their click-outside rule
    width: 230
    height: column.implicitHeight + 12
    solidRadius: 8
    growFrom: above ? Item.BottomRight : Item.TopLeft
    x: parent ? Math.max(4, Math.min(parent.width - width - 4, above ? atX - width : atX)) : 0
    y: {
        if (!parent)
            return 0
        // Below the pointer, or above it when there is no room below.
        const wanted = above ? atY - height - 4 : atY + height > parent.height - 4 ? atY - height : atY
        return Math.max(4, Math.min(parent.height - height - 4, wanted))
    }

    onVisibleChanged: {
        if (visible)
            return
        const w = root.Window.window
        const focused = w ? w.activeFocusItem : null
        let ours = !focused || focused === w.contentItem
        for (let i = focused; i && !ours; i = i.parent)
            ours = i === root
        if (ours && returnFocus && returnFocus.visible)
            returnFocus.forceActiveFocus()
        else if (ours && w && typeof w.focusShow === "function")
            w.focusShow()
        returnFocus = null
    }
    // The popover or panel it belongs to closed: so does the menu.
    Connections {
        target: root.owner
        function onVisibleChanged() { if (!root.owner.visible) root.close() }
    }

    // A click outside closes it and does nothing else, except a right-click
    // (it opens the menu of what was clicked) and the toolbar (Clear, Logo
    // and Black always act at once). Beside the menu, not inside it, just
    // under it.
    property Item dismissArea: MouseArea {
        objectName: "contextMenuDismiss"
        parent: root.visible ? root.parent : null
        z: root.z - 1
        width: parent ? parent.width : 0
        height: parent ? parent.height : 0
        acceptedButtons: Qt.AllButtons
        onPressed: mouse => {
            const w = root.Window.window
            const bar = w && w.alwaysClickable ? w.alwaysClickable : null
            const at = bar ? mapToItem(bar, mouse.x, mouse.y) : null
            const onBar = at !== null && at.x >= 0 && at.y >= 0 && at.x < bar.width && at.y < bar.height
            root.close()
            if (onBar || mouse.button === Qt.RightButton)
                mouse.accepted = false
        }
        onWheel: wheel => { root.close(); wheel.accepted = false }
    }
    MouseArea { // a click on the menu's own edge does nothing
        anchors.fill: parent
        z: -3
        acceptedButtons: Qt.AllButtons
    }

    Item {
        id: keys
        anchors.fill: parent
        anchors.margins: 6
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Escape)
                root.close()
            else if (event.key === Qt.Key_Down || event.key === Qt.Key_Tab)
                root.step(1)
            else if (event.key === Qt.Key_Up || event.key === Qt.Key_Backtab)
                root.step(-1)
            else if (event.key === Qt.Key_Home || event.key === Qt.Key_End) {
                const list = root.stops(column, [])
                if (list.length > 0)
                    list[event.key === Qt.Key_Home ? 0 : list.length - 1].forceActiveFocus(Qt.TabFocusReason)
            } else {
                return
            }
            event.accepted = true
        }

        Column {
            id: column
            width: parent.width
            spacing: 2
            Repeater {
                model: root.entries
                delegate: ContextMenuEntry {
                    required property var modelData
                    objectName: modelData.name
                    text: modelData.text
                    detail: modelData.detail ?? ""
                    danger: modelData.danger ?? false
                    confirm: modelData.confirm ?? false
                    enabled: modelData.enabled ?? true
                    visible: modelData.visible ?? true
                    // Closed first: what it does may take the keyboard.
                    onTriggered: {
                        const run = modelData.run
                        root.close()
                        run()
                    }
                }
            }
        }
    }
}
