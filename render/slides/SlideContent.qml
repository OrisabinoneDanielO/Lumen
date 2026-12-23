import QtQuick
import QtMultimedia
import "timertext.js" as TimerText

// Draws one piece of slide content. Shared by the audience output and the
// operator's Preview and Live frames.
//
// Themed text (style set, batch 8): placed in the theme's safe area at the
// fitted size scaled to this view (sizes are for 1080p), with a footer band,
// outline and shadow; Text.Fit shrinks it further only if it would overflow.
// Unthemed text keeps the per-layer placement from batch 4: Props as a lower
// third, Messages as a top banner, everything else centred.
//
// Timers (batch 12): the time comes in as timerText, worked out by whoever
// shows this (the render process from its own clock). On the Messages layer
// a timer sits in the banner; elsewhere its label is above a large time.
//
// Props (batch 14): a lower third (name and title) at the bottom left and a
// bug (a logo) in a corner, and a corner countdown (a picture, a heading and
// a live timer counted from wallMs), any or all. Messages with style "ticker"
// scroll across the banner instead of standing still.
Item {
    id: view

    // A video here could not be played (missing file, unknown format).
    signal videoFailed(string path, string message)
    objectName: "slideContent"

    property string kind: "empty" // empty | colour | text | image | video | timer | prop | composed
    property color colour: "white"
    property string text
    property url image
    property var style: ({})      // TextStyle JSON plus "size"
    property string footer
    // Themed text: emphasis on some of the words (scripture; spans over
    // text, see lumen/core/show/emphasis.h). Drawn as styled text built by
    // SlideLayout.emphasised, which escapes the words.
    property var emphasis: []
    readonly property bool emphasised: emphasis !== null && emphasis !== undefined && emphasis.length > 0
    property string layerName
    // Video: the renderer plays it; the operator's frames show its poster.
    property url video
    property bool loop: false
    property real volume: 1.0
    // Play from trimInMs; at trimOutMs (0: the end) stop, or loop back.
    property real trimInMs: 0
    property real trimOutMs: 0
    // Pictures and videos: "fit" (letterboxed), "fill" (cropped), "stretch",
    // or "" for the layer's own way (Background fills, others fit).
    property string fit: ""
    readonly property string fitMode: fit === "fit" || fit === "fill" || fit === "stretch" ? fit
                                      : layerName === "background" ? "fill" : "fit"
    // This view's video takes the operator's pause, play and seek and says
    // where it is (the incoming content on the Media layer).
    property bool transport: false
    signal videoPosition(string path, real positionMs, real durationMs, bool playing)
    function videoCommand(action, positionMs) {
        if (videoHost.current)
            videoHost.current.command(action, positionMs)
    }
    property bool playVideo: true
    // A live camera ("camera:<name>") instead of a video file.
    readonly property bool isCamera: kind === "video" && video.toString().startsWith("camera:")
    property string timerText
    property var prop: ({})
    // Composed slides (batch 16): positioned elements, and the wall clock
    // their clocks and timers count from.
    property var elements: []
    property real wallMs: Date.now()
    // ---- words and props apart -------------------------------------------
    // Where this slide's words are (a list of rects in this item, the words as
    // drawn, not their boxes): the output hands them to the Props layer.
    property var wordsAreas: []
    // On the Props layer: rects of the words on the slide below; a prop that
    // would cover any of them steps aside (fades out) until the words move.
    property var avoid: []
    function overlapsWords(item) {
        if (!item || !item.visible || !avoid || avoid.length === 0)
            return false
        const r = item.mapToItem(view, 0, 0)
        for (const a of avoid) {
            if (r.x < a.x + a.width && a.x < r.x + item.width && r.y < a.y + a.height && a.y < r.y + item.height)
                return true
        }
        return false
    }
    // A prop that would cover the words first gets a little smaller (85%,
    // kept at its corner); if that still covers them it steps aside (0),
    // coming back when the words leave room. 1: as designed. (It went down to
    // 70% before; the user found that too small to read.)
    function fitScale(item, corner) {
        if (!item || !avoid || avoid.length === 0)
            return 1
        const w = item.width, h = item.height
        for (const s of [1, 0.85]) { // one small step only: smaller than that is hard to read
            const sw = w * s, sh = h * s
            // corner: topLeft ... bottomRight, or topCentre, middleCentre,
            // bottomCentre (the centre text: kept centred across).
            const x = corner.endsWith("Left") ? item.x : corner.endsWith("Right") ? item.x + w - sw : item.x + (w - sw) / 2
            const y = corner.startsWith("top") ? item.y : corner.startsWith("bottom") ? item.y + h - sh : item.y + (h - sh) / 2
            let clear = true
            for (const a of avoid)
                if (x < a.x + a.width && a.x < x + sw && y < a.y + a.height && a.y < y + sh) {
                    clear = false
                    break
                }
            if (clear)
                return s
        }
        return 0
    }
    // Move & resize: a prop's custom place (data "layout": x, y its top-left
    // and w its width, shares of the output; its height follows what is in
    // it) or null for its preset place; its size (data "scale", 0.5 to 2);
    // and whether it stays put (data "stayPut": never shrinks or steps
    // aside from the words). A custom one shrinks towards its top-left.
    function layoutOf(part) {
        return part && part.layout && typeof part.layout.x === "number" && typeof part.layout.y === "number"
               && typeof part.layout.w === "number" ? part.layout : null
    }
    function scaleOf(part) {
        return part && typeof part.scale === "number" ? Math.max(0.5, Math.min(2, part.scale)) : 1
    }
    function fitFor(item, part, corner) {
        return part && part.stayPut === true ? 1 : fitScale(item, layoutOf(part) ? "topLeft" : corner)
    }
    // A custom place on this output: top-left and width in pixels, kept on
    // the screen.
    function customX(l) { return Math.round(Math.max(0, Math.min(1, l.x)) * width) }
    function customY(l, h) { return Math.round(Math.max(0, Math.min(height - h, Math.max(0, Math.min(1, l.y)) * height))) }
    function customW(l) { return Math.max(1, Math.min(Math.max(0.01, l.w) * width, width - customX(l))) }
    // The item drawing a prop part ("lowerThird", "centre", "bug",
    // "countdown"), for Move & resize; null if it is not shown.
    function propItem(part) {
        const item = part === "lowerThird" ? lowerThirdBand : part === "centre" ? centreBox
                   : part === "bug" ? bugImage : part === "countdown" ? countdownBox : null
        return item && item.visible ? item : null
    }

    // The bottom row's line: a lower third's bottom edge (where a centre text
    // at the bottom lines up too); bottom corner props sit on it when one of
    // those is up, so all of them stand on one line.
    readonly property bool bottomRowUsed: (lowerThird !== null && !layoutOf(lowerThird))
                                          || (centre !== null && !layoutOf(centre) && (centre.place || "bottom") === "bottom")
    readonly property real bottomRowLine: Math.round(height * 0.895)

    function originOf(corner) {
        return corner === "topLeft" ? Item.TopLeft : corner === "topRight" ? Item.TopRight
             : corner === "bottomRight" ? Item.BottomRight : corner === "topCentre" ? Item.Top
             : corner === "bottomCentre" ? Item.Bottom : corner === "middleCentre" ? Item.Center : Item.BottomLeft
    }

    // The painted part of a Text, in this item.
    function paintedRect(t) {
        const cw = Math.min(t.width, t.contentWidth)
        const ch = Math.min(t.height, t.contentHeight)
        if (cw <= 0 || ch <= 0 || t.text === "")
            return null
        const x = t.horizontalAlignment === Text.AlignLeft ? 0 : t.horizontalAlignment === Text.AlignRight ? t.width - cw : (t.width - cw) / 2
        const y = t.verticalAlignment === Text.AlignTop ? 0 : t.verticalAlignment === Text.AlignBottom ? t.height - ch : (t.height - ch) / 2
        const p = t.mapToItem(view, x, y)
        return Qt.rect(p.x, p.y, cw, ch)
    }
    function measureWords() {
        const list = []
        if (layerName === "slide" && kind === "text" && themed) {
            for (const t of [body, footerText])
                if (t.visible) {
                    const r = paintedRect(t)
                    if (r) list.push(r)
                }
        } else if (layerName === "slide" && kind === "composed") {
            for (const r of composedSlide.wordsRects())
                list.push(Qt.rect(composedSlide.x + r.x, composedSlide.y + r.y, r.width, r.height))
        } else if (isMessage && kind === "text" && !themed) {
            // A message's banner: props under it step aside too.
            list.push(Qt.rect(0, bannerY, width, bannerHeight))
        } else if (isMessage && kind === "timer") {
            list.push(Qt.rect(0, 0, width, Math.round(height * 0.12)))
        }
        wordsAreas = list
    }
    onKindChanged: Qt.callLater(measureWords)
    onTextChanged: Qt.callLater(measureWords)
    onStyleChanged: Qt.callLater(measureWords)
    onElementsChanged: Qt.callLater(measureWords)
    onWidthChanged: Qt.callLater(measureWords)
    onHeightChanged: Qt.callLater(measureWords)

    readonly property var lowerThird: kind === "prop" && prop && prop.lowerThird ? prop.lowerThird : null
    readonly property var bug: kind === "prop" && prop && prop.bug ? prop.bug : null
    readonly property var countdown: kind === "prop" && prop && prop.countdown ? prop.countdown : null
    readonly property var centre: kind === "prop" && prop && prop.centre ? prop.centre : null
    readonly property var fullScreen: kind === "prop" && prop && prop.fullScreen ? prop.fullScreen : null
    readonly property bool ticker: kind === "text" && isMessage && style !== null && style !== undefined && style.ticker === true

    // ---- messages ------------------------------------------------------------
    // A message's look comes in its style (all optional): "place" (top or
    // bottom), "textSize" (s, m, l), "textColour", "boxColour", "boxOpacity"
    // (percent; 0 is no box) and a ticker's "speed" (slow, normal, fast).
    // Sizes are shares of a 16:9 height, so a 5:4 projector shows the same
    // share of its width.
    readonly property var messageStyle: isMessage && style !== null && style !== undefined ? style : ({})
    readonly property real messageUnit: Math.min(height, width * 9 / 16)
    readonly property real messageScale: messageStyle.textSize === "s" ? 0.75 : messageStyle.textSize === "l" ? 1.4 : 1.0
    readonly property real bannerHeight: Math.round(messageUnit * 0.12 * messageScale)
    readonly property real bannerY: messageStyle.place === "bottom" ? height - bannerHeight : 0
    readonly property real messagePixelSize: Math.max(12, Math.round(messageUnit * 0.05 * messageScale))
    readonly property color messageTextColour: messageStyle.textColour ? messageStyle.textColour : colour
    // The banner: black at 70% unless chosen (then that colour, as solid as
    // boxOpacity).
    readonly property color messageBoxFill: {
        if (messageStyle.boxColour === undefined && messageStyle.boxOpacity === undefined)
            return "#B3000000"
        const c = Qt.color(messageStyle.boxColour || "#000000")
        const o = messageStyle.boxOpacity !== undefined ? Math.max(0, Math.min(100, messageStyle.boxOpacity)) / 100 : 1
        return Qt.rgba(c.r, c.g, c.b, c.a * o)
    }
    // A ticker's speed: a share of the screen's width each second.
    readonly property real tickerPxPerSecond: width * (messageStyle.speed === "slow" ? 0.08 : messageStyle.speed === "fast" ? 0.25 : 0.15)
    // The render clock (ms; the output's frame time) and when this content
    // went up on it: a ticker's place is worked out from them, so it moves
    // at its speed on any machine. -1: no render clock here (its own).
    property real clockMs: -1
    property real shownMs: 0
    property real ownClockMs: 0
    NumberAnimation on ownClockMs {
        running: view.ticker && view.clockMs < 0
        from: 0
        to: 86400000
        duration: 86400000
    }

    readonly property bool themed: kind === "text" && style !== null && style !== undefined
                                   && style.size !== undefined
    // What is behind the words (LayerStack measures it): mean luminance 0..1
    // (-1: not known) and how busy it is.
    property real backdropLuma: -1
    property real backdropBusy: 0
    property bool backdropMoving: false // a video: changes fade in
    readonly property real unit: height / 1080
    // The smallest size text shrinks to when it must fit, in 1080p pixels
    // (scaled to this view, so the same share of any screen's height): body
    // text 24 (2.2% of the height), credits, footers and other text 22 (the
    // side by side credit minimum). Text designed smaller than that is drawn
    // at its own size, only not shrunk further. See docs/decisions.md
    // (2026-12-02, outputs on large TVs).
    readonly property int bodyFloor: 24
    readonly property int textFloor: 22
    function shrinkLimit(designedPx, minimum1080) {
        return Math.max(1, Math.min(designedPx, Math.round(minimum1080 * unit)))
    }
    readonly property real margin: Math.round(width * 0.06)
    readonly property bool isProps: layerName === "props"
    readonly property bool isMessage: layerName === "messages"

    // A prop's box colour, as solid as its boxOpacity (percent; 100 if unset),
    // so a picture or video behind can show through.
    function boxFill(part, fallback) {
        const c = Qt.color(part && part.boxColour ? part.boxColour : fallback)
        const opacity = part && part.boxOpacity ? part.boxOpacity / 100 : 1
        return Qt.rgba(c.r, c.g, c.b, c.a * opacity)
    }
    // Families on this PC (the output process sees the same fonts as the operator).
    readonly property var families: Qt.fontFamilies()
    function installed(family) {
        if (!family)
            return false
        const wanted = family.toLowerCase()
        for (let i = 0; i < families.length; ++i) {
            if (families[i].toLowerCase() === wanted)
                return true
        }
        return false
    }

    function hAlign(value) {
        return value === "left" ? Text.AlignLeft : value === "right" ? Text.AlignRight : Text.AlignHCenter
    }
    function vAlign(value) {
        return value === "top" ? Text.AlignTop : value === "bottom" ? Text.AlignBottom : Text.AlignVCenter
    }

    Rectangle {
        anchors.fill: parent
        visible: view.kind === "colour"
        color: view.kind === "colour" ? view.colour : "transparent"
    }

    // An animated GIF plays (as a background, full screen or in a frame);
    // any other picture is a plain Image.
    readonly property bool imageIsGif: view.image.toString().toLowerCase().endsWith(".gif")
    AnimatedImage {
        anchors.fill: parent
        visible: view.imageIsGif && (view.kind === "image" || (view.kind === "video" && !view.playVideo))
        playing: visible
        source: visible ? view.image : ""
        objectName: "slideGif"
        fillMode: view.fitMode === "fill" ? Image.PreserveAspectCrop
                : view.fitMode === "stretch" ? Image.Stretch : Image.PreserveAspectFit
        clip: view.fitMode === "fill"
        smooth: true
    }
    Image {
        anchors.fill: parent
        visible: !view.imageIsGif && (view.kind === "image" || (view.kind === "video" && !view.playVideo))
        source: !view.imageIsGif && (view.kind === "image" || view.kind === "video") ? view.image : ""
        objectName: "slideImage"
        fillMode: view.fitMode === "fill" ? Image.PreserveAspectCrop
                : view.fitMode === "stretch" ? Image.Stretch : Image.PreserveAspectFit
        clip: view.fitMode === "fill"
        // Loaded at the picture's own size (no sourceSize cap), so a photo
        // is never shown at less than the screen's resolution; mipmaps keep a
        // large photo shown smaller (a 24 MP camera picture on 1080p) from
        // shimmering or looking jagged.
        smooth: true
        mipmap: true
    }

    // Video, decoded here in the render process (hardware decode where the
    // GPU supports the codec). Motion backgrounds loop silently.
    //
    // A video that leaves is hidden and muted at once and its player is
    // destroyed a moment later: shutting a decoder down can take a second or
    // more (software decode on macOS), and the next frame must not wait.
    Item {
        id: videoHost
        readonly property bool wanted: view.kind === "video" && view.playVideo && view.video.toString() !== "" && !view.isCamera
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

        // Another video (or the same one with other start and end points)
        // in this place starts afresh: a player given a new source while it
        // plays stays stopped, and the screen would go black.
        readonly property string identity: view.video.toString() + "|" + view.trimInMs + "|" + view.trimOutMs
        onIdentityChanged: {
            if (current) {
                const leaving = current
                current = null
                leaving.retire()
            }
            refresh()
        }

        Component {
            id: videoComponent
            Item {
                id: videoItem
                anchors.fill: parent
                function retire() {
                    visible = false
                    sound.muted = true
                    player.source = player.source // keeps the source when the slide's goes
                    destroy(300)
                }
                function command(action, positionMs) {
                    if (action === "pause")
                        player.pause()
                    else if (action === "play")
                        player.play()
                    else if (action === "seek")
                        player.position = Math.max(view.trimInMs, Math.min(positionMs, end() - 100))
                }
                // Where it stops or loops back.
                function end() {
                    return view.trimOutMs > 0 && (player.duration <= 0 || view.trimOutMs < player.duration)
                        ? view.trimOutMs : player.duration
                }
                // At the out point: stop (Play once) or go back to the in point.
                function checkEnd() {
                    if (view.trimOutMs > 0 && player.position >= view.trimOutMs - 20
                        && player.playbackState === MediaPlayer.PlayingState) {
                        if (view.loop)
                            player.position = view.trimInMs
                        else {
                            player.pause() // stays on the last frame, like Play once
                            // A slow computer can run past it before the pause
                            // lands: back to the out point itself.
                            if (player.position > view.trimOutMs)
                                player.position = view.trimOutMs
                        }
                    }
                }
                // Position updates can be far apart; the out point is
                // checked about every frame while a trimmed video plays.
                Timer {
                    interval: 40
                    repeat: true
                    running: view.trimOutMs > 0 && player.playbackState === MediaPlayer.PlayingState
                    onTriggered: videoItem.checkEnd()
                }
                Timer {
                    interval: 250
                    repeat: true
                    running: view.transport
                    onTriggered: view.videoPosition(view.video.toString(), player.position, videoItem.end(),
                                                    player.playbackState === MediaPlayer.PlayingState)
                }
                // A network camera (not a file): if its frames stop coming (Wi-Fi
                // hiccup, phone app paused) or it ends or fails, it connects
                // again by itself, every few seconds until it is back.
                readonly property bool live: !view.video.toString().startsWith("file:")
                property real lastFrameMs: Date.now()
                function reconnect() {
                    player.stop()
                    player.source = ""
                    player.source = view.video
                    lastFrameMs = Date.now()
                    player.play()
                }
                Connections {
                    target: output.videoSink
                    enabled: videoItem.live
                    function onVideoFrameChanged() { videoItem.lastFrameMs = Date.now() }
                }
                Timer {
                    interval: 1000
                    repeat: true
                    running: videoItem.live && videoItem.visible
                    onTriggered: {
                        if (Date.now() - videoItem.lastFrameMs > 4000)
                            videoItem.reconnect()
                    }
                }
                MediaPlayer {
                    id: player
                    source: view.video
                    // Trimmed loops go back by hand, to the start point.
                    loops: view.loop && view.trimInMs <= 0 && view.trimOutMs <= 0 ? MediaPlayer.Infinite : 1
                    onMediaStatusChanged: {
                        if ((mediaStatus === MediaPlayer.LoadedMedia || mediaStatus === MediaPlayer.BufferedMedia)
                            && view.trimInMs > 0 && position < view.trimInMs - 50)
                            position = view.trimInMs
                        if (mediaStatus === MediaPlayer.EndOfMedia && view.loop && loops === 1) {
                            position = view.trimInMs
                            play()
                        } else if (mediaStatus === MediaPlayer.EndOfMedia && !view.loop && !videoItem.live) {
                            // Play once: the last picture stays (the player
                            // would otherwise clear it and the screen go black).
                            position = Math.max(0, duration - 40)
                            pause()
                        }
                    }
                    onPositionChanged: videoItem.checkEnd()
                    // When a late pause lands past the out point, go back to it.
                    onPlaybackStateChanged: {
                        if (playbackState === MediaPlayer.PausedState && view.trimOutMs > 0
                            && !view.loop && position > view.trimOutMs)
                            position = view.trimOutMs
                    }
                    videoOutput: output
                    audioOutput: AudioOutput {
                        id: sound
                        volume: view.volume
                        muted: view.volume <= 0
                    }
                    // A network camera: as little buffering as the player allows.
                    Component.onCompleted: {
                        if (videoItem.live)
                            StreamTuning.lowLatency(player)
                        play()
                    }
                    onErrorOccurred: (error, errorString) => view.videoFailed(view.video.toString(), errorString)
                }
                VideoOutput {
                    id: output
                    objectName: "videoOutput"
                    // Read by the renderer's frame monitor (microseconds).
                    property real mediaDurationUs: player.duration * 1000
                    anchors.fill: parent
                    fillMode: view.fitMode === "fill" ? VideoOutput.PreserveAspectCrop
                            : view.fitMode === "stretch" ? VideoOutput.Stretch : VideoOutput.PreserveAspectFit
                }
            }
        }
    }

    // A live camera as the picture (a webcam, USB camera or capture card,
    // by name). Silent. If that camera is unplugged: black, never another
    // camera (the laptop's own would show the operator).
    Loader {
        id: cameraHost
        anchors.fill: parent
        active: view.isCamera && view.playVideo
        sourceComponent: Item {
            MediaDevices { id: devices }
            CaptureSession {
                camera: Camera {
                    readonly property var chosen: {
                        const name = decodeURIComponent(view.video.toString().slice(7))
                        const inputs = devices.videoInputs
                        for (let i = 0; i < inputs.length; ++i) {
                            if (inputs[i].description === name)
                                return inputs[i]
                        }
                        return null
                    }
                    active: chosen !== null
                    cameraDevice: chosen !== null ? chosen : devices.defaultVideoInput
                    onErrorOccurred: (error, errorString) => view.videoFailed(view.video.toString(), errorString)
                }
                videoOutput: cameraOutput
            }
            VideoOutput {
                id: cameraOutput
                objectName: "cameraOutput"
                anchors.fill: parent
                fillMode: VideoOutput.PreserveAspectCrop
            }
        }
    }

    // ---- unthemed text (batch 4 placement) --------------------------------

    Rectangle {
        objectName: view.isMessage ? "messageBanner" : ""
        visible: !view.themed && view.kind === "text" && (view.isProps || view.isMessage)
        x: 0
        y: view.isMessage ? view.bannerY : Math.round(view.height * 0.75)
        width: view.width
        height: view.isMessage ? view.bannerHeight : Math.round(view.height * 0.2)
        color: view.isMessage ? view.messageBoxFill : "#B3000000"
    }

    // A ticker: the message scrolls across the banner, again and again,
    // entering at the right edge when it goes up.
    Item {
        visible: view.ticker
        y: view.bannerY
        width: view.width
        height: view.bannerHeight
        clip: true
        Text {
            renderTypeQuality: Text.VeryHighRenderTypeQuality // crisp at large sizes (docs/decisions.md, 2026-12-02)
            id: tickerText
            objectName: "tickerText"
            anchors.verticalCenter: parent.verticalCenter
            text: view.ticker ? view.text : ""
            color: view.messageTextColour
            font.family: "Noto Sans"
            font.pixelSize: view.messagePixelSize
            font.weight: Font.DemiBold
            x: {
                if (!view.ticker || implicitWidth <= 0)
                    return view.width
                const elapsed = view.clockMs >= 0 ? Math.max(0, view.clockMs - view.shownMs) : view.ownClockMs
                const run = view.width + implicitWidth
                return view.width - (elapsed * Math.max(1, view.tickerPxPerSecond) / 1000) % run
            }
        }
    }

    Text {
        renderTypeQuality: Text.VeryHighRenderTypeQuality
        objectName: view.isMessage ? "messageText" : ""
        visible: !view.themed && view.kind === "text" && !view.ticker
        x: view.margin
        y: view.isMessage ? view.bannerY : view.isProps ? Math.round(view.height * 0.75) : view.margin
        width: view.width - 2 * view.margin
        height: view.isMessage ? view.bannerHeight
              : view.isProps ? Math.round(view.height * 0.2)
              : view.height - 2 * view.margin
        text: view.kind === "text" ? view.text : ""
        color: view.kind !== "text" ? "white" : view.isMessage ? view.messageTextColour : view.colour
        wrapMode: Text.WordWrap
        horizontalAlignment: view.isProps ? Text.AlignLeft : Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        fontSizeMode: Text.Fit
        minimumPixelSize: view.shrinkLimit(font.pixelSize, view.textFloor)
        font.family: "Noto Sans" // bundled, so every OS draws the same
        font.pixelSize: view.isMessage ? view.messagePixelSize : Math.max(12, Math.round(view.height * (view.isProps ? 0.06 : 0.07)))
        font.weight: Font.DemiBold
        lineHeight: 1.2
    }

    // ---- composed slides (the editor) ----------------------------------------

    ComposedSlide {
        id: composedSlide
        onWordsChanged: Qt.callLater(view.measureWords)
        onVideoFailed: (path, message) => view.videoFailed(path, message)
        anchors.fill: parent
        visible: view.kind === "composed"
        elements: view.kind === "composed" ? view.elements : []
        wallMs: view.wallMs
        playVideo: view.playVideo
    }

    // ---- props -----------------------------------------------------------------

    // Lower third: a dark band with an accent bar, the name above the title.
    // Each colour can be chosen per prop (boxColour, accentColour,
    // textColour, titleColour); these are the defaults.
    Rectangle {
        id: lowerThirdBand
        objectName: "lowerThird"
        visible: view.lowerThird !== null
        // Left (default) or right (data "side").
        readonly property bool atRight: view.lowerThird !== null && view.lowerThird.side === "right"
        readonly property var custom: view.layoutOf(view.lowerThird)
        readonly property real fit: view.fitFor(lowerThirdBand, view.lowerThird, atRight ? "bottomRight" : "bottomLeft")
        transformOrigin: custom ? Item.TopLeft : atRight ? Item.BottomRight : Item.BottomLeft
        scale: fit > 0 ? fit : 1
        opacity: fit > 0 ? 1 : 0
        Behavior on scale { NumberAnimation { duration: 200 } }
        Behavior on opacity { NumberAnimation { duration: 200 } }
        // S, M or L (data "size"): everything in it scales; its bottom edge
        // stays where a medium one's is, so a large one grows upwards.
        readonly property real k: (view.lowerThird && view.lowerThird.size === "s" ? 0.8
                                   : view.lowerThird && view.lowerThird.size === "l" ? 1.3 : 1.0) * view.scaleOf(view.lowerThird)
        // Its full-size text (for measuring), and its size now: smaller by
        // the pair's shared scale when shown beside a centre text.
        readonly property int fullName: Math.max(1, Math.round(view.height * k * 0.05))
        readonly property int fullTitle: Math.max(1, Math.round(view.height * k * 0.032))
        readonly property real u: view.height * k * (view.centre !== null && centreBox.withLower ? centreBox.pairScale : 1)
        readonly property real pad: Math.round(u * 0.04)
        x: custom ? view.customX(custom) : atRight ? view.width - view.margin - width : view.margin
        y: custom ? view.customY(custom, height) : Math.round(view.height * 0.895) - height
        // As wide as its words, never past the screen, and beside a centre
        // text shown with it no wider than the room it leaves.
        readonly property real logoRoom: lowerThirdLogo.visible ? lowerThirdLogo.width + pad * 1.2 : 0
        // With a custom place: the width chosen.
        readonly property real maxWidth: custom ? view.customW(custom)
                                         : centreBox.pairedWithLower ? Math.min(view.width - 2 * view.margin, centreBox.lowerRoom)
                                         : view.width - 2 * view.margin
        readonly property real wordsRoom: Math.max(1, maxWidth - 2 * pad - logoRoom)
        width: custom ? maxWidth : Math.min(maxWidth, lowerThirdColumn.implicitWidth + 2 * pad + logoRoom)
        // Next to a centre text on its row, both are as tall as the taller.
        readonly property real naturalHeight: lowerThirdColumn.implicitHeight + Math.round(u * 0.04)
        height: centreBox.pairedWithLower ? Math.max(naturalHeight, centreBox.naturalHeight) : naturalHeight
        color: view.boxFill(view.lowerThird, "#E6171A20")
        radius: centreBox.pairedWithLower ? centreBox.radius : 0 // matched corners beside a centre text
        // Without a logo, a bar on its outer edge (with a logo, the logo takes
        // that place). Its colour: accentColour.
        Rectangle {
            objectName: "lowerThirdAccent"
            visible: !lowerThirdLogo.visible
            width: Math.max(2, Math.round(lowerThirdBand.u * 0.008))
            height: parent.height
            x: lowerThirdBand.atRight ? parent.width - width : 0
            color: view.lowerThird && view.lowerThird.accentColour ? view.lowerThird.accentColour : "#39FF88" // the accent green
        }
        // A logo beside the words (data "logo"), as tall as the words: it
        // follows the lower third's size. At the outer side.
        Image {
            id: lowerThirdLogo
            objectName: "lowerThirdLogo"
            visible: source.toString() !== "" && status === Image.Ready
            source: view.lowerThird && view.lowerThird.logo ? view.lowerThird.logo : ""
            height: lowerThirdColumn.implicitHeight
            width: height * Math.max(0.2, sourceSize.width > 0 ? sourceSize.width / Math.max(1, sourceSize.height) : 1)
            fillMode: Image.PreserveAspectFit
            smooth: true
            mipmap: true
            asynchronous: true
            anchors.verticalCenter: parent.verticalCenter
            x: lowerThirdBand.atRight ? parent.width - lowerThirdBand.pad - width : lowerThirdBand.pad
        }
        Column {
            id: lowerThirdColumn
            x: lowerThirdBand.atRight
               ? lowerThirdBand.pad
               : lowerThirdBand.pad + (lowerThirdLogo.visible ? lowerThirdLogo.width + lowerThirdBand.pad * 1.2 : 0)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Math.round(lowerThirdBand.u * 0.004)
            Text {
                renderTypeQuality: Text.VeryHighRenderTypeQuality
                id: lowerThirdLine1
                objectName: "lowerThirdLine1"
                width: Math.min(implicitWidth, lowerThirdBand.wordsRoom)
                fontSizeMode: Text.HorizontalFit // a long name shrinks a little to fit
                minimumPixelSize: Math.max(1, Math.round(font.pixelSize * 0.6))
                elide: Text.ElideRight
                text: view.lowerThird ? (view.lowerThird.line1 || "") : ""
                color: view.lowerThird && view.lowerThird.textColour ? view.lowerThird.textColour : "white"
                font.family: "Noto Sans"
                font.weight: Font.Bold
                font.pixelSize: Math.max(1, Math.round(lowerThirdBand.u * 0.05))
            }
            Text {
                renderTypeQuality: Text.VeryHighRenderTypeQuality
                id: lowerThirdLine2
                objectName: "lowerThirdLine2"
                width: Math.min(implicitWidth, lowerThirdBand.wordsRoom)
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: Math.max(1, Math.round(font.pixelSize * 0.6))
                elide: Text.ElideRight
                visible: text !== ""
                text: view.lowerThird ? (view.lowerThird.line2 || "") : ""
                color: view.lowerThird && view.lowerThird.titleColour ? view.lowerThird.titleColour : "#F2C38B"
                font.family: "Noto Sans"
                font.pixelSize: Math.max(1, Math.round(lowerThirdBand.u * 0.032))
            }
        }
    }

    // Bug: a logo in a corner, on a plate of its boxColour if it has one.
    Rectangle {
        objectName: "bugBox"
        visible: view.bug !== null && (view.bug.boxColour || "") !== ""
        opacity: bugImage.opacity
        readonly property real pad: Math.round(view.height * 0.012)
        x: bugImage.x - pad
        y: bugImage.y - pad
        width: bugImage.width + 2 * pad
        height: bugImage.height + 2 * pad
        radius: pad
        color: view.bug && view.bug.boxColour ? view.boxFill(view.bug, "transparent") : "transparent"
    }
    AnimatedImage { // a still picture, or a looping GIF
        id: bugImage
        objectName: "bug"
        visible: view.bug !== null
        readonly property var custom: view.layoutOf(view.bug)
        readonly property real fit: view.fitFor(bugImage, view.bug, corner)
        transformOrigin: custom ? Item.TopLeft : view.originOf(corner)
        scale: fit > 0 ? fit : 1
        opacity: fit > 0 ? 1 : 0
        Behavior on scale { NumberAnimation { duration: 200 } }
        Behavior on opacity { NumberAnimation { duration: 200 } }
        readonly property real inset: Math.round(view.height * 0.04)
        readonly property string corner: view.bug ? (view.bug.corner || "topRight") : "topRight"
        // S, M or L: 8, 12 or 18% of the height; one added before sizes
        // keeps its number (a share of the height, 0.12).
        readonly property real share: {
            const size = view.bug ? view.bug.size : undefined
            if (typeof size === "number" && size > 0)
                return size
            return size === "s" ? 0.08 : size === "l" ? 0.18 : 0.12
        }
        readonly property real aspect: Math.max(0.2, sourceSize.width > 0 ? sourceSize.width / Math.max(1, sourceSize.height) : 1)
        // With a custom place its width is the one chosen.
        height: custom ? Math.round(view.customW(custom) / aspect) : Math.round(view.height * share * view.scaleOf(view.bug))
        width: height * aspect
        x: custom ? view.customX(custom) : corner.endsWith("Left") ? inset : view.width - width - inset
        y: custom ? view.customY(custom, height)
           : corner.startsWith("top") ? inset : (view.bottomRowUsed ? Math.min(view.height - inset, view.bottomRowLine) : view.height - inset) - height
        source: view.bug && view.bug.image ? view.bug.image : "" // a file:// URL
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: true
        opacity: 0.9
    }

    // Corner countdown: a plate in a corner with a picture (optional) beside
    // a heading over the time ("Countdown to the New Year", "29d 04:31:09"),
    // counted here from wallMs (the render process's own clock). Sizes are
    // shares of a 16:9 height, so the same on any screen shape; the plate
    // never grows wider than the screen. Colours: boxColour (the plate),
    // titleColour (the heading), textColour (the time).
    Rectangle {
        id: countdownBox
        objectName: "countdownBox"
        visible: view.countdown !== null
        readonly property var custom: view.layoutOf(view.countdown)
        readonly property real fit: view.fitFor(countdownBox, view.countdown, corner)
        transformOrigin: custom ? Item.TopLeft : view.originOf(corner)
        scale: fit > 0 ? fit : 1
        opacity: fit > 0 ? 1 : 0
        Behavior on scale { NumberAnimation { duration: 200 } }
        Behavior on opacity { NumberAnimation { duration: 200 } }
        // Sized as on a 16:9 screen of this width or height, whichever is
        // smaller: on a 5:4 projector it takes the same share of the width.
        readonly property real unit: Math.min(view.height, view.width * 9 / 16)
        readonly property real k: (view.countdown && view.countdown.size === "s" ? 0.75
                                   : view.countdown && view.countdown.size === "l" ? 1.35 : 1.0) * view.scaleOf(view.countdown)
        readonly property real inset: Math.round(countdownBox.unit * 0.04)
        readonly property real pad: Math.round(countdownBox.unit * 0.016 * k)
        readonly property string corner: view.countdown ? (view.countdown.corner || "topRight") : "topRight"
        readonly property bool hasPicture: view.countdown !== null && (view.countdown.image || "") !== ""
        width: custom ? view.customW(custom) : Math.min(view.width - 2 * inset, countdownRow.implicitWidth + 2 * pad)
        height: countdownRow.implicitHeight + 2 * pad
        x: custom ? view.customX(custom) : corner.endsWith("Left") ? inset : view.width - width - inset
        y: custom ? view.customY(custom, height)
           : corner.startsWith("top") ? inset : (view.bottomRowUsed ? Math.min(view.height - inset, view.bottomRowLine) : view.height - inset) - height
        radius: pad
        color: view.boxFill(view.countdown, "#D9171A20")
        Row {
            id: countdownRow
            x: countdownBox.pad
            y: countdownBox.pad
            spacing: countdownBox.hasPicture ? countdownBox.pad : 0
            AnimatedImage { // a still picture, or a looping GIF
                objectName: "countdownImage"
                visible: countdownBox.hasPicture
                // A little shorter than the heading and time, centred beside
                // them; a wide picture is shown smaller, never wider than 1.6x
                // its height (a logo, not a banner).
                height: Math.round(countdownColumn.implicitHeight * 0.8)
                y: Math.round((countdownColumn.implicitHeight - height) / 2)
                width: visible ? height * Math.max(0.2, Math.min(1.6, sourceSize.width > 0 ? sourceSize.width / Math.max(1, sourceSize.height) : 1)) : 0
                source: countdownBox.hasPicture ? view.countdown.image : "" // a file:// URL
                fillMode: Image.PreserveAspectFit
                smooth: true
                mipmap: true
            }
            Column {
                id: countdownColumn
                readonly property real room: (countdownBox.custom ? countdownBox.width : view.width - 2 * countdownBox.inset) - 2 * countdownBox.pad
                                             - (countdownBox.hasPicture ? countdownColumn.implicitHeight * 0.8 * 1.6 + countdownBox.pad : 0)
                spacing: Math.round(countdownBox.unit * 0.004 * countdownBox.k)
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    objectName: "countdownHeading"
                    visible: text !== ""
                    width: Math.min(implicitWidth, Math.max(1, countdownColumn.room))
                    elide: Text.ElideRight
                    text: view.countdown ? (view.countdown.heading || "") : ""
                    color: view.countdown && view.countdown.titleColour ? view.countdown.titleColour : "#F2C38B"
                    font.family: "Noto Sans"
                    font.weight: Font.DemiBold
                    font.pixelSize: Math.max(1, Math.round(countdownBox.unit * 0.032 * countdownBox.k))
                }
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    objectName: "countdownTime"
                    width: Math.min(implicitWidth, Math.max(1, countdownColumn.room))
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: 8
                    text: view.countdown ? TimerText.timerText(view.countdown.timer, view.wallMs) : ""
                    color: view.countdown && view.countdown.textColour ? view.countdown.textColour : "white"
                    font.family: "Noto Sans"
                    font.weight: Font.Bold
                    font.pixelSize: Math.max(1, Math.round(countdownBox.unit * 0.07 * countdownBox.k))
                    font.features: { "tnum": 1 } // digits of equal width: the time does not jitter
                }
            }
        }
    }

    // Centre text: a topic (heading) over some text, in a box centred across
    // the screen, at the top, in the middle or at the bottom. At the bottom
    // it sits above a lower third, corner picture or corner countdown that
    // would be under it (at the top, below a corner one), so they can be up
    // together without covering each other. Colours: boxColour,
    // accentColour (the bar along its top), titleColour (the topic),
    // textColour (the text); boxOpacity as for the others. Sizes are shares
    // of a 16:9 height, as for the corner countdown.
    Rectangle {
        id: centreBox
        objectName: "centreBox"
        visible: view.centre !== null
        // Gets smaller first, kept centred at its edge, then steps aside.
        readonly property string anchor: place + "Centre"
        readonly property var custom: view.layoutOf(view.centre)
        readonly property real fit: view.fitFor(centreBox, view.centre, anchor)
        transformOrigin: custom ? Item.TopLeft : view.originOf(anchor)
        scale: fit > 0 ? fit : 1
        opacity: fit > 0 ? 1 : 0
        Behavior on scale { NumberAnimation { duration: 200 } }
        Behavior on opacity { NumberAnimation { duration: 200 } }
        readonly property real unit: Math.min(view.height, view.width * 9 / 16)
        // With a lower third at the bottom the two are a pair (the user's
        // request): the centre text in the true middle of the screen, both with
        // the same text sizes (topic as the name, text as the title) and the
        // same height, the lower third narrowed beside it (its words shrinking
        // a little if they must). Only when the lower third would be left too
        // little room does the centre text sit above it instead.
        // (Only when both are in their preset places.)
        readonly property bool withLower: place === "bottom" && lowerThirdBand.visible && !custom && !lowerThirdBand.custom
        // Measured at full size: when the pair does not fit side by side, both
        // shrink by the same amount (down to 75%) so nothing is cut short.
        TextMetrics { id: nameAtFull; font.family: "Noto Sans"; font.weight: Font.Bold; font.pixelSize: lowerThirdBand.fullName; text: view.lowerThird ? (view.lowerThird.line1 || "") : "" }
        TextMetrics { id: titleAtFull; font.family: "Noto Sans"; font.pixelSize: lowerThirdBand.fullTitle; text: view.lowerThird ? (view.lowerThird.line2 || "") : "" }
        TextMetrics { id: topicAtFull; font.family: "Noto Sans"; font.weight: Font.Bold; font.pixelSize: lowerThirdBand.fullName; text: view.centre ? (view.centre.heading || "") : "" }
        TextMetrics { id: textAtFull; font.family: "Noto Sans"; font.pixelSize: lowerThirdBand.fullTitle; text: view.centre ? (view.centre.text || "") : "" }
        readonly property real pairScale: {
            if (!withLower)
                return 1
            const pad1 = Math.round(view.height * lowerThirdBand.k * 0.04)
            const wordsH = nameAtFull.height + (titleAtFull.text !== "" ? titleAtFull.height : 0)
            const aspect = lowerThirdLogo.source.toString() !== "" && lowerThirdLogo.sourceSize.height > 0
                         ? lowerThirdLogo.sourceSize.width / lowerThirdLogo.sourceSize.height : 0
            const lowerW = Math.max(nameAtFull.advanceWidth, titleAtFull.advanceWidth) + 2 * pad1
                         + (aspect > 0 ? wordsH * Math.max(0.2, aspect) + pad1 * 1.2 : 0)
            const centreW = Math.min(cap, Math.max(topicAtFull.advanceWidth, textAtFull.advanceWidth) + 2 * pad1)
            const room = view.width / 2 - gap - view.margin
            return Math.max(0.75, Math.min(1, room / Math.max(1, lowerW + centreW / 2)))
        }
        readonly property real ownK: (view.centre && view.centre.size === "s" ? 0.8
                                      : view.centre && view.centre.size === "l" ? 1.3 : 1.0) * view.scaleOf(view.centre)
        readonly property real k: withLower ? lowerThirdBand.k : ownK
        readonly property real inset: Math.round(unit * 0.04)
        readonly property real gap: Math.round(unit * 0.02)
        readonly property real pad: withLower ? lowerThirdBand.pad : Math.round(unit * 0.024 * k)
        readonly property real bar: 0 // no bar along its top (the user's choice)
        readonly property string place: view.centre ? (view.centre.place || "bottom") : "bottom"
        readonly property real cap: Math.min(view.width - 2 * inset, unit * 16 / 9 * 0.62)
        // Room kept clear of a bottom corner prop, on each side of the middle.
        readonly property real clearLeft: {
            let left = inset
            for (const item of [countdownBox, bugImage])
                if (item.visible && item.y > view.height / 2 && item.x + item.width < view.width / 2)
                    left = Math.max(left, item.x + item.width + gap)
            return left
        }
        readonly property real clearRight: {
            let right = view.width - inset
            for (const item of [countdownBox, bugImage])
                if (item.visible && item.y > view.height / 2 && item.x > view.width / 2)
                    right = Math.min(right, item.x - gap)
            return right
        }
        // Without a lower third, at the bottom: centred in the room left by a
        // corner prop.
        readonly property bool sameRow: place === "bottom" && !withLower && clearRight - clearLeft >= unit * 0.3
        readonly property real maxWidth: custom ? view.customW(custom) : withLower ? Math.max(unit * 0.3, Math.min(cap, 2 * (view.width / 2 - clearLeft), 2 * (clearRight - view.width / 2)))
                                       : sameRow ? Math.min(cap, clearRight - clearLeft) : cap
        readonly property real textRoom: Math.max(1, maxWidth - 2 * pad)
        width: custom ? maxWidth : Math.min(maxWidth, Math.max(centreHeading.width, centreText.width) + 2 * pad)
        // The room the lower third has beside it.
        readonly property real lowerRoom: (view.width - width) / 2 - gap - view.margin
        readonly property bool pairedWithLower: visible && withLower && lowerRoom >= unit * 0.2
        readonly property real naturalHeight: centreColumn.implicitHeight + 2 * pad + bar
        height: pairedWithLower ? Math.max(naturalHeight, lowerThirdBand.naturalHeight) : naturalHeight
        x: custom ? view.customX(custom) : pairedWithLower ? Math.round((view.width - width) / 2)
           : sameRow ? Math.round(Math.max(clearLeft, Math.min(clearRight - width, (view.width - width) / 2)))
           : Math.round((view.width - width) / 2)
        // Whether another prop shows across the same columns as this box.
        function across(item) {
            return item.visible && item.x < x + width && x < item.x + item.width
        }
        y: {
            if (custom)
                return view.customY(custom, height)
            if (place === "middle")
                return Math.round((view.height - height) / 2)
            if (place === "top") {
                let top = inset
                for (const item of [countdownBox, bugImage])
                    if (across(item) && item.y < view.height / 2)
                        top = Math.max(top, item.y + item.height + gap)
                return top
            }
            if (pairedWithLower) // bottoms in line with the lower third's
                return Math.round(lowerThirdBand.y + lowerThirdBand.height - height)
            if (sameRow)
                return Math.round(view.height - inset - height)
            let bottom = view.height - inset
            for (const item of [lowerThirdBand, countdownBox, bugImage])
                if (across(item) && item.y > view.height / 2)
                    bottom = Math.min(bottom, item.y - gap)
            return bottom - height
        }
        radius: Math.round(pad / 2)
        color: view.boxFill(view.centre, "#E6171A20")
        clip: true
        Column {
            id: centreColumn
            x: centreBox.pad
            y: centreBox.pairedWithLower ? Math.round((centreBox.height - implicitHeight) / 2) : centreBox.pad + centreBox.bar
            width: centreBox.width - 2 * centreBox.pad
            spacing: centreBox.withLower ? lowerThirdColumn.spacing : Math.round(centreBox.unit * 0.008 * centreBox.k)
            Text {
                renderTypeQuality: Text.VeryHighRenderTypeQuality
                id: centreHeading
                objectName: "centreHeading"
                visible: text !== ""
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(implicitWidth, centreBox.textRoom)
                wrapMode: Text.WordWrap
                maximumLineCount: 2
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignHCenter
                text: view.centre ? (view.centre.heading || "") : ""
                color: view.centre && view.centre.titleColour ? view.centre.titleColour : "#F2C38B"
                font.family: "Noto Sans"
                font.weight: Font.Bold
                font.pixelSize: centreBox.withLower ? lowerThirdLine1.font.pixelSize
                                                    : Math.max(1, Math.round(centreBox.unit * 0.045 * centreBox.k))
            }
            Text {
                renderTypeQuality: Text.VeryHighRenderTypeQuality
                id: centreText
                objectName: "centreText"
                visible: text !== ""
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(implicitWidth, centreBox.textRoom)
                wrapMode: Text.WordWrap
                maximumLineCount: 6
                elide: Text.ElideRight
                horizontalAlignment: Text.AlignHCenter
                lineHeight: 1.15
                text: view.centre ? (view.centre.text || "") : ""
                color: view.centre && view.centre.textColour ? view.centre.textColour : "white"
                font.family: "Noto Sans"
                font.pixelSize: centreBox.withLower ? lowerThirdLine2.font.pixelSize
                                                    : Math.max(1, Math.round(centreBox.unit * 0.034 * centreBox.k))
            }
        }
    }

    // ---- timers ---------------------------------------------------------------

    Rectangle {
        visible: view.kind === "timer" && view.isMessage
        width: view.width
        height: Math.round(view.height * 0.12)
        color: "#B3000000"
    }
    Text {
        renderTypeQuality: Text.VeryHighRenderTypeQuality
        objectName: "timerBanner"
        visible: view.kind === "timer" && view.isMessage
        x: view.margin
        width: view.width - 2 * view.margin
        height: Math.round(view.height * 0.12)
        text: view.kind === "timer" ? (view.text !== "" ? view.text + "   " + view.timerText : view.timerText) : ""
        color: "white"
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        fontSizeMode: Text.Fit
        minimumPixelSize: view.shrinkLimit(font.pixelSize, view.textFloor)
        font.family: "Noto Sans"
        font.pixelSize: Math.max(12, Math.round(view.height * 0.06))
        font.weight: Font.DemiBold
        font.features: { "tnum": 1 } // digits of equal width: the time does not jitter
    }
    Column {
        visible: view.kind === "timer" && !view.isMessage
        anchors.centerIn: parent
        width: view.width - 2 * view.margin
        spacing: Math.round(view.height * 0.02)
        Text {
            renderTypeQuality: Text.VeryHighRenderTypeQuality
            width: parent.width
            visible: text !== ""
            text: view.kind === "timer" ? view.text : ""
            color: "white"
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            font.family: "Noto Sans"
            font.weight: Font.DemiBold
            font.pixelSize: Math.max(10, Math.round(view.height * 0.07))
            style: Text.Outline
            styleColor: "#80000000"
        }
        Text {
            renderTypeQuality: Text.VeryHighRenderTypeQuality
            objectName: "timerText"
            width: parent.width
            text: view.kind === "timer" ? view.timerText : ""
            color: "white"
            horizontalAlignment: Text.AlignHCenter
            font.family: "Noto Sans"
            font.weight: Font.Bold
            font.pixelSize: Math.max(12, Math.round(view.height * 0.24))
            font.features: { "tnum": 1 }
            style: Text.Outline
            styleColor: "#80000000"
        }
    }

    // ---- themed text ---------------------------------------------------------

    Item {
        id: themedText
        anchors.fill: parent
        visible: view.themed

        readonly property var s: view.themed ? view.style : ({})
        readonly property var area: s.safeArea !== undefined ? s.safeArea : ({ x: 0.05, y: 0.05, w: 0.9, h: 0.9 })
        readonly property rect safe: Qt.rect(area.x * view.width, area.y * view.height,
                                             area.w * view.width, area.h * view.height)
        readonly property bool hasFooter: view.footer !== "" && s.footerPosition !== "none"
        readonly property real footerHeight: hasFooter ? Math.ceil((s.footerSize || 28) * 1.6 * view.unit) : 0
        readonly property real gap: hasFooter ? Math.ceil((s.footerSize || 28) * 0.5 * view.unit) : 0
        readonly property bool footerAbove: s.footerPosition === "above"
        readonly property rect bodyRect: Qt.rect(safe.x, footerAbove ? safe.y + footerHeight + gap : safe.y,
                                             safe.width, safe.height - footerHeight - gap)
        readonly property real shadowOffset: Math.max(1, Math.round(3 * view.unit))
        // A footer that follows the words sits just under (or over) them,
        // where the words are drawn in the body (by the theme's vertical
        // alignment), instead of at the edge of the safe area.
        readonly property bool follows: hasFooter && s.footerFollowsText === true
        readonly property real wordsHeight: Math.min(bodyRect.height, body.contentHeight)
        readonly property real wordsTop: {
            const v = s.valign || "middle"
            const room = bodyRect.height - wordsHeight
            return bodyRect.y + (v === "top" ? 0 : v === "bottom" ? room : room / 2)
        }

        // Keeping the words readable (style "readable": off, help, auto).
        // Contrast as in WCAG: at least 4.5 to 1. "auto" picks white or
        // near-black words, whichever stands out more; a soft band goes
        // behind the words when they still stand out too little or the
        // background is busy. The band comes on below 4.5 (or busy over 0.18)
        // and goes only above 5.5 (and busy under 0.12), so it never flickers.
        readonly property string readable: s.readable || "help"
        readonly property bool measuring: readable !== "off" && view.backdropLuma >= 0
        function lum(c) {
            const f = v => v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4)
            return 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b)
        }
        function contrast(a, b) { return (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05) }
        readonly property color chosenColour: s.colour || "white"
        readonly property color wordsColour: readable === "auto" && view.backdropLuma >= 0
                                             ? (contrast(1, view.backdropLuma) >= contrast(lum(Qt.color("#111111")), view.backdropLuma)
                                                ? "#FFFFFF" : "#111111")
                                             : chosenColour
        readonly property real wordsContrast: contrast(lum(wordsColour), Math.max(0, view.backdropLuma))
        property bool bandOn: false
        function judge() {
            if (!measuring) {
                bandOn = false
                return
            }
            if (!bandOn && (wordsContrast < 4.5 || view.backdropBusy > 0.18))
                bandOn = true
            else if (bandOn && wordsContrast > 5.5 && view.backdropBusy < 0.12)
                bandOn = false
        }
        onWordsContrastChanged: judge()
        onMeasuringChanged: judge()
        Connections {
            target: view
            function onBackdropBusyChanged() { themedText.judge() }
        }
        Rectangle {
            objectName: "readableBand"
            readonly property real pad: Math.round(24 * view.unit)
            x: themedText.bodyRect.x - pad
            y: themedText.wordsTop - pad
            width: themedText.bodyRect.width + 2 * pad
            height: themedText.wordsHeight + 2 * pad
            radius: Math.round(16 * view.unit)
            // Light words: a dark band; dark words: a light one.
            color: themedText.lum(themedText.wordsColour) > 0.4 ? "black" : "white"
            // Only on a busy picture (fireworks, crowds): the halo does the rest.
            opacity: themedText.bandOn && view.backdropBusy > 0.22 ? 0.45 : 0
            visible: opacity > 0
            Behavior on opacity { enabled: view.backdropMoving; NumberAnimation { duration: 500 } }
        }

        // A thick outline (halo) round every letter, as EasyWorship draws
        // words over video: the theme's outline (Thin 2, Thick 4 px at 1080p),
        // or 3 px when the words would be hard to read (Help, Choose for me).
        // Eight copies of the words, offset in a ring, in the outline colour.
        readonly property real haloWidth: (s.outline || 0) > 0 ? Math.max(1, s.outline * view.unit * 1.5)
                                          : bandOn ? Math.max(1, 3 * view.unit * 1.5) : 0
        Repeater {
            model: themedText.haloWidth > 0 ? 8 : 0
            delegate: Text {
                required property int index
                objectName: index === 0 ? "readableHalo" : ""
                renderTypeQuality: Text.VeryHighRenderTypeQuality
                readonly property real angle: index * Math.PI / 4
                x: body.x + Math.round(Math.cos(angle) * themedText.haloWidth)
                y: body.y + Math.round(Math.sin(angle) * themedText.haloWidth)
                width: body.width
                height: body.height
                text: view.emphasised ? SlideLayout.emphasised(view.text, view.emphasis, false) : body.text
                textFormat: body.textFormat
                color: (themedText.s.outline || 0) > 0 ? (themedText.s.outlineColour || "black")
                       : themedText.lum(themedText.wordsColour) > 0.4 ? "black" : "white"
                font: body.font
                wrapMode: body.wrapMode
                horizontalAlignment: body.horizontalAlignment
                verticalAlignment: body.verticalAlignment
                fontSizeMode: body.fontSizeMode
                minimumPixelSize: body.minimumPixelSize
                lineHeight: body.lineHeight
            }
        }

        // Shadow: the same text, dark and offset, behind the body.
        Text {
            renderTypeQuality: Text.VeryHighRenderTypeQuality
            visible: themedText.s.shadow === true || themedText.bandOn
            x: body.x + themedText.shadowOffset
            y: body.y + themedText.shadowOffset
            width: body.width
            height: body.height
            // Bold and underline as the words (they change the shape), no colours.
            text: view.emphasised ? SlideLayout.emphasised(view.text, view.emphasis, false) : body.text
            textFormat: body.textFormat
            color: "#99000000"
            font: body.font
            wrapMode: body.wrapMode
            horizontalAlignment: body.horizontalAlignment
            verticalAlignment: body.verticalAlignment
            fontSizeMode: body.fontSizeMode
            minimumPixelSize: body.minimumPixelSize
            lineHeight: body.lineHeight
        }

        Text {
            renderTypeQuality: Text.VeryHighRenderTypeQuality
            id: body
            objectName: "bodyText"
            onContentHeightChanged: Qt.callLater(view.measureWords)
            onContentWidthChanged: Qt.callLater(view.measureWords)
            x: themedText.bodyRect.x
            y: themedText.bodyRect.y
            width: themedText.bodyRect.width
            height: themedText.bodyRect.height
            text: !view.themed ? "" : view.emphasised ? SlideLayout.emphasised(view.text, view.emphasis) : view.text
            textFormat: view.themed && view.emphasised ? Text.StyledText : Text.PlainText
            color: themedText.wordsColour
            Behavior on color { enabled: themedText.readable === "auto"; ColorAnimation { duration: 500 } }
            // A theme's font this PC lacks (a theme from another PC): Noto Sans.
            font.family: view.installed(themedText.s.font) ? themedText.s.font : "Noto Sans"
            font.weight: themedText.s.weight || 600
            font.italic: themedText.s.italic === true
            font.capitalization: themedText.s.uppercase === true ? Font.AllUppercase : Font.MixedCase
            font.pixelSize: Math.max(1, Math.round((themedText.s.size || 72) * view.unit))
            wrapMode: Text.WrapAtWordBoundaryOrAnywhere
            horizontalAlignment: view.hAlign(themedText.s.align)
            verticalAlignment: view.vAlign(themedText.s.valign)
            // The size was fitted in advance; this only shrinks text that would
            // still overflow (e.g. a different output shape).
            fontSizeMode: Text.Fit
            minimumPixelSize: view.shrinkLimit(font.pixelSize, Math.max((themedText.s.minSize || 36) * 0.8, view.bodyFloor))
            lineHeight: themedText.s.lineHeight || 1.2
            style: (themedText.s.outline || 0) > 0 ? Text.Outline : Text.Normal
            styleColor: themedText.s.outlineColour || "black"
        }

        Text {
            renderTypeQuality: Text.VeryHighRenderTypeQuality
            id: footerText
            objectName: "footerText"
            visible: themedText.hasFooter
            onContentHeightChanged: Qt.callLater(view.measureWords)
            onYChanged: Qt.callLater(view.measureWords)
            x: themedText.safe.x
            y: themedText.follows ? (themedText.footerAbove ? themedText.wordsTop - themedText.gap - themedText.footerHeight
                                                            : themedText.wordsTop + themedText.wordsHeight + themedText.gap)
                                  : themedText.footerAbove ? themedText.safe.y : themedText.safe.y + themedText.safe.height - themedText.footerHeight
            width: themedText.safe.width
            height: themedText.footerHeight
            text: view.footer
            color: themedText.s.footerColour || "#F2C38B"
            font.family: body.font.family
            font.weight: Font.DemiBold
            font.pixelSize: Math.max(1, Math.round((themedText.s.footerSize || 28) * view.unit))
            horizontalAlignment: body.horizontalAlignment
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            fontSizeMode: Text.HorizontalFit
            minimumPixelSize: view.shrinkLimit(font.pixelSize, Math.max((themedText.s.footerSize || 28) * 0.6, view.textFloor))
            style: body.style
            styleColor: body.styleColor
        }
    }

    // Full screen (props, v17): the sermon (topic, very bold and largest,
    // then its text) and then the minister (logo, name in bold, title),
    // centred over the whole picture. A scrim darkens what is behind (the
    // centre text's box colour, black by default, at its see-through or 55%,
    // never above 85%) so the words read over a busy video, which still
    // shows through. Sizes are shares of a 16:9 height (min(h, w x 9/16)),
    // as for the other props; long words wrap, and the whole card shrinks to
    // stay on the screen. It never steps aside: it is deliberately full screen.
    Rectangle {
        id: fullScreenScrim
        objectName: "fullScreenScrim"
        visible: view.fullScreen !== null
        anchors.fill: parent
        readonly property color base: Qt.color(view.fullScreen && view.fullScreen.boxColour ? view.fullScreen.boxColour : "black")
        readonly property real amount: view.fullScreen && view.fullScreen.boxOpacity
                                       ? Math.min(85, view.fullScreen.boxOpacity) / 100 : 0.55
        color: Qt.rgba(base.r, base.g, base.b, amount)
    }
    Column {
        id: fullScreenCard
        objectName: "fullScreenCard"
        visible: view.fullScreen !== null
        readonly property real u: Math.min(view.height, view.width * 9 / 16)
        anchors.centerIn: parent
        width: Math.round(view.width * 0.84)
        spacing: Math.round(u * 0.012)
        // Never off the screen: the whole card shrinks to fit its height.
        scale: Math.min(1, view.height * 0.9 / Math.max(1, implicitHeight))
        Text {
            renderTypeQuality: Text.VeryHighRenderTypeQuality
            objectName: "fullScreenHeading"
            width: parent.width
            visible: text !== ""
            text: view.fullScreen ? (view.fullScreen.heading || "") : ""
            color: view.fullScreen && view.fullScreen.titleColour ? view.fullScreen.titleColour : "white"
            font.family: "Noto Sans"
            font.weight: Font.Black
            font.pixelSize: Math.max(1, Math.round(fullScreenCard.u * 0.095))
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            maximumLineCount: 3
            elide: Text.ElideRight
        }
        Text {
            renderTypeQuality: Text.VeryHighRenderTypeQuality
            objectName: "fullScreenText"
            width: parent.width
            visible: text !== ""
            text: view.fullScreen ? (view.fullScreen.text || "") : ""
            color: view.fullScreen && view.fullScreen.textColour ? view.fullScreen.textColour : "#F2C38B"
            font.family: "Noto Sans"
            font.weight: Font.DemiBold
            font.pixelSize: Math.max(1, Math.round(fullScreenCard.u * 0.055))
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            maximumLineCount: 4
            elide: Text.ElideRight
        }
        // Room between the sermon and the minister (no rule).
        Item { width: 1; height: Math.round(fullScreenCard.u * 0.07) }
        Image {
            objectName: "fullScreenLogo"
            anchors.horizontalCenter: parent.horizontalCenter
            visible: false // no logo on the full-screen card (the user's choice)
            source: view.fullScreen && view.fullScreen.logo ? view.fullScreen.logo : ""
            height: visible ? Math.round(fullScreenCard.u * 0.11) : 0
            width: height * Math.min(3, Math.max(0.2, sourceSize.width > 0 ? sourceSize.width / Math.max(1, sourceSize.height) : 1))
            fillMode: Image.PreserveAspectFit
            smooth: true
            mipmap: true
        }
        Text {
            renderTypeQuality: Text.VeryHighRenderTypeQuality
            objectName: "fullScreenName"
            width: parent.width
            visible: text !== ""
            text: view.fullScreen ? (view.fullScreen.line1 || "") : ""
            color: view.fullScreen && view.fullScreen.nameColour ? view.fullScreen.nameColour : "white"
            font.family: "Noto Sans"
            font.weight: Font.Bold
            font.pixelSize: Math.max(1, Math.round(fullScreenCard.u * 0.065))
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        Text {
            renderTypeQuality: Text.VeryHighRenderTypeQuality
            objectName: "fullScreenTitle"
            width: parent.width
            visible: text !== ""
            text: view.fullScreen ? (view.fullScreen.line2 || "") : ""
            color: view.fullScreen && view.fullScreen.roleColour ? view.fullScreen.roleColour : "#F2C38B"
            font.family: "Noto Sans"
            font.pixelSize: Math.max(1, Math.round(fullScreenCard.u * 0.045))
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            maximumLineCount: 2
            elide: Text.ElideRight
        }
    }
}
