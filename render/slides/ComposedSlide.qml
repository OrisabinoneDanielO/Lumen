import QtQuick
import QtMultimedia
import "timertext.js" as TimerText

// A slide made in the editor (batch 16): positioned elements on a 1920 x 1080
// grid, scaled to this item, bottom first. Shared by the audience output, the
// operator's Preview and Live frames and the editor's canvas.
//
// On a screen that is not 16:9 (a 5:4 or 4:3 projector) nothing is
// stretched: the design is scaled by one factor and centred, and a
// background that covers the whole slide still covers the whole screen.
// Text slides that say how they were made (side by side scripture, songs in
// two languages) are laid out again for the screen's own shape instead, so
// their text uses all of it (SlideLayout; docs/decisions.md, 2026-12-02).
//
// Element types: text, shape (a rectangle or ellipse), image, video, clock
// (the time of day) and timer (a countdown or count-up, see timertext.js).
// Styles are in 1080p pixels: text {font, size, bold, italic, colour, align,
// valign, shadow, outline, fit, lineHeight}, shape {fill, shape, radius, border,
// borderWidth}, image and video {fit: "contain" | "cover"}, video {loop,
// muted}, clock {format}.
Item {
    id: root

    // A video element could not be played.
    signal videoFailed(string path, string message)

    property var elements: []
    // Wall-clock time for clocks and timers (ms since 1970); the render
    // process passes its own clock.
    property real wallMs: Date.now()
    property bool playVideo: true
    // What is behind the slide (see SlideContent): for keeping words readable.
    property real backdropLuma: -1
    property real backdropBusy: 0
    property bool backdropPicture: backdropLuma >= 0
    property bool backdropMoving: false
    property Item backdropSource: null
    property point backdropShift: Qt.point(0, 0)
    property real backdropZoom: 1

    // The theme a generated slide (side by side, two languages) was laid out
    // from, or null for a slide designed by hand.
    readonly property var themeStyle: elements && elements.length > 0 && elements[0].layout
                                      ? (elements[0].layout.style || ({})) : null
    // A picture or video is behind: the layers below, or one of its own.
    readonly property bool onPicture: backdropPicture
        || (!!elements && Array.from(elements).some(e => e.type === "image" || e.type === "video"))

    // Laid out again for this shape, or {} (as designed, on 1920 x 1080).
    readonly property bool wide: width > 0 && height > 0 && Math.abs(width / height / (1920 / 1080) - 1) < 0.01
    readonly property var reflowed: wide || width <= 0 || height <= 0 || !elements || elements.length === 0
                                    ? ({}) : SlideLayout.reflow(elements, width, height)
    readonly property var shown: reflowed.elements !== undefined ? reflowed.elements : elements
    readonly property real canvasWidth: reflowed.canvas !== undefined ? reflowed.canvas[0] : 1920
    readonly property real canvasHeight: reflowed.canvas !== undefined ? reflowed.canvas[1] : 1080
    // One scale for both directions (never stretched), the canvas centred.
    readonly property real unit: Math.min(width / canvasWidth, height / canvasHeight)
    readonly property real offsetX: (width - canvasWidth * unit) / 2
    readonly property real offsetY: (height - canvasHeight * unit) / 2

    function hAlign(value) {
        return value === "left" ? Text.AlignLeft : value === "right" ? Text.AlignRight : Text.AlignHCenter
    }
    function vAlign(value) {
        return value === "top" ? Text.AlignTop : value === "bottom" ? Text.AlignBottom : Text.AlignVCenter
    }

    // Text, clock and timer elements share these settings.
    component StyledText: Text {
        renderTypeQuality: Text.VeryHighRenderTypeQuality // crisp at large sizes (docs/decisions.md, 2026-12-02)
        property var s: ({})
        font.weight: s.bold === true ? Font.Bold : Font.Normal
        font.family: s.font || "Noto Sans"
        font.pixelSize: Math.max(1, Math.round((s.size || 64) * root.unit))
        font.italic: s.italic === true
        // A bilingual song's second language line in ALL CAPS (theme option).
        font.capitalization: s.uppercase === true ? Font.AllUppercase : Font.MixedCase
        horizontalAlignment: root.hAlign(s.align)
        verticalAlignment: root.vAlign(s.valign)
        wrapMode: Text.WordWrap
        // Proportional line spacing, as themes give it (scripture side by
        // side measures its columns with the same spacing).
        lineHeightMode: Text.ProportionalHeight
        lineHeight: s.lineHeight || 1.0
        fontSizeMode: s.fit === false ? Text.FixedSize : Text.Fit
        // Shrinks to fit down to its minSize, but never below 22 px at 1080p
        // (readable on a large TV from the back; docs/decisions.md,
        // 2026-12-02); text designed smaller keeps its own size.
        minimumPixelSize: Math.max(1, Math.min(font.pixelSize, Math.round(Math.max(s.minSize || 12, 22) * root.unit)))
    }

    // One soft band behind all the words of a generated slide, on a busy
    // picture where they would be hard to read (ReadableText decides).
    property rect bandRect: Qt.rect(0, 0, 0, 0)
    property bool bandWanted: false
    property color bandColour: "black"
    function updateBand() {
        let wanted = false
        for (let i = 0; i < words.count; ++i) {
            const element = words.itemAt(i)
            if (element && element.edges.bandWanted) {
                wanted = true
                bandColour = element.edges.bandColour
            }
        }
        const rects = wanted ? wordsRects() : []
        if (rects.length > 0) {
            const left = Math.min(...rects.map(r => r.x)), top = Math.min(...rects.map(r => r.y))
            bandRect = Qt.rect(left, top, Math.max(...rects.map(r => r.x + r.width)) - left,
                               Math.max(...rects.map(r => r.y + r.height)) - top)
        }
        bandWanted = rects.length > 0
    }
    // All the words together, for the theme's dim or blur behind them.
    property rect wordsBounds: Qt.rect(0, 0, 0, 0)
    // Long words over a video (ReadableText): dimmed behind all the words.
    // A generated slide is judged by its first passage, so that its captions
    // are not taken for long text of their own.
    property real strongDim: 0
    readonly property bool themeLong: {
        if (!themeStyle)
            return false
        const first = elements[0]
        return themeStyle.scripture === true || ((first.style || {}).size || 64) < 60
               || String(first.text || "").split(/\s+/).filter(w => w !== "").length > 25
    }
    function updateStrong() {
        let dim = 0
        for (let i = 0; i < words.count; ++i) {
            const element = words.itemAt(i)
            if (element)
                dim = Math.max(dim, element.edges.strongDim)
        }
        strongDim = dim
    }
    readonly property bool patched: strongDim > 0
        || (!!themeStyle && (themeStyle.backdropDim > 0 || themeStyle.backdropBlur === true))
    function updateBounds() {
        const rects = patched ? wordsRects() : []
        if (rects.length === 0) {
            wordsBounds = Qt.rect(0, 0, 0, 0)
            return
        }
        const left = Math.min(...rects.map(r => r.x)), top = Math.min(...rects.map(r => r.y))
        wordsBounds = Qt.rect(left, top, Math.max(...rects.map(r => r.x + r.width)) - left,
                              Math.max(...rects.map(r => r.y + r.height)) - top)
    }
    onPatchedChanged: Qt.callLater(updateBounds)
    onUnitChanged: Qt.callLater(updateBounds)
    onWordsChanged: {
        Qt.callLater(updateBand)
        Qt.callLater(updateStrong)
        Qt.callLater(updateBounds)
    }
    BackdropPatch {
        s: root.themeStyle || ({})
        unit: root.unit
        source: root.backdropSource
        shift: root.backdropShift
        zoom: root.backdropZoom
        minDim: root.strongDim
        words: root.wordsBounds
        // (Not "words": here that is the Repeater below, by its id.)
        visible: root.onPicture && root.wordsBounds.width > 0 && (dim > 0 || blurWanted)
    }
    Rectangle {
        objectName: "readableBand"
        readonly property real pad: Math.round(24 * root.unit)
        x: root.bandRect.x - pad
        y: root.bandRect.y - pad
        width: root.bandRect.width + 2 * pad
        height: root.bandRect.height + 2 * pad
        radius: Math.round(16 * root.unit)
        color: root.bandColour
        opacity: root.bandWanted ? 0.45 : 0
        visible: opacity > 0
        Behavior on opacity { enabled: root.backdropMoving; NumberAnimation { duration: 500 } }
    }

    // The words as drawn (rects in this item), for props to step aside from.
    signal wordsChanged()
    function wordsRects() {
        const list = []
        for (let i = 0; i < words.count; ++i) {
            const element = words.itemAt(i)
            const t = element ? element.textItem : null
            if (!t || !t.visible || t.text === "" || element.modelData.type !== "text")
                continue
            const cw = Math.min(t.width, t.contentWidth)
            const ch = Math.min(t.height, t.contentHeight)
            if (cw <= 0 || ch <= 0)
                continue
            const x = t.horizontalAlignment === Text.AlignLeft ? 0 : t.horizontalAlignment === Text.AlignRight ? t.width - cw : (t.width - cw) / 2
            const y = t.verticalAlignment === Text.AlignTop ? 0 : t.verticalAlignment === Text.AlignBottom ? t.height - ch : (t.height - ch) / 2
            const p = t.mapToItem(root, x, y)
            list.push(Qt.rect(p.x, p.y, cw, ch))
        }
        return list
    }

    Repeater {
        id: words
        model: root.shown
        delegate: Item {
            id: element
            required property var modelData
            required property int index
            readonly property var frame: modelData.frame || [0, 0, 1920, 1080]
            readonly property var s: modelData.style || ({})
            // A background (or anything covering the whole slide) covers the
            // whole screen, whatever its shape.
            readonly property bool fullBleed: s.role === "background"
                || (frame[0] <= 0 && frame[1] <= 0 && frame[0] + frame[2] >= root.canvasWidth
                    && frame[1] + frame[3] >= root.canvasHeight)
            objectName: "element-" + index + "-" + modelData.type
            x: fullBleed ? 0 : root.offsetX + frame[0] * root.unit
            y: fullBleed ? 0 : root.offsetY + frame[1] * root.unit
            width: fullBleed ? root.width : frame[2] * root.unit
            height: fullBleed ? root.height : frame[3] * root.unit

            // A picture or video is behind these words: the layers below, or
            // (designed slides) an image or video element under them.
            readonly property bool onPicture: root.backdropPicture
                || Array.from(root.shown).slice(0, index).some(e => {
                    if (e.type !== "image" && e.type !== "video")
                        return false
                    const f = e.frame || [0, 0, 1920, 1080]
                    return f[0] < frame[0] + frame[2] && frame[0] < f[0] + f[2]
                        && f[1] < frame[1] + frame[3] && frame[1] < f[1] + f[3]
                })

            readonly property Item textItem: elementText
            readonly property Item edges: elementEdges
            // Outline, shadow and keeping readable, behind the words. A
            // generated slide follows its theme; in a hand-designed one each
            // element is helped over a picture or video unless it says "off".
            ReadableText {
                id: elementEdges
                objectName: "elementEdges-" + element.index
                target: elementText
                s: element.s
                boxStyle: root.themeStyle || element.s
                unit: root.unit
                readable: element.s.readable
                          || (root.themeStyle && root.themeStyle.readable) || "help"
                chosenColour: element.s.colour || "white"
                // Choose for me picks the colour of the words in the theme's
                // own colour; references and second languages keep theirs.
                autoColour: root.themeStyle !== null && !!root.themeStyle.colour
                            && Qt.colorEqual(chosenColour, root.themeStyle.colour)
                backdropLuma: root.backdropLuma
                backdropBusy: root.backdropBusy
                backdropPicture: element.onPicture
                drawBand: false
                backdropMoving: root.backdropMoving
                longRead: root.themeStyle ? root.themeLong
                          : element.s.size < 60 || elementEdges.words.split(/\s+/).filter(w => w !== "").length > 25
                            || elementText.fontInfo.pixelSize < 59.5 * root.unit
                onBandWantedChanged: Qt.callLater(root.updateBand)
                onStrongDimChanged: Qt.callLater(root.updateStrong)
            }
            StyledText {
                id: elementText
                objectName: "elementText-" + element.index
                onContentHeightChanged: root.wordsChanged()
                onContentWidthChanged: root.wordsChanged()
                onTextChanged: root.wordsChanged()
                anchors.fill: parent
                visible: element.modelData.type === "text" || element.modelData.type === "clock"
                         || element.modelData.type === "timer"
                s: element.s
                color: elementEdges.wordsColour
                // A scripture passage over a picture or video: at least semibold.
                font.weight: s.bold === true ? Font.Bold
                             : s.scripture === true && element.onPicture && elementEdges.readable !== "off" ? Font.DemiBold
                             : Font.Normal
                font.features: element.modelData.type === "text" ? ({}) : { "tnum": 1 }
                text: element.modelData.type === "text" ? (element.modelData.text || "")
                    : element.modelData.type === "clock" ? Qt.formatTime(new Date(root.wallMs), element.s.format || "hh:mm")
                    : element.modelData.type === "timer" ? (element.modelData.text ? element.modelData.text + " " : "")
                                                           + TimerText.timerText(element.modelData.timer, root.wallMs)
                    : ""
            }

            Rectangle {
                anchors.fill: parent
                visible: element.modelData.type === "shape"
                color: element.s.fill || "#39FF88"
                radius: element.s.shape === "ellipse" ? Math.min(width, height) / 2 : (element.s.radius || 0) * root.unit
                border.color: element.s.border || "transparent"
                border.width: (element.s.borderWidth || 0) * root.unit
            }

            Image {
                anchors.fill: parent
                visible: element.modelData.type === "image"
                source: element.modelData.type === "image" ? (element.modelData.image || "") : ""
                fillMode: element.s.fit === "cover" ? Image.PreserveAspectCrop : Image.PreserveAspectFit
                clip: element.s.fit === "cover"
                asynchronous: true
                smooth: true
                mipmap: true // full size, smoothed when shown smaller (as in SlideContent)
            }

            // Video: played where the slide is shown live; a dark box with a
            // play sign elsewhere (the editor, Preview).
            Rectangle {
                anchors.fill: parent
                visible: element.modelData.type === "video" && !root.playVideo
                color: "#80000000"
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    anchors.centerIn: parent
                    text: "▶"
                    color: "white"
                    font.pixelSize: Math.max(10, parent.height * 0.3)
                }
            }
            // As in SlideContent: a leaving video is hidden and muted at once
            // and its player destroyed a moment later, so a slow decoder
            // shutdown cannot hold the next frame.
            Item {
                id: videoHost
                readonly property bool wanted: element.modelData.type === "video" && root.playVideo
                                               && (element.modelData.video || "") !== ""
                property Item current: null
                anchors.fill: parent

                function refresh() {
                    if (current && !wanted) {
                        const leaving = current
                        current = null
                        leaving.retire()
                    }
                    if (wanted && !current)
                        current = videoComponent.createObject(videoHost)
                }
                onWantedChanged: refresh()
                Component.onCompleted: refresh()

                Component {
                    id: videoComponent
                    Item {
                        anchors.fill: parent
                        function retire() {
                            visible = false
                            sound.muted = true
                            player.source = player.source
                            destroy(300)
                        }
                        MediaPlayer {
                            id: player
                            source: element.modelData.video
                            loops: element.s.loop === false ? 1 : MediaPlayer.Infinite
                            videoOutput: output
                            audioOutput: AudioOutput {
                                id: sound
                                muted: element.s.muted !== false
                            }
                            Component.onCompleted: play()
                            onErrorOccurred: (error, errorString) => root.videoFailed(String(element.modelData.video), errorString)
                        }
                        VideoOutput {
                            id: output
                            objectName: "videoOutput"
                            property real mediaDurationUs: player.duration * 1000
                            anchors.fill: parent
                            fillMode: element.s.fit === "cover" ? VideoOutput.PreserveAspectCrop : VideoOutput.PreserveAspectFit
                        }
                    }
                }
            }
        }
    }
}
