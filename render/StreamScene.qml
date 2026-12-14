import QtQuick

// The stream output (batch 15): only the Slide and Props layers, on
// transparency, for streaming software and switchers (NDI, or key and fill).
// Rendered off screen by the stream renderer; Black takes everything away
// (to full transparency), Logo does not apply.
//
// With "Lyrics as lower third" on (2026-12-14), a song or scripture text goes
// out as a band at the bottom (or top) of the picture, the words in the
// Stream lower third theme, one or two lines at a time, see-through above
// and around it; the main output still shows the whole slide.
Item {
    id: root

    required property QtObject scene

    readonly property var lyrics: scene.lyrics
    readonly property bool lyricsOn: !!lyrics.on
    readonly property QtObject slideLayer: {
        const layers = scene.layers
        for (let i = 0; i < layers.length; ++i)
            if (layers[i].name === "slide")
                return layers[i]
        return null
    }
    readonly property QtObject slideNow: slideLayer ? slideLayer.current : null
    // Only plain text goes to the band; composed slides (side by side, a
    // card) and the rest stay as they are.
    readonly property bool bandMode: lyricsOn && slideNow !== null && (slideNow.kind === "text" || slideNow.kind === "empty")
    readonly property var themeStyle: lyrics.style ? lyrics.style : ({})
    readonly property real unit: height / 1080
    readonly property int bandSize: lyrics.size ? lyrics.size : 44
    readonly property bool wantsFooter: !!lyrics.showFooter && slideNow !== null && slideNow.footer !== ""
    readonly property var parts: bandMode && slideNow.kind === "text" ? scene.lowerThirdParts(slideNow.text, themeStyle, bandSize) : []
    readonly property color bandRgb: Qt.color(lyrics.bandColour ? lyrics.bandColour : "#000000")
    // Parts follow one another every few seconds and stop on the last.
    readonly property int partIndex: {
        if (parts.length < 2 || slideNow === null)
            return 0
        const elapsed = Math.max(0, scene.frameMs - slideNow.shownMs)
        return Math.min(parts.length - 1, Math.floor(elapsed / 4000))
    }

    LayerStack {
        anchors.fill: parent
        scene: root.scene
        include: root.bandMode ? ["props"] : ["slide", "props"]
        opacity: 1.0 - root.scene.blackLevel
    }

    Rectangle {
        id: band
        objectName: "streamLyricsBand"
        visible: root.bandMode && root.parts.length > 0
        opacity: 1.0 - root.scene.blackLevel
        width: parent.width
        height: root.scene.lowerThirdBandHeight(root.themeStyle, root.bandSize, root.wantsFooter) * root.unit
        y: root.lyrics.position === "top" ? 0 : parent.height - height
        color: Qt.rgba(root.bandRgb.r, root.bandRgb.g, root.bandRgb.b,
                       root.lyrics.bandOpacity !== undefined ? root.lyrics.bandOpacity : 0.6)

        Column {
            anchors.verticalCenter: parent.verticalCenter
            x: parent.width * 0.05
            width: parent.width * 0.9
            spacing: root.bandSize * 0.15 * root.unit

            Text {
                objectName: "streamLyricsText"
                width: parent.width
                text: root.parts.length > 0 ? root.parts[root.partIndex] : ""
                wrapMode: Text.Wrap
                font.family: root.themeStyle.font ? root.themeStyle.font : "Noto Sans"
                font.weight: root.themeStyle.weight ? root.themeStyle.weight : 600
                font.italic: !!root.themeStyle.italic
                font.capitalization: root.themeStyle.uppercase ? Font.AllUppercase : Font.MixedCase
                font.pixelSize: Math.max(1, root.bandSize * root.unit)
                lineHeight: root.themeStyle.lineHeight ? root.themeStyle.lineHeight : 1.2
                lineHeightMode: Text.ProportionalHeight
                color: root.themeStyle.colour ? root.themeStyle.colour : "#ffffff"
                horizontalAlignment: root.themeStyle.align === "left" ? Text.AlignLeft
                                     : root.themeStyle.align === "right" ? Text.AlignRight : Text.AlignHCenter
                style: root.themeStyle.outline > 0 ? Text.Outline : Text.Normal
                styleColor: root.themeStyle.outlineColour ? root.themeStyle.outlineColour : "#000000"
            }
            Text {
                objectName: "streamLyricsFooter"
                visible: root.wantsFooter
                width: parent.width
                text: root.wantsFooter ? root.slideNow.footer : ""
                elide: Text.ElideRight
                font.family: root.themeStyle.font ? root.themeStyle.font : "Noto Sans"
                font.pixelSize: Math.max(1, root.bandSize * 0.6 * root.unit)
                color: root.themeStyle.footerColour ? root.themeStyle.footerColour : "#C9CED6"
                horizontalAlignment: root.themeStyle.align === "left" ? Text.AlignLeft
                                     : root.themeStyle.align === "right" ? Text.AlignRight : Text.AlignHCenter
            }
        }
    }
}
