import QtQuick
import QtQuick.Layouts

// Right column: Preview (what Space sends next) and Live (what is on the
// Slide layer), transport buttons, the layer stack, and transition and
// message controls.
Rectangle {
    id: root

    required property QtObject controller
    // Props, for Move & resize (may be null): while arranging, the Preview
    // frame shows the live slide with the props over it, to drag into place.
    property QtObject propsController: null
    // Classic layout: only the Live half (no Preview frame), with the frame
    // large, "Slide N of M" and "Next: ..." under it. Every Live control stays.
    property bool liveOnly: false
    readonly property int slideCount: root.controller.slides ? root.controller.slides.count : 0
    readonly property int slideNumber: root.controller.liveSlide >= 0 ? root.controller.liveSlide + 1 : 0
    readonly property bool arranging: propsController !== null && propsController.arranging
    onArrangingChanged: if (arranging) arranger.begin()
    function cancelArrange() { arranger.cancel() }
    readonly property string transitionName: {
        const list = root.controller.transitions
        for (let i = 0; i < list.length; ++i)
            if (list[i].key === root.controller.transition)
                return list[i].name
        return qsTr("Cut")
    }

    // Preview, Live, the Previous / Next buttons and the Transition row always
    // fit: the two frames shrink to the room left (about 210 px of labels,
    // gaps, buttons and the transition row); the layers scroll below them.
    // (Glass: the Previous/Next capsule takes 8 px more.)
    // Classic: the Live frame takes what the rows around it leave (measured, not
    // guessed), from 200 px wide up to the panel's width; a video's transport,
    // notes or the loop row make it smaller before anything scrolls.
    // The height a column's rows take, its picture apart.
    function chromeOf(rows, frame) {
        let total = 0, n = 0
        const kids = rows.children
        for (let i = 0; i < kids.length; ++i) {
            const kid = kids[i]
            if (kid === frame || !kid.visible)
                continue
            total += kid.height
            ++n
        }
        return total + rows.spacing * n
    }
    readonly property real liveChrome: chromeOf(liveColumn, liveFrame)
    // Standard: the two pictures take half the room each; when more rows show
    // (a video's transport, notes, the loop), Live gives up height first,
    // then Preview, so Transition stays in sight without scrolling.
    // A short panel (a 1024x697 window): tighter gaps and lower buttons, so
    // Transition stays in sight under the smallest pictures.
    readonly property bool cramped: !liveOnly && height < 440
    readonly property real evenWidth: Math.max(160, Math.min(flick.width,
        (root.height - 32 - 210 - (Theme.glass ? 8 : 0)) / 2 * 16 / 9))
    readonly property real frameRoom: flick.height - liveChrome - chromeOf(previewColumn, previewFrame)
                                      - transitionRow.height - 2 * column.spacing
    readonly property real frameWidth: liveOnly
        ? Math.max(200, Math.min(flick.width, (flick.height - liveChrome) * 16 / 9))
        : Math.max(160, Math.min(evenWidth, (frameRoom - evenWidth * 9 / 16) * 16 / 9))
    readonly property real previewFrameWidth: liveOnly ? frameWidth
        : Math.max(160, Math.min(evenWidth, (frameRoom - frameWidth * 9 / 16) * 16 / 9))
    // A button's words, without the "(Space)" where they do not fit with it.
    function wordsFor(metrics, room) {
        return metrics.advanceWidth <= room ? metrics.text : metrics.text.replace(/\s*[(（][^()（）]*[)）]\s*$/, "")
    }
    signal messageRequested()
    // Escape: closes the Transition list (true if it was open).
    readonly property var openMenus: transitionMenu.visible ? [transitionMenu] : []
    function closeMenus() {
        const open = transitionMenu.visible
        transitionMenu.visible = false
        return open
    }
    // An output on another screen than it was given (from the Screens setup).
    property string placementWarning: ""

    color: Theme.panelFill

    // Glass (Plan ▾ → Appearance → Glass): behind everything in the panel.
    Loader {
        anchors.fill: parent
        z: -1
        active: Theme.glass
        sourceComponent: GlassPanel {}
    }

    Rectangle {
        visible: !Theme.glass // glass has its own rim
        width: 1
        height: parent.height
        color: Theme.border
    }

    Flickable {
        id: flick
        anchors.fill: parent
        anchors.margins: root.cramped ? 8 : 16
        anchors.leftMargin: root.cramped ? 9 : 17
        clip: true
        contentHeight: column.height
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: column
            width: parent.width
            spacing: root.cramped ? 6 : 14

            Column {
                id: previewColumn
                width: parent.width
                spacing: 6
                visible: !root.liveOnly

                SectionLabel {
                    visible: !root.arranging
                    text: qsTr("PREVIEW (NEXT)")
                    color: Theme.link
                }
                // Move & resize: Preset place (the chosen prop back to its preset
                // place), Cancel (also Escape) and Done (saves).
                Flow {
                    objectName: "arrangeBar"
                    visible: root.arranging
                    width: parent.width
                    spacing: 6
                    SectionLabel {
                        height: 28
                        verticalAlignment: Text.AlignVCenter
                        text: qsTr("MOVE & RESIZE")
                        color: Theme.link
                    }
                    LButton {
                        size: "small"
                        objectName: "arrangeReset"
                        enabled: arranger.selected !== ""
                        text: qsTr("Preset place")
                        Accessible.name: qsTr("Put the chosen prop back in its preset place")
                        onClicked: arranger.reset()
                    }
                    LButton {
                        size: "small"
                        objectName: "arrangeCancel"
                        text: qsTr("Cancel")
                        onClicked: arranger.cancel()
                    }
                    LButton {
                        size: "small"
                        objectName: "arrangeDone"
                        variant: "primary"
                        text: qsTr("Done")
                        onClicked: arranger.done()
                    }
                }
                SlideFrame {
                    id: previewFrame
                    objectName: "previewFrame"
                    width: root.previewFrameWidth
                    anchors.horizontalCenter: parent.horizontalCenter
                    // While arranging: the live slide, with the props being moved.
                    readonly property bool live: root.arranging
                    text: live ? root.controller.liveText : root.controller.previewText
                    slideStyle: live ? root.controller.liveStyle : root.controller.previewStyle
                    footer: live ? root.controller.liveFooter : root.controller.previewFooter
                    emphasis: live ? root.controller.liveEmphasis : root.controller.previewEmphasis
                    poster: live ? root.controller.livePoster : root.controller.previewPoster
                    timerText: live ? root.controller.liveTimerText : root.controller.previewTimerText
                    elements: live ? root.controller.liveElements : root.controller.previewElements
                    background: live ? root.controller.liveBackground : root.controller.previewBackground
                    backgroundContent: live ? root.controller.liveBackgroundContent : root.controller.previewBackgroundContent
                    props: live ? arranger.scene : null
                    arranging: live
                    frameColor: Theme.next

                    PropsArranger {
                        id: arranger
                        objectName: "propsArranger"
                        z: 10
                        anchors.fill: parent
                        anchors.margins: previewFrame.frameWidth
                        visible: root.arranging
                        enabled: root.arranging
                        props: root.propsController
                        frame: previewFrame
                    }

                    BackgroundDrop {
                        objectName: "previewBackgroundDrop"
                        hint: qsTr("Drop to use as this item's background")
                        onMediaDropped: row => root.controller.setItemBackground(row)
                    }

                    // The next video could not be opened.
                    Rectangle {
                        objectName: "previewProblem"
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 3
                        height: previewProblemText.implicitHeight + 8
                        visible: root.controller.previewProblem !== ""
                        color: Theme.problemBanner
                        LText {
                            id: previewProblemText
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: 6
                            text: root.controller.previewProblem
                            wrapMode: Text.WordWrap
                            elide: Text.ElideNone
                            color: Theme.textOnBanner
                            font.pixelSize: Theme.fontCaption
                        }
                    }
                }
            }

            Column {
                id: liveColumn
                width: parent.width
                spacing: 6

                Item {
                    width: parent.width
                    height: liveTag.height

                    SectionLabel {
                        id: liveTag
                        text: qsTr("LIVE")
                        font.bold: true
                        color: Theme.liveText
                    }
                    // Whether a live video also plays in this frame (a
                    // second, silent copy on this computer) or shows its
                    // poster: off saves work on a slow computer.
                    LText {
                        id: frameVideoToggle
                        objectName: "liveVideoPreviewToggle"
                        function hasVideo(c) {
                            return c !== null && c !== undefined && c.video !== undefined && c.video.toString() !== ""
                        }
                        readonly property bool videoLive: hasVideo(root.controller.liveMediaContent)
                                                          || hasVideo(root.controller.liveBackgroundContent)
                        anchors.left: liveTag.right
                        anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        visible: videoLive
                        text: root.controller.liveVideoPreview ? qsTr("Video here: on") : qsTr("Video here: off")
                        font.pixelSize: Theme.fontCaption
                        color: Theme.textMuted
                        Accessible.role: Accessible.CheckBox
                        Accessible.checked: root.controller.liveVideoPreview
                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -4
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.controller.liveVideoPreview = !root.controller.liveVideoPreview
                        }
                    }
                    LText {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: root.controller.liveLabel
                        font.pixelSize: Theme.fontCaption
                        color: Theme.textMuted
                    }
                }
                SlideFrame {
                    id: liveFrame
                    objectName: root.liveOnly ? "liveOutputFrame" : "liveFrame"
                    width: root.frameWidth
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: root.controller.liveText
                    slideStyle: root.controller.liveStyle
                    footer: root.controller.liveFooter
                    emphasis: root.controller.liveEmphasis
                    poster: root.controller.livePoster
                    timerText: root.controller.liveTimerText
                    elements: root.controller.liveElements
                    background: root.controller.liveBackground
                    // As on the output: the background picture or video, a
                    // full-screen video playing (silent, following the
                    // output's position) and the props over the slide.
                    backgroundContent: root.controller.liveBackgroundContent
                    mediaContent: root.controller.liveMediaContent
                    props: root.controller.liveProps
                    playVideos: root.visible && root.controller.liveVideoPreview
                    videoSync: root.controller.liveVideo
                    videoPositionMs: transport.position
                    videoPlaying: root.controller.liveVideoPlaying
                    frameColor: Theme.live
                    frameWidth: 3

                    BackgroundDrop {
                        objectName: "liveBackgroundDrop"
                        hint: qsTr("Drop to show as the background now")
                        onMediaDropped: row => root.controller.useAsBackground(row)
                    }
                    fontSize: 15
                    bold: true

                    // What the audience really sees over the slide: Black,
                    // the Logo, or nothing at all when the output is off.
                    Rectangle {
                        objectName: root.liveOnly ? "liveOutputOverride" : "liveOverride"
                        anchors.fill: parent
                        anchors.margins: 3
                        visible: root.controller.blackOn || root.controller.logoOn
                        color: Theme.slideBackground
                        LText {
                            anchors.centerIn: parent
                            text: root.controller.blackOn ? qsTr("Black (F7)") : qsTr("Logo (F6)")
                            color: Theme.slideCaption
                            font.pixelSize: 14
                            font.weight: Font.DemiBold
                        }
                    }
                    // A video on the screen that the output could not play.
                    Rectangle {
                        objectName: "liveProblem"
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.margins: 3
                        height: liveProblemText.implicitHeight + 8
                        visible: root.controller.liveProblem !== ""
                        color: Theme.problemBanner
                        LText {
                            id: liveProblemText
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: 6
                            text: root.controller.liveProblem
                            wrapMode: Text.WordWrap
                            elide: Text.ElideNone
                            color: Theme.textOnBanner
                            font.pixelSize: Theme.fontCaption
                        }
                    }
                    // The output is not where it was put.
                    Rectangle {
                        objectName: "livePlacement"
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: 3
                        height: placementText.implicitHeight + 8
                        visible: root.placementWarning !== "" && root.controller.outputConnected
                        color: Theme.warnBackground
                        LText {
                            id: placementText
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.margins: 6
                            text: root.placementWarning + " " + qsTr("See Plan ▾ → Screens…")
                            wrapMode: Text.WordWrap
                            elide: Text.ElideNone
                            color: Theme.warnText
                            font.pixelSize: Theme.fontCaption
                        }
                    }
                    // Live goes to another computer's screen (Share panel).
                    Rectangle {
                        objectName: "liveRemoteScreen"
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: 3
                        height: Math.max(24, remoteText.implicitHeight + 6)
                        visible: root.controller.remoteScreen !== ""
                        // Red while sends are not getting there.
                        color: root.controller.remoteScreenProblem !== "" ? Theme.remoteProblemBanner : Theme.remoteBanner
                        LText {
                            id: remoteText
                            anchors.centerIn: parent
                            width: parent.width - 8
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            text: root.controller.remoteScreenProblem !== ""
                                  ? qsTr("Not reaching %1's screen: %2").arg(root.controller.remoteScreen, root.controller.remoteScreenProblem)
                                  : qsTr("On %1's screen").arg(root.controller.remoteScreen)
                            color: Theme.textOnBanner
                            font.pixelSize: Theme.fontCaption
                        }
                    }
                    Rectangle {
                        objectName: "liveOutputOff"
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: 3
                        height: Math.max(24, outputOffText.implicitHeight + 6)
                        visible: !root.controller.outputConnected && root.controller.remoteScreen === ""
                        color: Theme.warnBackground
                        LText {
                            id: outputOffText
                            anchors.centerIn: parent
                            width: parent.width - 8
                            horizontalAlignment: Text.AlignHCenter
                            wrapMode: Text.WordWrap
                            text: qsTr("Output off: the audience sees nothing")
                            color: Theme.warnText
                            font.pixelSize: Theme.fontCaption
                        }
                    }
                }
                // Classic: where we are in the slides, and what Space sends next.
                LText {
                    objectName: "liveOutputCount"
                    width: parent.width
                    visible: root.liveOnly
                    horizontalAlignment: Text.AlignHCenter
                    text: !root.controller.onAir ? qsTr("Nothing live")
                          : root.slideCount > 0
                          ? qsTr("Slide %1 of %2").arg(root.slideNumber > 0 ? root.slideNumber : "–").arg(root.slideCount)
                          : qsTr("No slides")
                    font.pixelSize: Theme.fontCaption
                    color: Theme.textMuted
                }
                LText {
                    objectName: "liveOutputNextCaption"
                    width: parent.width
                    readonly property string first: root.controller.previewText.split("\n")[0]
                    visible: root.liveOnly && root.controller.previewSlide >= 0
                    elide: Text.ElideRight
                    font.pixelSize: Theme.fontCaption
                    color: Theme.nextText
                    text: qsTr("Next: %1").arg(first !== "" ? first : qsTr("(empty slide)"))
                }
                // The video on the screen: pause or play it, and drag along
                // the bar to jump. Its output reports where it is about
                // once a second; in between the bar moves on its own.
                RowLayout {
                    id: transport
                    objectName: "videoTransport"
                    visible: root.controller.liveVideo
                    width: parent.width
                    spacing: 8
                    property real position: root.controller.liveVideoPositionMs
                    readonly property real duration: root.controller.liveVideoDurationMs
                    Connections {
                        target: root.controller
                        function onVideoPositionChanged() { transport.position = root.controller.liveVideoPositionMs }
                    }
                    Timer {
                        interval: 100
                        repeat: true
                        running: transport.visible && root.controller.liveVideoPlaying && !seekMouse.pressed
                        onTriggered: transport.position = Math.min(transport.duration, transport.position + interval)
                    }
                    function clock(ms) {
                        const s = Math.max(0, Math.floor(ms / 1000))
                        return Math.floor(s / 60) + ":" + String(s % 60).padStart(2, "0")
                    }

                    LButton {
                        objectName: "videoPlayPause"
                        text: root.controller.liveVideoPlaying ? qsTr("Pause") : qsTr("Play")
                        onClicked: root.controller.toggleVideoPlaying()
                    }
                    Item {
                        objectName: "videoSeekBar"
                        Layout.fillWidth: true
                        implicitHeight: 32
                        Accessible.role: Accessible.Slider
                        Accessible.name: qsTr("Video position")
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: parent.width
                            height: 6
                            radius: 3
                            color: Theme.raised
                            Rectangle {
                                width: transport.duration > 0 ? parent.width * Math.min(1, transport.position / transport.duration) : 0
                                height: parent.height
                                radius: 3
                                color: Theme.live
                            }
                        }
                        MouseArea {
                            id: seekMouse
                            anchors.fill: parent
                            cursorShape: Qt.PointingHandCursor
                            preventStealing: true
                            function at(x) { return Math.max(0, Math.min(1, x / width)) * transport.duration }
                            onPressed: mouse => transport.position = at(mouse.x)
                            onPositionChanged: mouse => { if (pressed) transport.position = at(mouse.x) }
                            onReleased: mouse => root.controller.seekVideo(at(mouse.x))
                        }
                    }
                    LText {
                        objectName: "videoTime"
                        text: transport.clock(transport.position) + " / " + transport.clock(transport.duration)
                        font.pixelSize: Theme.fontCaption
                        font.features: { "tnum": 1 }
                        color: Theme.textMuted
                    }
                    VolumeSlider {
                        objectName: "liveVolume"
                        controller: root.controller
                    }
                }
                // Music or another sound on air without a picture: only its volume.
                RowLayout {
                    objectName: "soundRow"
                    visible: root.controller.liveSound && !root.controller.liveVideo
                    width: parent.width
                    spacing: 8
                    LText {
                        text: root.controller.liveLabel
                        font.pixelSize: Theme.fontCaption
                        color: Theme.textMuted
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }
                    VolumeSlider {
                        objectName: "liveVolume"
                        controller: root.controller
                    }
                }
                // Previous / Next: a glass capsule with glass on. They
                // never animate (going live is instant).
                Capsule {
                    objectName: "transportCapsule"
                    width: parent.width
                    fill: true
                    spacing: 8

                    LButton {
                        id: previousButton
                        objectName: root.liveOnly ? "liveOutputPrevious" : "previousSlide"
                        capsule: true
                        pressMotion: false
                        // A third, or as wide as its words need (up to half)
                        // so "Previous (←)" is never cut short.
                        width: Math.min((parent.width - parent.spacing) / 2,
                                        Math.max((parent.width - parent.spacing) / 3,
                                                 previousWords.advanceWidth + 2 * sidePadding))
                        size: root.liveOnly || root.cramped ? "normal" : "large"
                        text: root.wordsFor(previousWords, width - 2 * sidePadding)
                        Accessible.name: previousWords.text
                        TextMetrics {
                            id: previousWords
                            font.family: Theme.fontFamily
                            font.pixelSize: previousButton.fontSize
                            text: qsTr("Previous (←)")
                        }
                        onClicked: root.controller.previous()
                    }
                    LButton {
                        id: nextButton
                        objectName: root.liveOnly ? "liveOutputNext" : "nextSlide"
                        capsule: true
                        pressMotion: false
                        width: parent.width - parent.spacing - previousButton.width
                        size: root.liveOnly || root.cramped ? "normal" : "large"
                        variant: "live"
                        text: root.wordsFor(nextWords, width - 2 * sidePadding)
                        Accessible.name: nextWords.text
                        TextMetrics {
                            id: nextWords
                            font.family: Theme.fontFamily
                            font.pixelSize: nextButton.fontSize
                            font.weight: Font.Bold
                            text: qsTr("Next slide (Space)")
                        }
                        onClicked: root.controller.next()
                    }
                }
                // Classic: Transition, text size and Message in one short row, so
                // they never need scrolling to.
                Flow {
                    id: compactTools
                    objectName: root.liveOnly ? "textSizeRow" : ""
                    visible: root.liveOnly
                    width: parent.width
                    spacing: 6
                    Rectangle {
                        objectName: root.liveOnly ? "transitionBox" : ""
                        width: Math.min(150, Math.max(96, compactTransitionText.implicitWidth + 34))
                        height: 28
                        radius: 6
                        color: compactTransitionArea.containsMouse ? Theme.selected : Theme.raised
                        border.color: transitionMenu.visible ? Theme.accent : Theme.border
                        Accessible.role: Accessible.ComboBox
                        Accessible.name: qsTr("Transition: %1").arg(root.transitionName)
                        LText {
                            id: compactTransitionText
                            anchors.left: parent.left
                            anchors.leftMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            font.pixelSize: Theme.fontCaption
                            text: root.controller.transition === "cut" ? root.transitionName
                                  : qsTr("%1 · %2 s").arg(root.transitionName).arg((root.controller.transitionMs / 1000).toFixed(1))
                        }
                        LText {
                            anchors.right: parent.right
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            text: "▾"
                            color: Theme.textMuted
                        }
                        MouseArea {
                            id: compactTransitionArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: transitionMenu.visible = !transitionMenu.visible
                        }
                    }
                    LButton {
                        size: "small"
                        objectName: root.liveOnly ? "textSmaller" : ""
                        text: qsTr("A−")
                        enabled: root.controller.itemTextScale > 50
                        visible: root.controller.itemTitle !== ""
                        onClicked: root.controller.changeTextSize(-1)
                    }
                    LButton {
                        size: "small"
                        objectName: root.liveOnly ? "textBigger" : ""
                        text: qsTr("A+")
                        fontSize: 13
                        enabled: root.controller.itemTextScale < 200
                        visible: root.controller.itemTitle !== ""
                        onClicked: root.controller.changeTextSize(1)
                    }
                    LButton {
                        size: "small"
                        objectName: root.liveOnly ? "textSizeReset" : ""
                        visible: root.controller.itemTitle !== "" && root.controller.itemTextScale !== 100
                        text: qsTr("%1%").arg(root.controller.itemTextScale)
                        onClicked: root.controller.changeTextSize(0)
                    }
                    LButton {
                        size: "small"
                        objectName: root.liveOnly ? "showMessageButton" : ""
                        text: qsTr("Message")
                        onClicked: root.messageRequested()
                    }
                }
                // The announcement loop on air: how long to the next slide.
                Row {
                    objectName: "liveLoopRow"
                    visible: root.controller.loopRunning
                    spacing: 8
                    LText {
                        objectName: "liveLoopStatus"
                        height: 28
                        verticalAlignment: Text.AlignVCenter
                        text: root.controller.loopStatus
                        font.pixelSize: Theme.fontCaption
                        color: Theme.live
                    }
                    LButton {
                        size: "small"
                        objectName: "liveLoopStop"
                        text: qsTr("Stop loop")
                        onClicked: root.controller.stopLoop()
                    }
                }
                // Private notes on what is live (the slide's and the plan
                // item's): for the operator and the stage display only.
                LText {
                    objectName: "liveNotes"
                    width: parent.width
                    visible: root.controller.liveNotes !== ""
                    text: qsTr("Notes: %1").arg(root.controller.liveNotes)
                    wrapMode: Text.WordWrap
                    elide: Text.ElideNone
                    maximumLineCount: 3
                    font.pixelSize: Theme.fontCaption
                    color: Theme.warnText
                }
                // Text too small or too big for the room: this item's text,
                // a step at a time, live at once; kept with the song.
                Row {
                    objectName: root.liveOnly ? "" : "textSizeRow"
                    spacing: 6
                    visible: !root.liveOnly && root.controller.itemTitle !== ""
                    LText {
                        height: 28
                        verticalAlignment: Text.AlignVCenter
                        text: qsTr("Text size")
                        font.pixelSize: Theme.fontCaption
                        color: Theme.textMuted
                    }
                    LButton {
                        size: "small"
                        objectName: root.liveOnly ? "" : "textSmaller"
                        text: qsTr("A−")
                        enabled: root.controller.itemTextScale > 50
                        onClicked: root.controller.changeTextSize(-1)
                    }
                    LButton {
                        size: "small"
                        objectName: root.liveOnly ? "" : "textBigger"
                        text: qsTr("A+")
                        fontSize: 13
                        enabled: root.controller.itemTextScale < 200
                        onClicked: root.controller.changeTextSize(1)
                    }
                    LButton {
                        size: "small"
                        objectName: root.liveOnly ? "" : "textSizeReset"
                        visible: root.controller.itemTextScale !== 100
                        text: qsTr("%1% · Reset").arg(root.controller.itemTextScale)
                        onClicked: root.controller.changeTextSize(0)
                    }
                }
            }
            // Side by side while the button's words fit, else one under the
            // other (a long translation).
            GridLayout {
                id: transitionRow
                visible: !root.liveOnly
                width: parent.width
                columnSpacing: 8
                rowSpacing: 6
                columns: messageWords.advanceWidth + 16 + columnSpacing + 90 <= width ? 2 : 1
                TextMetrics {
                    id: messageWords
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontCaption
                    text: qsTr("Show message…")
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    spacing: 4

                    LText {
                        visible: !root.cramped // the box names what is chosen
                        text: qsTr("Transition")
                        font.pixelSize: Theme.fontCaption
                        color: Theme.textMuted
                    }
                    Rectangle {
                        objectName: root.liveOnly ? "" : "transitionBox"
                        Layout.fillWidth: true
                        implicitHeight: root.cramped ? Theme.controlNormal : 36
                        radius: 6
                        color: transitionArea.containsMouse ? Theme.selected : Theme.raised
                        border.color: transitionMenu.visible ? Theme.accent : Theme.border
                        Accessible.role: Accessible.ComboBox
                        Accessible.name: qsTr("Transition: %1").arg(root.transitionName)

                        LText {
                            anchors.left: parent.left
                            anchors.leftMargin: 8
                            anchors.right: arrow.left
                            anchors.verticalCenter: parent.verticalCenter
                            text: root.controller.transition === "cut" ? root.transitionName
                                  : qsTr("%1 · %2 s").arg(root.transitionName).arg((root.controller.transitionMs / 1000).toFixed(1))
                        }
                        LText {
                            id: arrow
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            text: "▾"
                            color: Theme.textMuted
                        }
                        MouseArea {
                            id: transitionArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: transitionMenu.visible = !transitionMenu.visible
                        }
                    }
                }
                LButton {
                    objectName: root.liveOnly ? "" : "showMessageButton"
                    // Half the row, or more for longer words (the
                    // Transition box then takes the rest).
                    Layout.fillWidth: transitionRow.columns === 1
                    Layout.preferredWidth: Math.max((transitionRow.width - transitionRow.columnSpacing) / 2,
                                                    messageWords.advanceWidth + 16)
                    Layout.alignment: Qt.AlignBottom
                    text: qsTr("Show message…")
                    onClicked: root.messageRequested()
                }
            }

            Column {
                width: parent.width
                spacing: 4

                SectionLabel {
                    text: qsTr("LAYERS")
                    bottomPadding: 4
                }
                Repeater {
                    model: root.controller.layers
                    delegate: Rectangle {
                        id: layerRow
                        required property var modelData
                        width: parent ? parent.width : 0
                        height: 34
                        radius: 6
                        color: Theme.raised
                        Accessible.role: Accessible.StaticText
                        Accessible.name: modelData.name + ": " + modelData.value

                        LText {
                            anchors.left: parent.left
                            anchors.leftMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            text: layerRow.modelData.name
                        }
                        LText {
                            anchors.right: audioStop.visible ? audioStop.left : parent.right
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.min(implicitWidth, parent.width * 0.6)
                            horizontalAlignment: Text.AlignRight
                            text: layerRow.modelData.value
                            color: layerRow.modelData.active ? Theme.text : Theme.textMuted
                        }
                        // Music beside the slides: stopped here (or Clear All).
                        LButton {
                            size: "small"
                            id: audioStop
                            objectName: layerRow.modelData.key === "audio" ? "audioStop" : ""
                            visible: layerRow.modelData.key === "audio" && layerRow.modelData.active
                            anchors.right: parent.right
                            anchors.rightMargin: 4
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Stop")
                            onClicked: root.controller.clearAudio()
                        }
                        // A camera behind the slides: switched off here (or F1).
                        LButton {
                            size: "small"
                            objectName: layerRow.modelData.key === "background" ? "cameraStop" : ""
                            visible: layerRow.modelData.key === "background" && root.controller.cameraBackground
                            anchors.right: parent.right
                            anchors.rightMargin: 4
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Stop camera")
                            onClicked: root.controller.stopCamera()
                        }
                    }
                }
            }

        }
    }

    // The transitions, and how long they take (opens from the Transition box).
    GlassPopup {
        id: transitionMenu
        objectName: "transitionMenu"
        visible: false
        z: 20
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 16
        height: menuColumn.implicitHeight + 16
        solidRadius: 8
        growFrom: Item.Bottom

        Column {
            id: menuColumn
            anchors.fill: parent
            anchors.margins: 8
            spacing: 2

            // Two columns, so the fifteen kinds fit in a short window.
            Grid {
                id: transitionGrid
                columns: 2
                columnSpacing: 2
                rowSpacing: 2
                width: menuColumn.width
            Repeater {
                model: root.controller.transitions
                delegate: Rectangle {
                    required property var modelData
                    objectName: "transition-" + modelData.key
                    width: (transitionGrid.width - transitionGrid.columnSpacing) / 2
                    height: 34 // long names (French) take two lines
                    radius: 6
                    color: modelData.key === root.controller.transition ? Theme.selected
                           : optionArea.containsMouse ? Theme.raised : "transparent"
                    LText {
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.right: parent.right
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        text: parent.modelData.name
                        font.weight: parent.modelData.key === root.controller.transition ? Font.DemiBold : Font.Normal
                    }
                    MouseArea {
                        id: optionArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.controller.transition = parent.modelData.key
                            if (parent.modelData.key === "cut")
                                transitionMenu.visible = false
                        }
                    }
                }
            }
            }
            Row {
                visible: root.controller.transition !== "cut"
                spacing: 4
                topPadding: 6
                Repeater {
                    model: [{ ms: 300, name: qsTr("Fast") }, { ms: 600, name: qsTr("Normal") }, { ms: 1000, name: qsTr("Slow") }]
                    delegate: LButton {
                        size: "small"
                        required property var modelData
                        objectName: "transitionSpeed-" + modelData.ms
                        text: modelData.name
                        variant: root.controller.transitionMs === modelData.ms ? "primary" : "default"
                        onClicked: {
                            root.controller.transitionMs = modelData.ms
                            transitionMenu.visible = false
                        }
                    }
                }
            }
        }
    }

    // When the column is taller than the window: a thin bar shows it scrolls.
    Rectangle {
        objectName: "previewLiveScroll"
        visible: flick.contentHeight > flick.height + 1
        anchors.right: parent.right
        anchors.rightMargin: 3
        y: flick.y + flick.visibleArea.yPosition * flick.height
        width: 4
        height: Math.max(24, flick.visibleArea.heightRatio * flick.height)
        radius: 2
        color: Theme.border
    }
}
