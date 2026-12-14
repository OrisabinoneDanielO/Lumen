import QtQuick

// The small live tile (bottom right, beside the library): a thumbnail of what
// the audience sees, so Live can be watched with the big Preview and Live
// panel hidden. It only shows; nothing here sends anything.
Rectangle {
    id: root

    required property QtObject controller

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
        visible: !Theme.glass // glass has its own rim
        width: parent.width
        height: 1
        color: Theme.border
    }
    Rectangle {
        visible: !Theme.glass
        width: 1
        height: parent.height
        color: Theme.border
    }

    Column {
        anchors.fill: parent
        anchors.margins: 8
        anchors.topMargin: 12
        spacing: 6

        SectionLabel {
            text: qsTr("LIVE")
            font.bold: true
            color: Theme.liveText
        }
        SlideFrame {
            objectName: "miniLiveFrame"
            width: parent.width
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
            frameColor: Theme.live
            frameWidth: 2
            fontSize: 9
            bold: true

            // What the audience really sees: Black or the Logo.
            Rectangle {
                objectName: "miniLiveOverride"
                anchors.fill: parent
                anchors.margins: 2
                visible: root.controller.blackOn || root.controller.logoOn
                color: Theme.slideBackground
                LText {
                    anchors.centerIn: parent
                    text: root.controller.blackOn ? qsTr("Black (F7)") : qsTr("Logo (F6)")
                    font.pixelSize: 10
                    color: Theme.textMuted
                }
            }
        }
    }
}
