import QtQuick

// The picture or video darkened and blurred behind the words only (style
// "backdropDim" and "backdropBlur"), drawn in the slide, under the words:
// never over the whole screen. The edges are soft: the dim is a few rounded
// rectangles one inside the other (no shaders, so it works everywhere).
Item {
    id: patch

    property var s: ({})       // the theme's style
    property real minDim: 0    // long words over a video (ReadableText.strongDim)
    property rect words        // the words as drawn, in the parent
    property real unit: 1      // of a 1080p pixel
    // What is behind, the same size and place as the parent; null: nothing
    // that can be blurred (the operator's small frames).
    property Item source: null
    // Where the parent is over `source` when a transition moves it (a push
    // slides it, a zoom scales it about its middle): what is blurred is what
    // is behind the words where they are now, not where they will settle.
    property point shift: Qt.point(0, 0)
    property real zoom: 1

    readonly property bool software: GraphicsInfo.api === GraphicsInfo.Software
    readonly property bool blurWanted: !!s && s.backdropBlur === true
    readonly property bool blurred: blurWanted && source !== null && !software && blur.status !== Loader.Error
    // Where it cannot be blurred, darker instead.
    readonly property real dim: {
        const chosen = Math.max(minDim, s && s.backdropDim > 0 ? Math.min(0.8, s.backdropDim) : 0)
        return blurWanted && !blurred ? Math.max(chosen, 0.35) : chosen
    }
    readonly property real inner: Math.round(36 * unit) // round the words
    readonly property real feather: Math.round(60 * unit)
    readonly property int steps: 12
    readonly property rect core: Qt.rect(words.x - inner, words.y - inner, words.width + 2 * inner,
                                         words.height + 2 * inner)

    // The part of `source` behind the patch.
    readonly property rect sample: {
        const cx = parent ? parent.width / 2 : 0, cy = parent ? parent.height / 2 : 0
        return Qt.rect(shift.x + cx + (core.x - cx) * zoom, shift.y + cy + (core.y - cy) * zoom,
                       core.width * zoom, core.height * zoom)
    }

    visible: words.width > 0 && words.height > 0 && (dim > 0 || blurWanted)

    Loader {
        id: blur
        x: patch.core.x
        y: patch.core.y
        width: patch.core.width
        height: patch.core.height
        active: patch.visible && patch.blurWanted && patch.source !== null && !patch.software
        source: active ? "BackdropBlur.qml" : ""
        onLoaded: {
            item.sourceItem = Qt.binding(() => patch.source)
            item.sourceRect = Qt.binding(() => patch.sample)
            item.blurPx = Qt.binding(() => Math.max(2, Math.round(48 * patch.unit)))
        }
    }

    Item {
        objectName: patch.dim > 0 ? "backdropScrim" : ""
        visible: patch.dim > 0
        x: patch.core.x - patch.feather
        y: patch.core.y - patch.feather
        width: patch.core.width + 2 * patch.feather
        height: patch.core.height + 2 * patch.feather
        Repeater {
            model: patch.steps
            delegate: Rectangle {
                required property int index
                anchors.fill: parent
                anchors.margins: patch.feather * index / (patch.steps - 1)
                radius: Math.round(24 * patch.unit) + patch.feather - anchors.margins
                // All of them together, in the middle, make the dim.
                color: Qt.rgba(0, 0, 0, 1 - Math.pow(1 - patch.dim, 1 / patch.steps))
            }
        }
    }
}
