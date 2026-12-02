pragma Singleton
import QtQuick

// The operator UI's motion (docs/plans/appearance-liquid-glass.md, "Motion
// and detail", after Emil Kowalski): short and ease-out, transform and
// opacity only, never slow or bouncy.
//
//  - buttons press to 97% (LButton), hover states fade (150 ms);
//  - popovers and menus grow from the control that opened them (scale
//    0.96 to 1 with a fade, 200 ms; GlassPopup);
//  - nothing animates for frequent or keyboard actions: going live, Next,
//    Previous and item changes are instant (tst_send_live_latency);
//  - nothing animates while a window opens (windowOpened());
//  - "reduce motion" (the computer's setting or Plan ▾ → Appearance) turns
//    every animation off: all durations are 0.
QtObject {
    id: motion

    // The windows set this from app::Appearance (reduce motion).
    property bool reduce: false
    // True for a moment after a window opens.
    property bool opening: false
    readonly property bool enabled: !reduce && !opening

    readonly property int fast: enabled ? 150 : 0    // hover, press
    readonly property int normal: enabled ? 200 : 0  // popovers and menus
    readonly property int slow: enabled ? 250 : 0
    // cubic-bezier(0.23, 1, 0.32, 1) as Qt's Easing.Bezier wants it.
    readonly property var curve: [0.23, 1, 0.32, 1, 1, 1]
    readonly property real pressScale: 0.97
    readonly property real popoverFrom: 0.96

    // A window has just opened: no motion until it has settled.
    function windowOpened() {
        opening = true
        settle.restart()
    }
    property Timer settle: Timer {
        interval: 400
        onTriggered: motion.opening = false
    }
}
