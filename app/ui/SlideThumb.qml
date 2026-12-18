import QtQuick
import Lumen.Slides

// One slide card in the slide grid: group label, LIVE/NEXT tag, 16:9 preview.
Rectangle {
    id: root

    property int number
    property string groupLabel
    property color groupColor: Theme.textMuted
    property string slideText
    required property url thumbnail // media slides: a picture of the video or image
    property var elements: []        // a slide laid out by position: drawn as it is
    signal clicked()
    signal editRequested() // right-click or the pencil: fix the words here
    property bool editable: false
    property string status // "live", "next" or ""

    implicitHeight: header.height + slide.height + 4
    radius: 10
    color: Theme.panel
    border.width: 2
    border.color: status === "live" ? Theme.live : status === "next" ? Theme.next : Theme.border

    Accessible.role: Accessible.Button
    Accessible.name: qsTr("Send slide %1 live").arg(number)

    Item {
        id: header
        x: 2
        y: 2
        width: parent.width - 4
        height: 28

        Row {
            anchors.left: parent.left
            anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6

            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 8
                height: 8
                radius: 2
                color: root.groupColor
            }
            LText {
                text: root.groupLabel
                font.pixelSize: 11
                font.weight: Font.DemiBold
            }
        }

        // LIVE, or NEXT (what Space sends): the NEXT one is a filled tag, the
        // only Preview cue in Classic, which has no Preview frame.
        Rectangle {
            objectName: "statusBadge"
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            visible: root.status !== ""
            width: badgeText.implicitWidth + 12
            height: 18
            radius: 4
            color: root.status === "next" ? Theme.nextTint : "transparent"
            border.width: root.status === "next" ? 1 : 0
            border.color: Theme.next
            LText {
                id: badgeText
                anchors.centerIn: parent
                text: root.status === "live" ? qsTr("LIVE") : root.status === "next" ? qsTr("NEXT") : ""
                font.pixelSize: 10
                font.bold: true
                font.letterSpacing: 0.6
                color: root.status === "live" ? Theme.liveText : Theme.nextText
            }
        }
    }

    Rectangle {
        id: slide
        x: 2
        anchors.top: header.bottom
        width: parent.width - 4
        height: Math.round(width * 9 / 16)
        radius: 8
        color: Theme.slideBackground
        // Long lyrics or scripture stay inside the card.
        clip: true

        // Square off the top corners so only the card's bottom corners round.
        Rectangle {
            width: parent.width
            height: parent.radius
            color: parent.color
        }

        Image {
            objectName: "thumbnail"
            anchors.fill: parent
            visible: root.thumbnail.toString() !== ""
            source: root.thumbnail
            fillMode: Image.PreserveAspectFit
            asynchronous: true
        }
        ComposedSlide {
            objectName: "thumbComposed"
            anchors.fill: parent
            visible: root.elements && root.elements.length > 0
            elements: visible ? root.elements : []
            playVideo: false
        }
        // Words: as large as fits the card (long lyrics and scripture shrink
        // rather than run off it).
        LText {
            objectName: "thumbText"
            anchors.fill: parent
            anchors.margins: 8
            visible: !(root.elements && root.elements.length > 0)
            text: root.slideText
            color: Theme.slideText
            font.pixelSize: 12
            fontSizeMode: Text.Fit
            minimumPixelSize: 6
            lineHeight: 1.2
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
    }

    // Feedback: a light veil while pointed at, darker while pressed.
    Rectangle {
        anchors.fill: parent
        radius: root.radius
        color: thumbArea.pressed ? Theme.slidePressVeil : thumbArea.containsMouse ? Theme.slideHoverVeil : "transparent"
    }

    MouseArea {
        id: thumbArea
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            if (mouse.button === Qt.RightButton) {
                if (root.editable)
                    root.editRequested()
            } else {
                root.clicked()
            }
        }
    }

    // Shown while pointed at: edit this slide's words.
    Rectangle {
        objectName: "editSlideButton"
        visible: root.editable && (thumbArea.containsMouse || pencilArea.containsMouse)
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.margins: 8
        width: 26
        height: 26
        radius: 13
        color: pencilArea.containsMouse ? Theme.next : Theme.slideButton
        LText {
            anchors.centerIn: parent
            text: "✎"
            font.pixelSize: 14
            color: Theme.textOnSlideButton
        }
        MouseArea {
            id: pencilArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: root.editRequested()
        }
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Edit the words of slide %1").arg(root.number)
    }
}
