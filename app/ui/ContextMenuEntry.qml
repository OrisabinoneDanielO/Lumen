import QtQuick

// One line of a context menu (also of the Plan menu). With confirm, a
// destructive action takes two clicks, as RemoveButton does: the first only
// asks "Sure?".
Rectangle {
    id: entry

    property string text
    property string detail
    property bool danger: false
    property bool confirm: false
    property bool armed: false
    signal triggered()

    // A click, Enter or a screen reader: arms a destructive entry first.
    function activate() {
        if (!enabled)
            return
        if (confirm && !armed) {
            armed = true
            return
        }
        armed = false
        triggered()
    }

    width: parent ? parent.width : 0
    // A name too long for a narrow menu wraps onto a second line.
    height: Math.max(30, entryLabel.implicitHeight + 10)
    radius: 6
    color: armed ? Theme.warnBackground : entryMouse.containsMouse && enabled ? Theme.raised : "transparent"
    opacity: enabled ? 1 : 0.45 // e.g. Rename with no plan open
    Accessible.role: Accessible.MenuItem
    Accessible.name: armed ? qsTr("Click again to remove") : text
    Accessible.onPressAction: entry.activate()
    activeFocusOnTab: visible
    onVisibleChanged: if (!visible) armed = false
    Keys.onReturnPressed: entry.activate()
    Keys.onEnterPressed: entry.activate()

    Timer {
        running: entry.armed
        interval: 3000
        onTriggered: entry.armed = false
    }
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
        id: entryLabel
        anchors.left: parent.left
        anchors.leftMargin: 10
        anchors.right: entryDetail.left
        anchors.verticalCenter: parent.verticalCenter
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        text: entry.armed ? qsTr("Sure?") : entry.text
        font.pixelSize: 12
        color: entry.armed ? Theme.warnText : entry.danger ? Theme.liveText : Theme.text
    }
    LText {
        id: entryDetail
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        text: entry.detail
        font.pixelSize: 11
        color: Theme.textMuted
    }
    MouseArea {
        id: entryMouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: entry.enabled
        cursorShape: Qt.PointingHandCursor
        onClicked: entry.activate()
    }
}
