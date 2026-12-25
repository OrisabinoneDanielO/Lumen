import QtQuick
import Lumen.Slides

// A 16:9 framed picture of what an output shows (Preview or Live), drawn with
// the same SlideContent as the audience output. Empty text means the output
// is clear, shown as black.
Rectangle {
    id: root

    property string text
    property var slideStyle: ({})
    property string footer
    property var emphasis: [] // words emphasised (scripture; see SlideContent)
    property url poster // a picture of the video or image shown
    property string timerText // a countdown slide's timer, e.g. "4:59"
    property var elements: [] // a slide made in the editor (batch 16)
    readonly property bool composed: elements !== null && elements !== undefined && elements.length > 0
    property color background: Theme.slideBackground
    property color frameColor: Theme.border
    property int frameWidth: 2
    property int fontSize: 12   // unthemed text
    property bool bold: false   // unthemed text
    // The layers around the slide, as on the output (the Live frame; see
    // OperatorController::liveBackgroundContent): the Background under
    // everything, a full-screen video on the Media layer, and the Props over
    // the slide. Null: not drawn.
    property var backgroundContent: null
    property var mediaContent: null
    property var props: null
    // Move & resize: props never step aside here.
    property bool arranging: false
    // Where a prop part is drawn, inside the frame's border (null: not shown).
    function propRect(part) {
        const item = propsView.propItem(part)
        return item ? Qt.rect(item.x, item.y, item.width, item.height) : null
    }
    // Videos play here, silent; otherwise their posters show.
    property bool playVideos: false
    // Where the output's video is and whether it plays: this frame's copy
    // follows it, jumping when it drifts more than a second (videoSync).
    property bool videoSync: false
    property real videoPositionMs: 0
    property bool videoPlaying: true
    readonly property bool hasBackground: backgroundContent !== null && backgroundContent !== undefined
                                          && backgroundContent.kind !== undefined && backgroundContent.kind !== "empty"
    readonly property bool hasProps: props !== null && props !== undefined
                                     && (props.lowerThird !== undefined || props.bug !== undefined
                                         || props.countdown !== undefined || props.centre !== undefined
                                         || props.fullScreen !== undefined)
    // A picture or video is behind the words, as on the output.
    readonly property bool behindPicture: hasPoster || (hasBackground && (backgroundContent.kind === "image"
                                                                          || backgroundContent.kind === "video"))
    readonly property bool mediaVideo: playVideos && mediaContent !== null && mediaContent !== undefined
                                       && mediaContent.kind === "video" && mediaContent.video !== undefined
                                       && mediaContent.video.toString() !== ""

    implicitHeight: Math.round(width * 9 / 16)
    radius: 8
    readonly property bool hasPoster: poster.toString() !== ""
    color: (text !== "" || composed) && !hasPoster ? background : Theme.slideBackground
    border.color: frameColor
    border.width: frameWidth
    clip: true

    readonly property bool themed: slideStyle !== null && slideStyle !== undefined && slideStyle.size !== undefined
    // As on the output: a full-screen card from Props hides the slide's words.
    readonly property bool cardUp: hasProps && props !== null && props !== undefined && props.fullScreen !== undefined

    // The Background layer: a colour, a picture or a looping video, cropped
    // to fill as on the output.
    // (Named around it: the content keeps its own name, which marks
    // audience-output text drawn with the output's fonts.)
    Item {
        objectName: "frameBackground"
        anchors.fill: parent
        anchors.margins: root.frameWidth
        visible: root.hasBackground
    SlideContent {
        id: backgroundView
        anchors.fill: parent
        readonly property var c: root.hasBackground ? root.backgroundContent : ({})
        layerName: "background"
        kind: root.hasBackground ? c.kind : "empty"
        colour: c.colour !== undefined ? c.colour : Theme.slideBackground
        image: c.image !== undefined ? c.image : ""
        video: c.video !== undefined ? c.video : ""
        loop: c.loop === true
        trimInMs: c.trimInMs || 0
        trimOutMs: c.trimOutMs || 0
        fit: c.fit || ""
        volume: 0
        playVideo: root.playVideos && c.video !== undefined && c.video.toString() !== ""
    }
    }

    Image {
        objectName: "poster"
        anchors.fill: parent
        anchors.margins: root.frameWidth
        visible: root.hasPoster
        source: root.poster
        // The Media layer's fit (letterboxed unless chosen otherwise).
        readonly property string fit: root.mediaContent && root.mediaContent.fit ? root.mediaContent.fit : ""
        fillMode: fit === "fill" ? Image.PreserveAspectCrop : fit === "stretch" ? Image.Stretch : Image.PreserveAspectFit
        asynchronous: true
    }

    // A full-screen video on the Media layer, playing silently over its
    // poster and kept with the output's position.
    // (Named around it: the content keeps its own name, which marks
    // audience-output text drawn with the output's fonts.)
    Item {
        objectName: "frameMediaVideo"
        anchors.fill: parent
        anchors.margins: root.frameWidth
        visible: root.mediaVideo
    SlideContent {
        id: mediaView
        anchors.fill: parent
        readonly property var c: root.mediaVideo ? root.mediaContent : ({})
        layerName: "media"
        kind: root.mediaVideo ? "video" : "empty"
        video: c.video !== undefined ? c.video : ""
        loop: c.loop === true
        trimInMs: c.trimInMs || 0
        trimOutMs: c.trimOutMs || 0
        fit: c.fit || ""
        volume: 0
        playVideo: root.mediaVideo
        transport: root.mediaVideo // says where it is, about every 250 ms
        property real lastSeekMs: 0
        onVideoPosition: (path, positionMs, durationMs, playing) => {
            if (!root.videoSync)
                return
            if (playing !== root.videoPlaying)
                mediaView.videoCommand(root.videoPlaying ? "play" : "pause", 0)
            // One jump at a time: a seek takes a moment to land.
            if (Math.abs(positionMs - root.videoPositionMs) > 1000 && Date.now() - lastSeekMs > 2000) {
                lastSeekMs = Date.now()
                mediaView.videoCommand("seek", root.videoPositionMs)
            }
        }
    }
    }

    // A slide made in the editor: drawn as on the output (videos as a play
    // sign; clocks and timers ticking).
    SlideContent {
        id: composedView
        backdropPicture: root.behindPicture
        anchors.fill: parent
        anchors.margins: root.frameWidth
        visible: root.composed && !root.cardUp
        kind: root.composed ? "composed" : "empty"
        elements: root.composed ? root.elements : []
        playVideo: false
        layerName: "slide"
        Timer {
            interval: 250
            running: root.composed
            repeat: true
            onTriggered: composedView.wallMs = Date.now()
        }
    }

    SlideContent {
        id: themedView
        backdropPicture: root.behindPicture
        anchors.fill: parent
        anchors.margins: root.frameWidth
        visible: root.themed && !root.composed && !root.cardUp
        kind: root.text !== "" ? "text" : "empty"
        text: root.text
        style: root.slideStyle
        footer: root.footer
        emphasis: root.emphasis
        layerName: "slide"
    }

    LText {
        anchors.fill: parent
        anchors.margins: 12 + root.frameWidth
        visible: !root.themed && !root.composed
        text: root.text
        color: Theme.slideText
        font.pixelSize: root.fontSize
        font.weight: root.bold ? Font.DemiBold : Font.Normal
        lineHeight: 1.35
        wrapMode: Text.WordWrap
        elide: Text.ElideNone
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
    }

    // The Props layer over the slide: lower third, corner picture and
    // corner countdown.
    Item {
        objectName: "frameProps"
        anchors.fill: parent
        anchors.margins: root.frameWidth
        visible: root.hasProps
    SlideContent {
        id: propsView
        anchors.fill: parent
        layerName: "props"
        // As on the output: a prop that would cover the words steps aside
        // (not while Move & resize lays them out: all show, full size).
        avoid: root.arranging ? [] : root.composed ? composedView.wordsAreas : root.themed ? themedView.wordsAreas : []
        kind: root.hasProps ? "prop" : "empty"
        prop: root.hasProps ? root.props : ({})
        // A corner countdown ticks here as on the output.
        Timer {
            interval: 250
            running: root.hasProps && root.props.countdown !== undefined
            repeat: true
            triggeredOnStart: true
            onTriggered: propsView.wallMs = Date.now()
        }
    }
    }

    // A countdown slide: its time, large, under the text.
    LText {
        objectName: "frameTimer"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Math.round(parent.height * 0.08)
        visible: root.timerText !== ""
        text: root.timerText
        color: Theme.slideText
        font.pixelSize: Math.round(parent.height * 0.22)
        font.weight: Font.Bold
        font.features: { "tnum": 1 }
    }
}
