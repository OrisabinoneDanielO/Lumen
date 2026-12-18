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
                font.pixelSize: 12
                color: Theme.textMuted
            }
        }
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.minimumHeight: 40

            SlideFrame {
                objectName: "libraryPreviewFrame"
                width: Math.max(40, Math.min(parent.width, parent.height * 16 / 9))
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
                anchors.centerIn: parent
                visible: root.slide === null
                text: qsTr("Click a row to preview it here.")
                color: Theme.textMuted
                font.pixelSize: 12
            }
        }
        RowLayout {
            Layout.fillWidth: true
            spacing: 8
            LButton {
                objectName: "libraryPreviewPrevious"
                text: "‹"
                Accessible.name: qsTr("Previous slide")
                enabled: root.index > 0
                implicitWidth: 34
                implicitHeight: 28
                fontSize: 16
                onClicked: root.step(-1)
            }
            LText {
                objectName: "libraryPreviewCount"
                Layout.fillWidth: true
                horizontalAlignment: Text.AlignHCenter
                text: root.slides.length > 0 ? qsTr("Slide %1 of %2").arg(root.index + 1).arg(root.slides.length) : ""
                font.pixelSize: 12
                color: Theme.textMuted
            }
            LButton {
                objectName: "libraryPreviewNext"
                text: "›"
                Accessible.name: qsTr("Next slide")
                enabled: root.index < root.slides.length - 1
                implicitWidth: 34
                implicitHeight: 28
                fontSize: 16
                onClicked: root.step(1)
            }
        }
    }
}
