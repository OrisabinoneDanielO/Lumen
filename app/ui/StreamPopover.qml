import QtQuick
import QtQuick.Layouts

// The stream output (batch 15): Slide and Props on transparency, for
// streaming software and switchers, as key and fill (two windows or screens)
// and, when the experimental NDI setting is on, as an NDI source.
GlassPopup {
    id: root

    required property QtObject stream
    signal closeRequested()
    growFrom: Item.TopRight

    width: Theme.popoverNarrow
    height: Math.min(column.implicitHeight + 2 * Theme.popoverPadding, roomBelow)

    Flickable {
        id: flick
        anchors.fill: parent
        anchors.margins: Theme.popoverPadding
        contentWidth: width
        contentHeight: column.implicitHeight
        clip: true
        flickableDirection: Flickable.VerticalFlick
        boundsBehavior: Flickable.StopAtBounds

        ColumnLayout {
            id: column
            width: flick.width
            spacing: 8

            PopoverHeader {
                title: qsTr("STREAM OUTPUT")
                onCloseRequested: root.closeRequested()
                LButton {
                    size: "small"
                    objectName: "streamToggle"
                    text: root.stream.connected ? qsTr("Turn off") : qsTr("Turn on")
                    variant: root.stream.connected ? "default" : "primary"
                    onClicked: root.stream.toggle()
                }
            }
            LText {
                Layout.fillWidth: true
                text: qsTr("Only the slide text and props, on transparency, for streaming software and switchers.")
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: Theme.fontCaption
                color: Theme.textMuted
            }
            LText {
                Layout.fillWidth: true
                visible: root.stream.status !== ""
                text: root.stream.status
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: Theme.fontCaption
                color: Theme.accentText
            }
            RowLayout {
                Layout.fillWidth: true
                LButton {
                    objectName: "streamKeyFill"
                    text: root.stream.keyFill ? qsTr("Key and fill ✓") : qsTr("Key and fill")
                    variant: root.stream.keyFill ? "primary" : "default"
                    onClicked: root.stream.keyFill = !root.stream.keyFill
                }
                LButton {
                    objectName: "streamNdi"
                    visible: root.stream.ndiAvailable
                    text: root.stream.ndi ? qsTr("NDI ✓") : qsTr("NDI")
                    variant: root.stream.ndi ? "primary" : "default"
                    onClicked: root.stream.ndi = !root.stream.ndi
                }
            }
            SearchField {
                objectName: "streamNdiName"
                inputName: "streamNdiNameText"
                visible: root.stream.ndiAvailable && root.stream.ndi
                Layout.fillWidth: true
                text: root.stream.ndiName
                placeholder: qsTr("NDI source name")
                onAccepted: root.stream.ndiName = text
            }
            LText {
                Layout.fillWidth: true
                visible: !root.stream.ndiAvailable
                text: qsTr("NDI is experimental: turn on the experimental/ndi setting and install the NDI Runtime to try it.")
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: Theme.fontCaption
                color: Theme.textMuted
            }

            // Lyrics and scripture as a lower third (off by default): the stream
            // gets a band of one or two lines, the main output the whole slide.
            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: Theme.border
            }
            LButton {
                objectName: "streamLyrics"
                Layout.fillWidth: true
                text: root.stream.lyricsLowerThird ? qsTr("Lyrics as lower third ✓") : qsTr("Lyrics as lower third")
                variant: root.stream.lyricsLowerThird ? "primary" : "default"
                onClicked: root.stream.lyricsLowerThird = !root.stream.lyricsLowerThird
            }
            LText {
                Layout.fillWidth: true
                visible: !root.stream.lyricsLowerThird
                text: qsTr("Songs and scripture go out as one or two lines at the bottom of the stream; the main output keeps the whole slide.")
                wrapMode: Text.WordWrap
                elide: Text.ElideNone
                font.pixelSize: Theme.fontCaption
                color: Theme.textMuted
            }
            ColumnLayout {
                id: lyricsOptions
                objectName: "streamLyricsOptions"
                Layout.fillWidth: true
                visible: root.stream.lyricsLowerThird
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    LText {
                        text: qsTr("Theme")
                        font.pixelSize: Theme.fontCaption
                        color: Theme.textMuted
                        Layout.preferredWidth: 70
                    }
                    LButton {
                        size: "small"
                        objectName: "streamTheme"
                        Layout.fillWidth: true
                        text: root.stream.themeName
                        onClicked: root.stream.nextTheme()
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    LText {
                        text: qsTr("Position")
                        font.pixelSize: Theme.fontCaption
                        color: Theme.textMuted
                        Layout.preferredWidth: 70
                    }
                    LButton {
                        size: "small"
                        objectName: "streamPositionBottom"
                        text: qsTr("Bottom")
                        variant: root.stream.position === "bottom" ? "primary" : "default"
                        onClicked: root.stream.position = "bottom"
                    }
                    LButton {
                        size: "small"
                        objectName: "streamPositionTop"
                        text: qsTr("Top")
                        variant: root.stream.position === "top" ? "primary" : "default"
                        onClicked: root.stream.position = "top"
                    }
                    Item { Layout.fillWidth: true }
                    LButton {
                        size: "small"
                        objectName: "streamReference"
                        text: root.stream.showReference ? qsTr("Reference ✓") : qsTr("Reference")
                        variant: root.stream.showReference ? "primary" : "default"
                        onClicked: root.stream.showReference = !root.stream.showReference
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    LText {
                        text: qsTr("Text size")
                        font.pixelSize: Theme.fontCaption
                        color: Theme.textMuted
                        Layout.preferredWidth: 70
                    }
                    LButton {
                        size: "small"
                        objectName: "streamSizeDown"
                        text: "−"
                        implicitWidth: 34
                        tip: qsTr("Less")
                        onClicked: root.stream.textSize = root.stream.textSize - 4
                    }
                    LText {
                        objectName: "streamSizeValue"
                        text: root.stream.textSize
                        font.pixelSize: Theme.fontCaption
                        horizontalAlignment: Text.AlignHCenter
                        Layout.preferredWidth: 36
                    }
                    LButton {
                        size: "small"
                        objectName: "streamSizeUp"
                        text: "+"
                        implicitWidth: 34
                        tip: qsTr("More")
                        onClicked: root.stream.textSize = root.stream.textSize + 4
                    }
                    Item { Layout.fillWidth: true }
                }
                RowLayout {
                    Layout.fillWidth: true
                    LText {
                        text: qsTr("Band")
                        font.pixelSize: Theme.fontCaption
                        color: Theme.textMuted
                        Layout.preferredWidth: 70
                    }
                    LButton {
                        size: "small"
                        objectName: "streamOpacityDown"
                        text: "−"
                        implicitWidth: 34
                        tip: qsTr("Less")
                        onClicked: root.stream.bandOpacity = root.stream.bandOpacity - 10
                    }
                    LText {
                        objectName: "streamOpacityValue"
                        text: root.stream.bandOpacity + "%"
                        font.pixelSize: Theme.fontCaption
                        horizontalAlignment: Text.AlignHCenter
                        Layout.preferredWidth: 44
                    }
                    LButton {
                        size: "small"
                        objectName: "streamOpacityUp"
                        text: "+"
                        implicitWidth: 34
                        tip: qsTr("More")
                        onClicked: root.stream.bandOpacity = root.stream.bandOpacity + 10
                    }
                    Item { Layout.fillWidth: true }
                }
                ColourSwatches {
                    name: "streamBandColour"
                    current: root.stream.bandColour
                    onPicked: colour => root.stream.bandColour = colour
                }
            }
        }
    }
}
