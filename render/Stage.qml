import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import Lumen.Slides

// The stage display (batch 13), laid out as design/mockups/Stage.html: the
// group and item on top with the service timer and the time of day, the
// slide on air (NOW) beside the one Space sends next (NEXT) and the song's
// arrangement, and a message to the stage at the bottom.
//
// It is drawn from the stage state the operator UI sends (see protocol.h);
// the clock and the timer are counted here, from this process's own clock.
// Sizes are for 720p and scale with the window.
//
// Layouts: "default" shows everything; "lyrics" shows NOW and NEXT large
// with the message; "clock" shows the time and timer large with NOW and the
// message.
Window {
    id: stageWindow

    required property QtObject scene
    readonly property var stage: scene.stage
    readonly property string layout: stage.layout || "default"
    readonly property real unit: height / 720
    readonly property var timer: stage.timer || null

    visible: false // placed on a screen by the C++ side, then shown
    title: "Lumen Stage"
    color: "#000000"

    // Overscan margin (0 to 0.05 of each side; see Output.qml).
    property real overscan: 0
    readonly property int insetX: Math.round(width * Math.max(0, Math.min(0.05, overscan)))
    readonly property int insetY: Math.round(height * Math.max(0, Math.min(0.05, overscan)))

    // Room kept for the time row on top (the Lyrics layout has none) and the
    // message at the bottom, so a corner prop does not cover them.
    readonly property real topClear: layout === "custom" || layout === "lyrics" ? 0 : px(layout === "clock" ? 230 : 92)
    readonly property real bottomClear: layout !== "custom" && (stage.message || "") !== "" ? px(96) : 0

    // Chords above the words on Now and Next (the stage option, or the Band
    // layout): the operator sends the lines with their chords.
    readonly property bool chordsNow: !!stage.chordsOn && (stage.nowChordLines || []).length > 0
    readonly property bool chordsNext: !!stage.chordsOn && (stage.nextChordLines || []).length > 0

    function px(value) { return Math.max(1, Math.round(value * unit)) }
    function clockText(wallMs) {
        const now = new Date(wallMs)
        // The PC's own short time format: "14:05", or "2:05 PM" where 12-hour
        // time is used.
        // (Without seconds, which some systems' short format has.)
        return Qt.formatTime(now, Qt.locale().timeFormat(Locale.ShortFormat).replace(/[:.]ss/, ""))
    }

    // The operator's own layout (0.4): only the elements it names, each in
    // its place (stage.elements: id, x, y, w, h in per cent of the screen
    // inside the overscan margin). Nothing else is drawn.
    Item {
        id: placed
        visible: stageWindow.layout === "custom"
        x: stageWindow.insetX
        y: stageWindow.insetY
        width: stageWindow.width - 2 * stageWindow.insetX
        height: stageWindow.height - 2 * stageWindow.insetY
        Repeater {
            model: stageWindow.layout === "custom" ? (stageWindow.stage.elements || []) : []
            delegate: Item {
                id: box
                required property var modelData
                readonly property string kind: modelData.id
                x: placed.width * modelData.x / 100
                y: placed.height * modelData.y / 100
                width: placed.width * modelData.w / 100
                height: placed.height * modelData.h / 100
                visible: kind === "now" || kind === "next" || kind === "clock" || kind === "timer"
                         || kind === "notes" || kind === "chords" || kind === "message"
                // Timers and messages are shown only when there is one.
                // The chord block takes over from the words where there are chords.
                readonly property var chordLines: kind === "chords" ? (stageWindow.stage.nowChordLines || [])
                    : kind === "now" && stageWindow.chordsNow ? stageWindow.stage.nowChordLines
                    : kind === "next" && stageWindow.chordsNext ? stageWindow.stage.nextChordLines : []
                readonly property string text: kind === "now" || kind === "chords" ? (stageWindow.stage.now || "")
                    : kind === "next" ? (stageWindow.stage.next || "")
                    : kind === "clock" ? stageWindow.clockText(stageWindow.scene.wallMs)
                    : kind === "timer" ? (stageWindow.timer ? stageWindow.scene.timerText(stageWindow.timer.spec, stageWindow.scene.wallMs) : "")
                    : kind === "notes" ? (stageWindow.stage.notes || "")
                    : (stageWindow.stage.message || "")
                readonly property bool big: kind === "clock" || kind === "timer"
                ChordBlock {
                    objectName: "stage" + box.kind.charAt(0).toUpperCase() + box.kind.slice(1) + "Chords"
                    visible: box.chordLines.length > 0
                    anchors.fill: parent
                    lines: box.chordLines
                    basePixelSize: stageWindow.px(box.kind === "next" ? 32 : 54)
                    weight: box.kind === "next" ? Font.DemiBold : Font.Bold
                    textColor: box.kind === "next" ? "#C3CAD6" : "#FFFFFF"
                }
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    objectName: "stage" + box.kind.charAt(0).toUpperCase() + box.kind.slice(1)
                    visible: box.text !== "" && box.chordLines.length === 0
                    anchors.fill: parent
                    text: box.text
                    color: box.kind === "timer" ? "#39FF88" : box.kind === "notes" ? "#F2C38B"
                         : box.kind === "next" ? "#C3CAD6" : box.kind === "message" ? "#FFE3C4" : "#FFFFFF"
                    wrapMode: box.big ? Text.NoWrap : Text.WordWrap
                    fontSizeMode: Text.Fit
                    minimumPixelSize: stageWindow.px(14)
                    horizontalAlignment: box.big ? Text.AlignHCenter : Text.AlignLeft
                    verticalAlignment: box.big || box.kind === "message" ? Text.AlignVCenter : Text.AlignTop
                    font.family: "Inter"
                    font.pixelSize: box.big ? box.height * 0.8 : stageWindow.px(box.kind === "now" ? 54 : box.kind === "next" ? 32 : 26)
                    font.weight: box.kind === "now" || box.big || box.kind === "message" ? Font.Bold : Font.Normal
                    font.features: { "tnum": 1 }
                    lineHeight: 1.2
                }
            }
        }
    }

    ColumnLayout {
        visible: stageWindow.layout !== "custom"
        anchors.fill: parent
        anchors.leftMargin: px(36) + stageWindow.insetX
        anchors.rightMargin: px(36) + stageWindow.insetX
        anchors.topMargin: px(28) + stageWindow.insetY
        anchors.bottomMargin: px(28) + stageWindow.insetY
        spacing: px(20)

        // ---- top: group, item, timer and clock ----
        RowLayout {
            Layout.fillWidth: true
            visible: stageWindow.layout !== "lyrics"
            spacing: px(24)

            RowLayout {
                spacing: px(14)
                Layout.fillWidth: true
                visible: stageWindow.layout === "default"
                Rectangle {
                    visible: (stageWindow.stage.group || "") !== ""
                    implicitWidth: groupText.implicitWidth + px(24)
                    implicitHeight: groupText.implicitHeight + px(12)
                    radius: px(6)
                    color: "#1C3A37"
                    Text {
                        renderTypeQuality: Text.VeryHighRenderTypeQuality // crisp at large sizes (docs/decisions.md, 2026-12-02)
                        id: groupText
                        objectName: "stageGroup"
                        anchors.centerIn: parent
                        text: (stageWindow.stage.group || "").toUpperCase()
                        color: "#A6E6DC"
                        font.family: "Inter"
                        font.pixelSize: px(18)
                        font.weight: Font.Bold
                    }
                }
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    objectName: "stageItem"
                    Layout.fillWidth: true
                    text: [stageWindow.stage.item || "", stageWindow.stage.detail || ""].filter(s => s !== "").join(" · ")
                    color: "#A3ACBA"
                    elide: Text.ElideRight
                    font.family: "Inter"
                    font.pixelSize: px(18)
                }
            }
            Item { Layout.fillWidth: stageWindow.layout !== "default" }

            ColumnLayout {
                visible: stageWindow.timer !== null
                spacing: 0
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    Layout.alignment: Qt.AlignRight
                    text: stageWindow.timer ? stageWindow.timer.label.toUpperCase() : ""
                    color: "#A3ACBA"
                    font.family: "Inter"
                    font.pixelSize: px(stageWindow.layout === "clock" ? 22 : 13)
                    font.letterSpacing: px(1)
                }
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    objectName: "stageTimer"
                    Layout.alignment: Qt.AlignRight
                    text: stageWindow.timer ? stageWindow.scene.timerText(stageWindow.timer.spec, stageWindow.scene.wallMs) : ""
                    color: "#39FF88" // timers in the accent green
                    font.family: "Inter"
                    font.pixelSize: px(stageWindow.layout === "clock" ? 150 : 34)
                    font.weight: Font.Bold
                    font.features: { "tnum": 1 }
                }
            }
            ColumnLayout {
                spacing: 0
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    Layout.alignment: Qt.AlignRight
                    text: qsTr("TIME")
                    color: "#A3ACBA"
                    font.family: "Inter"
                    font.pixelSize: px(stageWindow.layout === "clock" ? 22 : 13)
                    font.letterSpacing: px(1)
                }
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    objectName: "stageClock"
                    Layout.alignment: Qt.AlignRight
                    text: stageWindow.clockText(stageWindow.scene.wallMs)
                    color: "#FFFFFF"
                    font.family: "Inter"
                    font.pixelSize: px(stageWindow.layout === "clock" ? 150 : 34)
                    font.weight: Font.Bold
                    font.features: { "tnum": 1 }
                }
            }
        }

        // ---- middle: NOW and NEXT ----
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: px(28)

            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 3
                spacing: px(10)
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    text: qsTr("NOW")
                    color: "#39FF88"
                    font.family: "Inter"
                    font.pixelSize: px(14)
                    font.weight: Font.Bold
                    font.letterSpacing: px(1.4)
                }
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    objectName: "stageNowTimer"
                    visible: !!stageWindow.stage.nowTimer
                    text: stageWindow.stage.nowTimer ? stageWindow.scene.timerText(stageWindow.stage.nowTimer, stageWindow.scene.wallMs) : ""
                    color: "#39FF88"
                    font.family: "Inter"
                    font.pixelSize: px(stageWindow.layout === "lyrics" ? 96 : 72)
                    font.weight: Font.Bold
                    font.features: { "tnum": 1 }
                    Layout.preferredHeight: visible ? implicitHeight : 0
                }
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    objectName: "stageNow"
                    visible: !stageWindow.chordsNow
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    // The Chords layout: the lines with their chords (styled
                    // text from the operator window, already escaped).
                    readonly property bool chorded: stageWindow.layout === "chords" && !stageWindow.chordsNow && (stageWindow.stage.nowChords || "") !== ""
                    // Words emphasised on the output (scripture): the same
                    // emphasis, built here from spans with the words escaped.
                    readonly property var emphasis: stageWindow.stage.nowEmphasis || []
                    readonly property bool emphasised: !chorded && emphasis.length > 0
                    textFormat: chorded || emphasised ? Text.StyledText : Text.PlainText
                    text: chorded ? stageWindow.stage.nowChords
                                  : emphasised ? SlideLayout.emphasised(stageWindow.stage.now || "", emphasis)
                                               : (stageWindow.stage.now || "")
                    color: "#FFFFFF"
                    wrapMode: Text.WordWrap
                    verticalAlignment: Text.AlignTop
                    fontSizeMode: Text.Fit
                    minimumPixelSize: px(20)
                    font.family: "Inter"
                    font.pixelSize: px(stageWindow.layout === "lyrics" ? 72 : stageWindow.layout === "clock" ? 36 : 54)
                    font.weight: Font.Bold
                    lineHeight: 1.25
                }
                ChordBlock {
                    objectName: "stageNowChords"
                    visible: stageWindow.chordsNow
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    lines: stageWindow.stage.nowChordLines || []
                    basePixelSize: px(stageWindow.layout === "lyrics" ? 72 : stageWindow.layout === "clock" ? 36 : 54)
                }
            }

            Rectangle {
                visible: stageWindow.layout !== "clock"
                Layout.fillHeight: true
                implicitWidth: px(2)
                color: "#2B303A"
            }

            ColumnLayout {
                visible: stageWindow.layout !== "clock"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 2
                spacing: px(10)
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    text: (stageWindow.stage.nextGroup || "") !== "" ? qsTr("NEXT · %1").arg(stageWindow.stage.nextGroup.toUpperCase())
                                                                     : qsTr("NEXT")
                    color: "#8DB4FF"
                    font.family: "Inter"
                    font.pixelSize: px(14)
                    font.weight: Font.Bold
                    font.letterSpacing: px(1.4)
                }
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    objectName: "stageNext"
                    visible: !stageWindow.chordsNext
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    readonly property bool chorded: stageWindow.layout === "chords" && !stageWindow.chordsNext && (stageWindow.stage.nextChords || "") !== ""
                    textFormat: chorded ? Text.StyledText : Text.PlainText
                    text: chorded ? stageWindow.stage.nextChords : (stageWindow.stage.next || "")
                    color: "#C3CAD6"
                    wrapMode: Text.WordWrap
                    verticalAlignment: Text.AlignTop
                    fontSizeMode: Text.Fit
                    minimumPixelSize: px(16)
                    font.family: "Inter"
                    font.pixelSize: px(stageWindow.layout === "lyrics" ? 48 : 32)
                    font.weight: Font.DemiBold
                    lineHeight: 1.3
                }
                ChordBlock {
                    objectName: "stageNextChords"
                    visible: stageWindow.chordsNext
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    lines: stageWindow.stage.nextChordLines || []
                    basePixelSize: px(stageWindow.layout === "lyrics" ? 48 : 32)
                    weight: Font.DemiBold
                    textColor: "#C3CAD6"
                }
                // The operator's private notes: here only, never on an output.
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    visible: (stageWindow.stage.notes || "") !== ""
                    text: qsTr("NOTES")
                    color: "#F2C38B"
                    font.family: "Inter"
                    font.pixelSize: px(14)
                    font.weight: Font.Bold
                    font.letterSpacing: px(1.4)
                }
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    objectName: "stageNotes"
                    visible: (stageWindow.stage.notes || "") !== ""
                    Layout.fillWidth: true
                    Layout.maximumHeight: px(200)
                    text: stageWindow.stage.notes || ""
                    color: "#F2C38B"
                    wrapMode: Text.WordWrap
                    elide: Text.ElideRight
                    maximumLineCount: 6
                    font.family: "Inter"
                    font.pixelSize: px(22)
                }
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    visible: stageWindow.layout === "default" && arrangementRow.count > 0
                    text: qsTr("ARRANGEMENT")
                    color: "#A3ACBA"
                    font.family: "Inter"
                    font.pixelSize: px(14)
                    font.letterSpacing: px(1.1)
                }
                Flow {
                    visible: stageWindow.layout === "default"
                    Layout.fillWidth: true
                    spacing: px(8)
                    Repeater {
                        id: arrangementRow
                        model: stageWindow.stage.arrangement || []
                        delegate: Row {
                            id: chip
                            required property var modelData
                            required property int index
                            spacing: px(8)
                            Text {
                                renderTypeQuality: Text.VeryHighRenderTypeQuality
                                visible: chip.index > 0
                                text: "·"
                                color: "#C3CAD6"
                                font.family: "Inter"
                                font.pixelSize: px(22)
                            }
                            Text {
                                renderTypeQuality: Text.VeryHighRenderTypeQuality
                                objectName: "stageChip-" + chip.index
                                text: chip.modelData.label
                                color: chip.modelData.current ? "#FFFFFF" : "#C3CAD6"
                                font.family: "Inter"
                                font.pixelSize: px(22)
                                font.weight: chip.modelData.current ? Font.Bold : Font.Normal
                            }
                        }
                    }
                }
            }
        }

        // ---- bottom: a message to the stage ----
        Rectangle {
            Layout.fillWidth: true
            visible: (stageWindow.stage.message || "") !== ""
            implicitHeight: messageRow.implicitHeight + px(28)
            radius: px(10)
            color: "#3A2A1E"
            RowLayout {
                id: messageRow
                anchors.fill: parent
                anchors.leftMargin: px(20)
                anchors.rightMargin: px(20)
                spacing: px(16)
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    text: qsTr("MESSAGE")
                    color: "#F2C38B"
                    font.family: "Inter"
                    font.pixelSize: px(14)
                    font.weight: Font.Bold
                    font.letterSpacing: px(1.4)
                }
                Text {
                    renderTypeQuality: Text.VeryHighRenderTypeQuality
                    objectName: "stageMessage"
                    Layout.fillWidth: true
                    text: stageWindow.stage.message || ""
                    color: "#FFE3C4"
                    wrapMode: Text.WordWrap
                    font.family: "Inter"
                    font.pixelSize: px(26)
                    font.weight: Font.DemiBold
                }
            }
        }
    }

    // Corner props from the output (the operator's "Show props on stage"):
    // the corner countdown, counted from the same wall-clock times as the
    // output's, and optionally the corner picture.
    Rectangle {
        id: propBox
        objectName: "stageProp"
        readonly property var countdown: stageWindow.stage.propCountdown || null
        visible: countdown !== null
        readonly property string corner: countdown ? (countdown.corner || "topRight") : "topRight"
        x: corner.endsWith("Left") ? stageWindow.px(36) + stageWindow.insetX
                                    : stageWindow.width - width - stageWindow.px(36) - stageWindow.insetX
        y: corner.startsWith("top") ? stageWindow.px(28) + stageWindow.insetY + stageWindow.topClear
                                    : stageWindow.height - height - stageWindow.px(28) - stageWindow.insetY - stageWindow.bottomClear
        width: propColumn.implicitWidth + stageWindow.px(24)
        height: propColumn.implicitHeight + stageWindow.px(16)
        radius: stageWindow.px(8)
        color: "#D9171A20"
        Column {
            id: propColumn
            x: stageWindow.px(12)
            y: stageWindow.px(8)
            Text {
                renderTypeQuality: Text.VeryHighRenderTypeQuality
                objectName: "stageCountdownHeading"
                visible: text !== ""
                text: propBox.countdown ? (propBox.countdown.heading || "") : ""
                color: "#F2C38B"
                font.family: "Inter"
                font.pixelSize: stageWindow.px(16)
                font.weight: Font.DemiBold
            }
            Text {
                renderTypeQuality: Text.VeryHighRenderTypeQuality
                objectName: "stageCountdownTime"
                text: propBox.countdown ? stageWindow.scene.timerText(propBox.countdown.timer, stageWindow.scene.wallMs) : ""
                color: "#FFFFFF"
                font.family: "Inter"
                font.pixelSize: stageWindow.px(40)
                font.weight: Font.Bold
                font.features: { "tnum": 1 }
            }
        }
    }
    Image {
        objectName: "stageBug"
        readonly property var bug: stageWindow.stage.propBug || null
        visible: bug !== null && source != ""
        source: bug ? (bug.image || "") : ""
        readonly property string corner: bug ? (bug.corner || "bottomRight") : "bottomRight"
        height: stageWindow.px(72)
        fillMode: Image.PreserveAspectFit
        x: corner.endsWith("Left") ? stageWindow.px(36) + stageWindow.insetX
                                   : stageWindow.width - width - stageWindow.px(36) - stageWindow.insetX
        y: corner.startsWith("top") ? stageWindow.px(28) + stageWindow.insetY + stageWindow.topClear
                                    : stageWindow.height - height - stageWindow.px(28) - stageWindow.insetY - stageWindow.bottomClear
    }

    // While the operator sets up the screens: which screen this is.
    IdentifyLabel {
        identify: stageWindow.scene.identify
    }
}
