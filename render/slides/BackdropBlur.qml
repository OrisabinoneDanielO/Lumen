import QtQuick
import QtQuick.Effects

// Part of what is behind, blurred, its edges fading out (BackdropPatch).
// Loaded by URL, so that a Qt without QtQuick.Effects only loses the blur.
Item {
    id: root

    property Item sourceItem: null
    property rect sourceRect
    property real blurPx: 0

    ShaderEffectSource {
        id: picture
        anchors.fill: parent
        sourceItem: root.sourceItem
        sourceRect: root.sourceRect
        visible: false
    }
    MultiEffect {
        objectName: "backdropBlur"
        anchors.fill: parent
        source: picture
        blurEnabled: true
        blurMax: Math.ceil(root.blurPx)
        blur: 1
    }
}
