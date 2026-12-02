import QtQuick
import QtQuick.Effects

// What the glass look shows behind a window's panels (Plan ▾ → Appearance →
// Glass; docs/plans/appearance-liquid-glass.md, Phase 3): a warm-neutral
// gradient with three soft glows. Static and plain: never a slide, a video or
// anything that moves.
//
// Loaded by its window only while glass is on (Main.qml, ScripturePanel.qml),
// by URL, so that a Qt without QtQuick.Effects only loses the glass.
//
// Cost: the glows are drawn at a quarter of the window's size, blurred once
// into two cached textures (the backdrop's and the panels' blurrier, more
// colourful one) and stretched. They are made again only when the window's
// size has settled after a resize (250 ms without change) or the mode
// changes; never every frame. GlassPanel samples `blurred`.
Item {
    id: root
    objectName: "glassBackdrop"

    // The panels' texture (a ShaderEffectSource, one per window).
    readonly property alias blurred: glassCache
    // How many times the glows have been blurred (tests: once per settle).
    property int blurPasses: 0
    readonly property real scale: 0.25
    // The size the glows were last drawn at (a window's size settles just
    // after it opens too: that is the first pass).
    property size settled: Qt.size(1, 1)
    Component.onCompleted: settle.restart()

    function remake() {
        settled = Qt.size(Math.max(1, width), Math.max(1, height))
        backdropCache.scheduleUpdate()
        glassCache.scheduleUpdate()
        ++blurPasses
    }
    Timer {
        id: settle
        interval: 250
        onTriggered: root.remake()
    }
    onWidthChanged: settle.restart()
    onHeightChanged: settle.restart()
    Connections {
        target: Theme
        function onDarkChanged() { root.remake() }
    }

    // The base: a gradient, drawn at the window's size (cheap, no blur).
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: Theme.backdropTop }
            GradientStop { position: 1; color: Theme.backdropBottom }
        }
    }

    // A glow: a few circles, each a little smaller, before the blur.
    component Glow: Item {
        id: glow
        property color colour
        property real cx
        property real cy
        property real size
        x: cx * parent.width - width / 2
        y: cy * parent.height - height / 2
        width: size * parent.width
        height: width
        Repeater {
            model: 3
            Rectangle {
                required property int index
                anchors.centerIn: parent
                width: glow.width * (1 - index * 0.28)
                height: width
                radius: width / 2
                color: glow.colour
                opacity: 0.4
            }
        }
    }
    // The three glows, at a quarter of the window's size.
    component Glows: Item {
        Glow { colour: Theme.backdropGlowA; cx: 0.12; cy: 0.18; size: 0.62 }
        Glow { colour: Theme.backdropGlowB; cx: 0.88; cy: 0.12; size: 0.5 }
        Glow { colour: Theme.backdropGlowC; cx: 0.72; cy: 0.92; size: 0.66 }
    }
    Glows {
        id: glows
        visible: false // drawn only through the blur
        width: Math.max(8, Math.round(root.settled.width * root.scale))
        height: Math.max(8, Math.round(root.settled.height * root.scale))
    }
    // The same over the base, for the panels: their texture is opaque and
    // replaces what is behind them.
    Item {
        id: glassScene
        visible: false
        width: glows.width
        height: glows.height
        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0; color: Theme.backdropTop }
                GradientStop { position: 1; color: Theme.backdropBottom }
            }
        }
        Glows {
            anchors.fill: parent
        }
    }

    MultiEffect {
        id: backdropBlur
        source: glows
        width: glows.width
        height: glows.height
        autoPaddingEnabled: false
        blurEnabled: true
        blur: 1.0
        blurMax: 48
    }
    ShaderEffectSource {
        id: backdropCache
        sourceItem: backdropBlur
        hideSource: true
        live: false
        visible: false
        smooth: true
    }
    // The panels': blurrier and a little more colourful (the mockup's
    // backdrop-filter: blur(28px) saturate(160%) over its own backdrop).
    MultiEffect {
        id: glassBlur
        source: glassScene
        width: glows.width
        height: glows.height
        autoPaddingEnabled: false
        blurEnabled: true
        blur: 1.0
        blurMax: 64
        saturation: 0.3
    }
    ShaderEffectSource {
        id: glassCache
        sourceItem: glassBlur
        hideSource: true
        live: false
        visible: false
        smooth: true
    }

    // The soft glows over the base, stretched to the window.
    ShaderEffect {
        anchors.fill: parent
        property variant source: backdropCache
    }
}
