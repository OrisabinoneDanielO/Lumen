import QtQuick

// What makes words readable over anything, drawn behind a Text (the target,
// which this follows; declare it before the target): a smooth outline of any
// width, a drop shadow, and the theme's "Keep readable" (s.readable):
//   off   exactly the theme's own outline and shadow;
//   help  (default) over a picture or video an outline and a shadow always,
//         and a soft band when that picture is busy;
//   auto  as help, and picks light or dark words.
// Widths are pixels at 1080p, scaled by unit.
//
// The outline is the words' own picture, in the outline colour, drawn again
// all round them in two rings close enough to leave no corners; the whole is
// kept in a texture, so it is made once for each change of the words. The
// software renderer has no shader effects: there the words are laid out again
// for each copy, so there are fewer of them, and the shadow is one hard copy.
Item {
    id: edges

    required property Text target
    // What is drawn (markup without colours for emphasised words).
    property string words: target.text
    property var s: ({})
    property real unit: 1
    property color chosenColour: "white"
    property bool autoColour: true
    property real backdropLuma: -1 // 0..1; -1: not known
    property real backdropBusy: 0
    property bool backdropPicture: backdropLuma >= 0
    property bool backdropMoving: false // a video: changes fade in
    property bool drawBand: true
    // Long reading text (scripture, more than 25 words, or drawn below 60 px
    // at 1080p): over a video it gets the stronger help below.
    property bool longRead: s.scripture === true || words.split(/\s+/).filter(w => w !== "").length > 25
                            || target.fontInfo.pixelSize < 59.5 * unit
    // Where the box behind each line comes from (lineBox, lineBoxColour,
    // lineBoxOpacity): the theme's style.
    property var boxStyle: s
    // A box behind the lines makes them readable by itself: nothing is added.
    readonly property bool boxed: !!boxStyle && boxStyle.lineBox === true

    property string readable: s.readable || "help"
    // The colour the words should be.
    readonly property color wordsColour: readable === "auto" && autoColour && backdropLuma >= 0 && !boxed
                                         ? (contrast(1, backdropLuma) >= contrast(lum(Qt.color("#111111")), backdropLuma)
                                            ? "#FFFFFF" : "#111111")
                                         : chosenColour
    readonly property bool helping: readable !== "off" && backdropPicture && !boxed
    // Long words over a moving video: an outline that grows with the words
    // (6% of their size, 3 to 6 px) and, under light words, a soft dim behind
    // them (the slide draws it: strongDim).
    readonly property bool strong: helping && backdropMoving && longRead && words !== ""
    readonly property real strongDim: strong && lum(wordsColour) > 0.4 ? 0.35 : 0
    readonly property real strongOutline: strong
        ? Math.min(6, Math.max(3, target.fontInfo.pixelSize / Math.max(0.01, unit) * 0.06)) : 0
    // At least this wide when helping (1080p pixels, as the theme's values).
    readonly property real themeOutline: Math.max(s.outline || 0, helping || bandOn ? 3 : 0, strongOutline)
    // Drawn radius: 1.5 times the theme's value; small text keeps a narrower
    // one, or its letters would close up.
    readonly property real outlinePx: themeOutline > 0
        ? Math.max(1, Math.min(themeOutline * 1.5 * unit, target.fontInfo.pixelSize * 0.14)) : 0
    readonly property color outlineColour: (s.outline || 0) > 0 ? (s.outlineColour || "black")
                                           : lum(wordsColour) > 0.4 ? "black" : "white"
    readonly property real outlineOpacity: s.outlineOpacity !== undefined ? s.outlineOpacity : 1
    readonly property bool shadowOn: s.shadow === true || helping || bandOn
    readonly property real shadowDistancePx: (s.shadowDistance !== undefined ? s.shadowDistance : 4) * unit
    readonly property real shadowBlurPx: (s.shadowBlur !== undefined ? s.shadowBlur : 3) * unit
    readonly property real shadowOpacity: s.shadowOpacity !== undefined ? s.shadowOpacity : 0.75
    readonly property real shadowAngle: (s.shadowAngle !== undefined ? s.shadowAngle : 45) * Math.PI / 180

    // Contrast as in WCAG. The band comes on below 4.5 to 1 (or busy over
    // 0.18) and goes only above 5.5 (and busy under 0.12): no flicker.
    function lum(c) {
        const f = v => v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4)
        return 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b)
    }
    function contrast(a, b) { return (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05) }
    readonly property bool measuring: readable !== "off" && backdropLuma >= 0 && !boxed
    readonly property real wordsContrast: contrast(lum(wordsColour), Math.max(0, backdropLuma))
    property bool bandOn: false
    function judge() {
        if (!measuring) {
            bandOn = false
            return
        }
        if (!bandOn && (wordsContrast < 4.5 || backdropBusy > 0.18))
            bandOn = true
        else if (bandOn && wordsContrast > 5.5 && backdropBusy < 0.12)
            bandOn = false
    }
    onWordsContrastChanged: judge()
    onMeasuringChanged: judge()
    onBackdropBusyChanged: judge()
    Component.onCompleted: judge()
    // Only on a busy picture (fireworks, crowds): the outline does the rest.
    readonly property bool bandWanted: bandOn && backdropBusy > 0.22 && target.visible && words !== ""
    // Light words: a dark band; dark words: a light one.
    readonly property color bandColour: lum(wordsColour) > 0.4 ? "black" : "white"

    x: target.x
    y: target.y
    width: target.width
    height: target.height
    visible: target.visible

    Rectangle {
        objectName: edges.drawBand ? "readableBand" : ""
        readonly property real pad: Math.round(24 * edges.unit)
        readonly property real wordsHeight: Math.min(edges.height, edges.target.contentHeight)
        readonly property real wordsTop: edges.target.verticalAlignment === Text.AlignTop ? 0
            : edges.target.verticalAlignment === Text.AlignBottom ? edges.height - wordsHeight
            : (edges.height - wordsHeight) / 2
        x: -pad
        y: wordsTop - pad
        width: edges.width + 2 * pad
        height: wordsHeight + 2 * pad
        radius: Math.round(16 * edges.unit)
        color: edges.bandColour
        opacity: edges.drawBand && edges.bandWanted ? 0.45 : 0
        visible: opacity > 0
        Behavior on opacity { enabled: edges.backdropMoving; NumberAnimation { duration: 500 } }
    }

    // A box behind each line. A hidden copy of the words, laid out as they
    // are (at the size they shrank to), says how wide each line is.
    Loader {
        anchors.fill: parent
        active: edges.boxed && edges.words !== "" && edges.target.visible
        sourceComponent: Item {
            id: boxes
            property var widths: []
            property var collected: []
            function publish() { widths = collected.slice() }
            readonly property real textPx: edges.target.fontInfo.pixelSize
            readonly property int lines: widths.length
            readonly property real pitch: edges.target.contentHeight / Math.max(1, lines)
            readonly property real firstTop: edges.target.verticalAlignment === Text.AlignTop ? 0
                : edges.target.verticalAlignment === Text.AlignBottom ? edges.height - edges.target.contentHeight
                : (edges.height - edges.target.contentHeight) / 2
            readonly property real glyphHeight: pitch / Math.max(0.1, edges.target.lineHeight)
            // Never over the next line's box: two see-through boxes would
            // show a darker stripe.
            readonly property real boxHeight: Math.min(pitch - Math.max(1, 2 * edges.unit), glyphHeight + 0.2 * textPx)

            Text {
                opacity: 0
                width: edges.width
                height: edges.height
                text: edges.words
                textFormat: edges.target.textFormat
                font.family: edges.target.font.family
                font.pixelSize: Math.max(1, boxes.textPx)
                font.weight: edges.target.font.weight
                font.italic: edges.target.font.italic
                font.capitalization: edges.target.font.capitalization
                font.features: edges.target.font.features
                wrapMode: edges.target.wrapMode
                horizontalAlignment: edges.target.horizontalAlignment
                lineHeight: edges.target.lineHeight
                lineHeightMode: edges.target.lineHeightMode
                onLineLaidOut: line => {
                    if (line.number === 0)
                        boxes.collected = []
                    boxes.collected[line.number] = line.implicitWidth
                    Qt.callLater(boxes.publish)
                }
            }
            Repeater {
                model: boxes.lines
                delegate: Rectangle {
                    required property int index
                    objectName: "lineBox-" + index
                    readonly property real words: boxes.widths[index] || 0
                    readonly property real pad: 0.25 * boxes.textPx
                    visible: words > 0
                    x: (edges.target.horizontalAlignment === Text.AlignLeft ? 0
                        : edges.target.horizontalAlignment === Text.AlignRight ? edges.width - words
                        : (edges.width - words) / 2) - pad
                    y: boxes.firstTop + index * boxes.pitch + (boxes.glyphHeight - boxes.boxHeight) / 2
                    width: words + 2 * pad
                    height: boxes.boxHeight
                    radius: 6 * edges.unit
                    color: edges.boxStyle.lineBoxColour || "#000000"
                    opacity: edges.boxStyle.lineBoxOpacity !== undefined ? edges.boxStyle.lineBoxOpacity : 0.8
                }
            }
        }
    }

    Loader {
        anchors.fill: parent
        active: edges.words !== "" && edges.target.visible && (edges.outlinePx > 0 || edges.shadowOn)
        sourceComponent: Item {
            id: drawn
            readonly property bool software: GraphicsInfo.api === GraphicsInfo.Software
            readonly property bool softShadow: !software && effect.status !== Loader.Error
            // Room round the words for the outline and tall or slanted letters.
            readonly property real pad: Math.ceil(edges.outlinePx + 8 * edges.unit + 2 * edges.shadowBlurPx) + 2
            // Where the copies go: the middle, a ring at the outline's width
            // and, for wide ones, another half way.
            readonly property var offsets: {
                const r = edges.outlinePx
                const list = [Qt.point(0, 0)]
                if (r <= 0)
                    return list
                const n = drawn.software ? (r > 4 ? 16 : 8)
                                         : Math.max(8, Math.min(32, Math.ceil(2 * Math.PI * r / 1.25)))
                const ring = (radius, count) => {
                    for (let i = 0; i < count; ++i) {
                        const a = 2 * Math.PI * i / count
                        list.push(Qt.point(radius * Math.cos(a), radius * Math.sin(a)))
                    }
                }
                ring(r, n)
                if (r > 2.5 && !drawn.software)
                    ring(r / 2, Math.ceil(n / 2))
                return list
            }

            component Words: Text {
                renderTypeQuality: Text.VeryHighRenderTypeQuality
                width: edges.width
                height: edges.height
                text: edges.words
                textFormat: edges.target.textFormat
                font: edges.target.font
                wrapMode: edges.target.wrapMode
                horizontalAlignment: edges.target.horizontalAlignment
                verticalAlignment: edges.target.verticalAlignment
                fontSizeMode: edges.target.fontSizeMode
                minimumPixelSize: edges.target.minimumPixelSize
                elide: edges.target.elide
                lineHeight: edges.target.lineHeight
                lineHeightMode: edges.target.lineHeightMode
            }

            // The words once, as a texture for the copies (graphics card).
            Item {
                id: glyphs
                width: edges.width + 2 * drawn.pad
                height: edges.height + 2 * drawn.pad
                visible: false
                layer.enabled: !drawn.software
                Loader {
                    active: !drawn.software
                    x: drawn.pad
                    y: drawn.pad
                    sourceComponent: Words { color: edges.outlineColour }
                }
            }

            // All the copies in one colour.
            component Silhouette: Item {
                id: silhouette
                property color colour
                property var offsets: drawn.offsets
                width: edges.width + 2 * drawn.pad
                height: edges.height + 2 * drawn.pad
                layer.enabled: true
                Repeater {
                    model: silhouette.offsets
                    delegate: Loader {
                        id: copy
                        required property point modelData
                        x: modelData.x
                        y: modelData.y
                        sourceComponent: drawn.software ? text : texture
                        Component {
                            id: text
                            Item {
                                Words {
                                    x: drawn.pad
                                    y: drawn.pad
                                    color: silhouette.colour
                                }
                            }
                        }
                        Component {
                            id: texture
                            ShaderEffect {
                                width: glyphs.width
                                height: glyphs.height
                                property var source: glyphs
                            }
                        }
                    }
                }
            }

            // The hard shadow is the words alone: it falls past the outline.
            readonly property real reach: edges.shadowDistancePx + (softShadow ? 0 : edges.outlinePx * 0.7)
            readonly property real dx: reach * Math.cos(edges.shadowAngle)
            readonly property real dy: reach * Math.sin(edges.shadowAngle)

            Item {
                objectName: "readableShadow"
                visible: edges.shadowOn
                x: drawn.dx - drawn.pad
                y: drawn.dy - drawn.pad
                width: outline.width
                height: outline.height
                opacity: edges.shadowOpacity
                Loader {
                    id: effect
                    anchors.fill: parent
                    active: edges.shadowOn && !drawn.software
                    source: active ? "ReadableShadow.qml" : ""
                    onLoaded: {
                        item.source = outline
                        item.blurPx = Qt.binding(() => edges.shadowBlurPx)
                    }
                }
                Loader {
                    active: edges.shadowOn && !drawn.softShadow
                    sourceComponent: Silhouette {
                        colour: "black"
                        offsets: [Qt.point(0, 0)]
                    }
                }
            }
            // The outline; with none, only the shape the shadow is cast by.
            Silhouette {
                id: outline
                objectName: edges.outlinePx > 0 ? "readableHalo" : ""
                visible: edges.outlinePx > 0 || drawn.softShadow
                x: -drawn.pad
                y: -drawn.pad
                colour: edges.outlineColour
                opacity: edges.outlinePx > 0 ? edges.outlineOpacity : 0
            }
        }
    }
}
