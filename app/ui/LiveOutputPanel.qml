import QtQuick
import QtQuick.Layouts

// Classic layout, top right: what the audience sees, large, with
// "Slide N of M" and Previous / Next under it. It only shows and steps; the
// Preview (next) frame is in the Standard layouts' Preview and Live panel.
Rectangle {
    id: root

    required property QtObject controller
    property string placementWarning: ""
    readonly property int slideCount: root.controller.slides ? root.controller.slides.count : 0
    readonly property int slideNumber: root.controller.liveSlide >= 0 ? root.controller.liveSlide + 1 : 0

    color: Theme.panelFill
    Accessible.role: Accessible.Pane
    Accessible.name: qsTr("Live")

    Loader {
        anchors.fill: parent
        z: -1
        active: Theme.glass && root.visible
        sourceComponent: GlassPanel {}
    }
    Rectangle {
        visible: !Theme.glass
        width: 1
        height: parent.height
        color: Theme.border
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        anchors.leftMargin: 13
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            SectionLabel {
                text: qsTr("LIVE")
                font.bold: true
                color: Theme.liveText
            }
            Item { Layout.fillWidth: true }
            LText {
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                text: root.controller.liveLabel
                font.pixelSize: 12
                color: Theme.textMuted
            }
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 60

            SlideFrame {
                objectName: "liveOutputFrame"
                readonly property real fitWidth: Math.min(parent.width, parent.height * 16 / 9)
                width: Math.max(60, fitWidth)
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.controller.liveText
                slideStyle: root.controller.liveStyle
                footer: root.controller.liveFooter
                emphasis: root.controller.liveEmphasis
                poster: root.controller.livePoster
                timerText: root.controller.liveTimerText
                elements: root.controller.liveElements
                background: root.controller.liveBackground
                backgroundContent: root.controller.liveBackgroundContent
                mediaContent: root.controller.liveMediaContent
                props: root.controller.liveProps
                playVideos: root.visible && root.controller.liveVideoPreview
                videoSync: root.controller.liveVideo
                videoPlaying: root.controller.liveVideoPlaying
                frameColor: Theme.live
                frameWidth: 3
                fontSize: 15
                bold: true

                Rectangle {
                    objectName: "liveOutputOverride"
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
            }
        }
        // What Space sends next (Classic has no Preview frame).
        LText {
            objectName: "liveOutputNextCaption"
            Layout.fillWidth: true
            readonly property string first: root.controller.previewText.split("\n")[0]
            visible: root.controller.previewSlide >= 0
            elide: Text.ElideRight
            font.pixelSize: 12
            color: Theme.nextText
            text: qsTr("Next: %1").arg(first !== "" ? first : qsTr("(empty slide)"))
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            LButton {
                objectName: "liveOutputPrevious"
                text: "‹"
                Accessible.name: qsTr("Previous (←)")
                implicitWidth: 40
                implicitHeight: 34
                fontSize: 18
                onClicked: root.controller.previous()
            }
            LText {
                objectName: "liveOutputCount"
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: !root.controller.onAir ? qsTr("Nothing live")
                      : root.slideCount > 0
                      ? qsTr("Slide %1 of %2").arg(root.slideNumber > 0 ? root.slideNumber : "–").arg(root.slideCount)
                      : qsTr("No slides")
                font.pixelSize: 12
                color: Theme.textMuted
            }
            LButton {
                objectName: "liveOutputNext"
                text: "›"
                Accessible.name: qsTr("Next slide (Space)")
                implicitWidth: 40
                implicitHeight: 34
                fontSize: 18
                variant: "primary"
                onClicked: root.controller.next()
            }
        }
    }
}
