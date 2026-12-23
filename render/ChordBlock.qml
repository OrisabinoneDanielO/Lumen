import QtQuick

// Lines of words with chords drawn above the syllable they fall on (the
// stage display, for the band). The chords are placed by measuring the words
// before them, so any font works; a chord that would run into the one before
// it moves right. The size shrinks to fit the box.
//
// lines: [{text, chords: [{at, name}]}] (at: character index in text).
Item {
    id: root

    property var lines: []
    property real basePixelSize: 54
    property int weight: Font.Bold
    property color textColor: "#FFFFFF"
    property color chordColor: "#F2C38B"
    property real lineSpacing: 1.2
    property real unit: 1
    // The words as ChordPro ("[G]Amazing [C]grace"), for tests and tools.
    readonly property string text: {
        const out = []
        for (const line of lines || []) {
            let s = ""
            let from = 0
            for (const c of line.chords || []) {
                s += line.text.substring(from, c.at) + "[" + c.name + "]"
                from = c.at
            }
            out.push(s + line.text.substring(from))
        }
        return out.join("\n")
    }

    readonly property real chordRatio: 0.62
    readonly property real rowHeight: basePixelSize * (chordRatio * 1.15 + lineSpacing)
    readonly property real naturalWidth: {
        let w = 1
        for (const line of lines || []) {
            let lw = base.advanceWidth(line.text)
            for (const c of line.chords || [])
                lw = Math.max(lw, base.advanceWidth(line.text.substring(0, c.at)) + baseChord.advanceWidth(c.name))
            w = Math.max(w, lw)
        }
        return w
    }
    readonly property real scale: Math.max(0.2, Math.min(1, width / naturalWidth,
                                                         height / Math.max(1, rowHeight * (lines || []).length)))
    readonly property real pixelSize: basePixelSize * scale

    FontMetrics {
        id: base
        font.family: "Inter"
        font.pixelSize: root.basePixelSize
        font.weight: root.weight
    }
    FontMetrics {
        id: baseChord
        font.family: "Inter"
        font.pixelSize: root.basePixelSize * root.chordRatio
        font.weight: Font.Bold
    }

    // Where each chord of a line starts (x), after keeping them apart.
    function positions(line) {
        const out = []
        let free = 0
        for (const c of line.chords || []) {
            let x = base.advanceWidth(line.text.substring(0, c.at)) * scale
            if (x < free)
                x = free
            out.push(x)
            free = x + baseChord.advanceWidth(c.name) * scale + basePixelSize * scale * 0.3
        }
        return out
    }

    Column {
        Repeater {
            model: root.lines || []
            delegate: Item {
                id: row
                required property var modelData
                readonly property var xs: root.positions(modelData)
                width: root.width
                height: root.rowHeight * root.scale
                Repeater {
                    model: row.modelData.chords || []
                    delegate: Text {
                        required property var modelData
                        required property int index
                        renderTypeQuality: Text.VeryHighRenderTypeQuality
                        x: row.xs[index] || 0
                        y: 0
                        text: modelData.name
                        color: root.chordColor
                        font.family: "Inter"
                        font.pixelSize: root.pixelSize * root.chordRatio
                        font.weight: Font.Bold
                    }
                }
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    y: root.pixelSize * root.chordRatio * 1.15
                    text: row.modelData.text
                    color: root.textColor
                    font.family: "Inter"
                    font.pixelSize: root.pixelSize
                    font.weight: root.weight
                    wrapMode: Text.NoWrap
                }
            }
        }
    }
}
