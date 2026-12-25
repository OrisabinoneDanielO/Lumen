import QtQuick
import QtQuick.Controls.Basic

// A thin bar that shows there is more below: there whenever the list is
// longer than its room, in the theme's colours.
ScrollBar {
    id: bar
    policy: size < 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
    implicitWidth: 6
    padding: 0
    contentItem: Rectangle {
        implicitWidth: 6
        radius: 3
        color: Theme.textMuted
        opacity: bar.pressed || bar.hovered ? 0.8 : 0.45
    }
    background: null
}
