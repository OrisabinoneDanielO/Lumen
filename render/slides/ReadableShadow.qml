import QtQuick
import QtQuick.Effects

// The soft shadow of ReadableText: its silhouette, blackened and blurred.
// Loaded by URL, so that a Qt without QtQuick.Effects only loses the softness.
MultiEffect {
    property real blurPx: 0
    colorization: 1
    colorizationColor: "black"
    autoPaddingEnabled: false // the silhouette has room for the blur
    blurEnabled: blurPx > 0
    blurMax: Math.max(2, Math.ceil(blurPx * 2))
    blur: 1
}
