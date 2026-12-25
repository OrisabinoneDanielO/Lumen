import QtQuick
import QtQuick.Layouts

// Beside the library table: the slides of the item chosen there (a song, a
// presentation, a media file), paged with < > and "Slide N of M". It never
// touches Preview or Live; double-click (or Enter, or drag) in the table
// sends the item on.
Rectangle {
    id: root

    required property QtObject controller
    readonly property var preview: root.controller.libraryPreview
    readonly property var slides: preview && preview.slides ? preview.slides : []
    property int index: 0
    readonly property var slide: index >= 0 && index < slides.length ? slides[index] : null

    onPreviewChanged: index = 0
    // Sends the previewed item live at the slide shown here (the path a
    // double-click uses, then that slide).
    function goLive() {
        const p = preview
        if (!p || p.row === undefined || p.row < 0 || slide === null)
            return false
        const at = index
        let ok = false
        if (p.kind === "song") {
            ok = controller.playSong(p.row)
        } else if (p.kind === "media") {
            ok = controller.playMedia(p.row)
        } else if (p.kind === "deck") {
            ok = controller.showDeck(p.row)
            if (ok)
                ok = controller.goLive(0)
        }
        if (ok && at > 0 && p.kind !== "media")
            controller.activateSlide(at)
        return ok
    }
    function step(by) {
        index = Math.max(0, Math.min(slides.length - 1, index + by))
    }

    color: Theme.panelFill
    Accessible.role: Accessible.Pane
    Accessible.name: qsTr("Library preview")

    Loader {
        anchors.fill: parent
        z: -1
        active: Theme.glass && root.visible
        sourceComponent: GlassPanel {}
    }
    Rectangle {
        visible: !Theme.glass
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

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 10
        anchors.topMargin: 12
        spacing: 6

        RowLayout {
            Layout.fillWidth: true
            SectionLabel {
                text: qsTr("PREVIEW")
                font.bold: true
                color: Theme.link
            }
            LText {
                objectName: "libraryPreviewTitle"
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignRight
                text: root.preview && root.preview.title ? root.preview.title : ""
                font.pixelSize: Theme.fontCaption
                color: Theme.textMuted
            }
        }
        // The frame, then at once under it the slide row and Go live; what
        // is left over stays empty at the bottom.
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 100
            readonly property real controlsHeight: 28 + 6 + 32 + 6

            SlideFrame {
                id: frame
                objectName: "libraryPreviewFrame"
                width: Math.max(40, Math.min(parent.width, (parent.height - parent.controlsHeight) * 16 / 9))
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.slide ? root.slide.text : ""
                slideStyle: root.slide && root.slide.style ? root.slide.style : ({})
                footer: root.slide && root.slide.footer ? root.slide.footer : ""
                elements: root.slide && root.slide.elements ? root.slide.elements : []
                poster: root.slide && root.slide.thumbnail ? root.slide.thumbnail : ""
                background: root.preview && root.preview.background ? root.preview.background : Theme.slideBackground
                frameColor: Theme.next
                frameWidth: 2
                fontSize: 9
                bold: true
            }
            LText {
                anchors.centerIn: frame
                visible: root.slide === null
                text: qsTr("Click a row to preview it here.")
                color: Theme.textMuted
                font.pixelSize: Theme.fontCaption
            }
            RowLayout {
                id: pager
                y: frame.y + frame.height + 6
                width: parent.width
                spacing: 8
                LButton {
                    size: "small"
                    objectName: "libraryPreviewPrevious"
                    text: "‹"
                    Accessible.name: qsTr("Previous slide")
                    tip: qsTr("Previous slide")
                    enabled: root.index > 0
                    implicitWidth: 34
                    fontSize: 16
                    onClicked: root.step(-1)
                }
                LText {
                    objectName: "libraryPreviewCount"
                    Layout.fillWidth: true
                    horizontalAlignment: Text.AlignHCenter
                    text: root.slides.length > 0 ? qsTr("Slide %1 of %2").arg(root.index + 1).arg(root.slides.length) : ""
                    font.pixelSize: Theme.fontCaption
                    color: Theme.textMuted
                }
                LButton {
                    size: "small"
                    objectName: "libraryPreviewNext"
                    text: "›"
                    Accessible.name: qsTr("Next slide")
                    tip: qsTr("Next slide")
                    enabled: root.index < root.slides.length - 1
                    implicitWidth: 34
                    fontSize: 16
                    onClicked: root.step(1)
                }
            }
            LButton {
                objectName: "libraryPreviewGoLive"
                y: pager.y + pager.height + 6
                width: parent.width
                text: qsTr("Go live")
                variant: "live"
                enabled: root.slide !== null
                onClicked: root.goLive()
            }
        }
    }
}
