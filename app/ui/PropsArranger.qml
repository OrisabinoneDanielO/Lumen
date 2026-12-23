import QtQuick

// Move & resize (0.3.1): laid over the Preview frame while the props
// controller is arranging. The props (those up, else the first of each kind)
// are drawn over the slide; drag one to move it, drag its corner handle to
// resize it. Edges snap to the middle lines, the screen's edges and the 5%
// safe margin, with a guide line showing. Done saves the places (shares of
// the output, so the same on every screen), Reset puts the chosen prop back
// in its preset place, Cancel (or Escape) leaves everything as it was.
Item {
    id: arranger

    required property QtObject props
    required property Item frame // the SlideFrame drawn under this

    // The parts as they were when Move & resize began ({lowerThird: {...}}).
    property var parts: ({})
    // What has changed: part -> {x, y, w, scale}, or {reset: true}.
    property var edits: ({})
    property string selected: ""
    // The snapped guide lines (shares of the output; -1: none).
    property real guideX: -1
    property real guideY: -1
    // Bumped when the drawn props may have moved, to measure them again.
    property int revision: 0

    readonly property var partNames: ["lowerThird", "centre", "bug", "countdown"]
    // The parts with the edits so far: what the frame draws.
    readonly property var scene: {
        const out = {}
        for (const name of partNames) {
            if (!parts[name])
                continue
            const part = Object.assign({}, parts[name])
            const e = edits[name]
            if (e && e.reset) {
                delete part.layout
            } else if (e) {
                part.layout = { x: e.x, y: e.y, w: e.w }
                part.scale = e.scale
            }
            out[name] = part
        }
        return out
    }
    onSceneChanged: Qt.callLater(remeasure)
    onWidthChanged: Qt.callLater(remeasure)
    onHeightChanged: Qt.callLater(remeasure)
    function remeasure() { revision++ }

    function begin() {
        parts = props.arrangeParts()
        edits = ({})
        selected = ""
        guideX = -1
        guideY = -1
    }
    function setEdit(name, e) {
        const next = Object.assign({}, edits)
        next[name] = e
        edits = next
    }
    function reset() {
        if (selected !== "")
            setEdit(selected, { reset: true })
    }
    function cancel() {
        props.arranging = false
    }
    function done() {
        for (const name in edits) {
            const row = props.rowOf(parts[name].id)
            if (row < 0)
                continue
            const e = edits[name]
            if (e.reset) {
                props.clearLayout(row)
            } else {
                props.setScale(row, Math.round(e.scale * 100))
                props.setLayout(row, e.x, e.y, e.w)
            }
        }
        props.arranging = false
    }

    // Snaps a box's left edge (x, width w, in shares) to the safe margin,
    // the edges or the middle; returns [x, guide or -1].
    readonly property real safe: 0.05
    function snap(x, w, tolerance) {
        let best = x, guide = -1, gap = tolerance
        const tries = [[0, 0], [safe, safe], [0.5 - w / 2, 0.5], [1 - safe - w, 1 - safe], [1 - w, 1]]
        for (const t of tries) {
            const d = Math.abs(x - t[0])
            if (d < gap) {
                gap = d
                best = t[0]
                guide = t[1]
            }
        }
        return [best, guide]
    }
    function snapEdge(edge, tolerance) {
        let best = edge, guide = -1, gap = tolerance
        for (const t of [safe, 0.5, 1 - safe, 1]) {
            const d = Math.abs(edge - t)
            if (d < gap) {
                gap = d
                best = t
                guide = t
            }
        }
        return [best, guide]
    }
    readonly property real tolX: 8 / Math.max(1, width)
    readonly property real tolY: 8 / Math.max(1, height)

    Timer { // pictures load later: measure again now and then
        interval: 250
        running: arranger.visible
        repeat: true
        onTriggered: arranger.remeasure()
    }

    // The 5% safe margin.
    Rectangle {
        objectName: "arrangeSafeArea"
        x: Math.round(parent.width * arranger.safe)
        y: Math.round(parent.height * arranger.safe)
        width: parent.width - 2 * x
        height: parent.height - 2 * y
        color: "transparent"
        border.width: 1
        border.color: Theme.textOnNext
        opacity: 0.35
    }
    Rectangle {
        objectName: "arrangeGuideV"
        visible: arranger.guideX >= 0
        x: Math.round(arranger.guideX * parent.width) - 1
        width: 2
        height: parent.height
        color: Theme.next
    }
    Rectangle {
        objectName: "arrangeGuideH"
        visible: arranger.guideY >= 0
        y: Math.round(arranger.guideY * parent.height) - 1
        width: parent.width
        height: 2
        color: Theme.next
    }

    LText {
        objectName: "arrangeHint"
        anchors.horizontalCenter: parent.horizontalCenter
        y: 4
        width: parent.width - 8
        visible: arranger.selected === ""
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.WordWrap
        font.pixelSize: Theme.fontCaption
        color: Theme.textOnNext
        style: Text.Outline
        styleColor: Theme.scrim
        text: Object.keys(arranger.parts).length === 0
              ? qsTr("No props yet: make one in Props first.")
              : qsTr("Drag a prop to move it; drag its corner to resize it.")
    }

    Repeater {
        model: arranger.partNames
        delegate: Item {
            id: box
            required property string modelData
            readonly property string part: modelData
            readonly property var r: (arranger.revision, arranger.frame.propRect(part))
            readonly property bool chosen: arranger.selected === part
            objectName: "arrangeBox-" + part
            visible: r !== null && arranger.parts[part] !== undefined
            x: r ? r.x : 0
            y: r ? r.y : 0
            width: r ? r.width : 0
            height: r ? r.height : 0

            // The press point and the box then, in shares of the output.
            property var start: null
            function begin(mouse, area) {
                const p = area.mapToItem(arranger, mouse.x, mouse.y)
                const e = arranger.edits[part]
                const base = arranger.parts[part]
                start = { mx: p.x, my: p.y, x: r.x / arranger.width, y: r.y / arranger.height,
                          w: r.width / arranger.width, h: r.height / arranger.height,
                          scale: e && !e.reset ? e.scale : (typeof base.scale === "number" ? base.scale : 1) }
                arranger.selected = part
            }
            function end() {
                start = null
                arranger.guideX = -1
                arranger.guideY = -1
            }

            Rectangle {
                anchors.fill: parent
                anchors.margins: -2
                color: box.chosen ? Theme.nextTint : "transparent"
                border.width: 2
                border.color: box.chosen ? Theme.next : Theme.textOnNext
            }
            MouseArea {
                objectName: "arrangeMove-" + box.part
                anchors.fill: parent
                anchors.margins: -4
                preventStealing: true
                cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                onPressed: mouse => box.begin(mouse, this)
                onReleased: box.end()
                onCanceled: box.end()
                onPositionChanged: mouse => {
                    if (!box.start)
                        return
                    const s = box.start
                    const p = mapToItem(arranger, mouse.x, mouse.y)
                    let x = Math.max(0, Math.min(1 - s.w, s.x + (p.x - s.mx) / arranger.width))
                    let y = Math.max(0, Math.min(1 - s.h, s.y + (p.y - s.my) / arranger.height))
                    const sx = arranger.snap(x, s.w, arranger.tolX)
                    const sy = arranger.snap(y, s.h, arranger.tolY)
                    arranger.guideX = sx[1]
                    arranger.guideY = sy[1]
                    arranger.setEdit(box.part, { x: sx[0], y: sy[0], w: s.w, scale: s.scale })
                }
            }
            // Resize: the corner handle, big enough for a touchpad.
            Rectangle {
                objectName: "arrangeResize-" + box.part
                visible: box.chosen
                width: 22
                height: 22
                radius: 4
                x: parent.width - width / 2
                y: parent.height - height / 2
                color: Theme.next
                border.width: 2
                border.color: Theme.textOnNext
                MouseArea {
                    anchors.fill: parent
                    anchors.margins: -4
                    preventStealing: true
                    cursorShape: Qt.SizeFDiagCursor
                    onPressed: mouse => box.begin(mouse, this)
                    onReleased: box.end()
                    onCanceled: box.end()
                    onPositionChanged: mouse => {
                        if (!box.start)
                            return
                        const s = box.start
                        const p = mapToItem(arranger, mouse.x, mouse.y)
                        let right = Math.min(1, s.x + s.w + (p.x - s.mx) / arranger.width)
                        const snapped = arranger.snapEdge(right, arranger.tolX)
                        arranger.guideX = snapped[1]
                        right = snapped[0]
                        // Width and size grow together, the size within 50-200%.
                        const scale = Math.max(0.5, Math.min(2, s.scale * Math.max(0.01, right - s.x) / Math.max(0.01, s.w)))
                        const w = Math.min(1 - s.x, s.w * scale / s.scale)
                        arranger.setEdit(box.part, { x: s.x, y: s.y, w: w, scale: scale })
                    }
                }
            }
        }
    }
}
