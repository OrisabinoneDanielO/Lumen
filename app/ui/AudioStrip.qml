import QtQuick
import QtQuick.Layouts

// The audio player strip (0.4): background music before the service, walk-in
// music. It is apart from the slides: changing slides, Clear and Black never
// stop it. Playlists are kept in the library; sound goes to the chosen audio
// output of this computer. Shown only when the setting audio/enabled is on.
Rectangle {
    id: root

    required property QtObject player
    signal closeRequested()
    // The Playlist button: Main opens or closes the playlist panel.
    signal playlistRequested()
    property bool playlistOpen: false

    objectName: "audioStrip"
    implicitHeight: 44
    color: Theme.panel
    border.color: Theme.border

    function clock(ms) {
        const total = Math.max(0, Math.round(ms / 1000))
        const s = total % 60
        return Math.floor(total / 60) + ":" + (s < 10 ? "0" : "") + s
    }

    function cycle(model, current, step) {
        return (current + step + model.count) % model.count
    }

    component Small: LButton {
        size: "small"
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: 6

        SectionLabel { text: qsTr("AUDIO") }

        Small {
            objectName: "audioPrevious"
            text: "⏮"
            onClicked: root.player.previous()
            Accessible.name: qsTr("Previous song")
            tip: qsTr("Previous song")
        }
        Small {
            objectName: "audioPlay"
            variant: root.player.playing ? "primary" : "default"
            text: root.player.playing ? qsTr("Pause") : qsTr("Play")
            onClicked: root.player.toggle()
        }
        Small {
            objectName: "audioNext"
            text: "⏭"
            onClicked: root.player.next()
            Accessible.name: qsTr("Next song")
            tip: qsTr("Next song")
        }
        Small {
            objectName: "audioFade"
            text: qsTr("Fade out %1 s").arg(root.player.fadeSeconds)
            enabled: root.player.playing && !root.player.fading
            opacity: enabled ? 1 : 0.5
            onClicked: root.player.fadeOut()
        }

        // The track, its time, and the seek bar under them.
        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 80
            spacing: 2
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                LText {
                    objectName: "audioTitle"
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: root.player.message !== "" ? root.player.message
                          : root.player.title !== "" ? root.player.title : qsTr("Nothing playing")
                    color: root.player.message !== "" ? Theme.warnText : Theme.text
                }
                LText {
                    objectName: "audioTime"
                    visible: root.player.title !== "" && root.player.message === ""
                    font.pixelSize: Theme.fontCaption
                    color: Theme.textMuted
                    text: root.player.durationMs > 0
                          ? root.clock(root.player.positionMs) + "  -" + root.clock(root.player.durationMs - root.player.positionMs)
                          : root.clock(root.player.positionMs)
                }
            }
            Rectangle {
                objectName: "audioSeek"
                Layout.fillWidth: true
                Layout.preferredHeight: 6
                radius: 3
                color: Theme.sunken
                border.color: Theme.border
                Accessible.role: Accessible.Slider
                Accessible.name: qsTr("Position in the song")
                readonly property real fraction: root.player.durationMs > 0
                    ? Math.max(0, Math.min(1, root.player.positionMs / root.player.durationMs)) : 0
                Rectangle {
                    width: parent.width * parent.fraction
                    height: parent.height
                    radius: 3
                    color: Theme.accent
                }
                MouseArea {
                    anchors.fill: parent
                    anchors.topMargin: -6
                    anchors.bottomMargin: -6
                    enabled: root.player.durationMs > 0
                    function set(x) {
                        root.player.seek(Math.round(Math.max(0, Math.min(1, x / width)) * root.player.durationMs))
                    }
                    onPressed: mouse => set(mouse.x)
                    onPositionChanged: mouse => set(mouse.x)
                }
            }
        }

        Small {
            objectName: "audioShuffle"
            text: qsTr("Shuffle")
            variant: root.player.shuffle ? "primary" : "default"
            onClicked: root.player.shuffle = !root.player.shuffle
        }
        Small {
            objectName: "audioRepeat"
            text: root.player.repeat === "all" ? qsTr("Repeat all")
                  : root.player.repeat === "one" ? qsTr("Repeat one") : qsTr("Repeat off")
            variant: root.player.repeat === "off" ? "default" : "primary"
            onClicked: root.player.repeat = root.player.repeat === "off" ? "all"
                       : root.player.repeat === "all" ? "one" : "off"
        }

        // Volume: click or drag.
        Rectangle {
            objectName: "audioVolume"
            Layout.preferredWidth: 90
            Layout.preferredHeight: 8
            radius: 4
            color: Theme.sunken
            border.color: Theme.border
            Accessible.role: Accessible.Slider
            Accessible.name: qsTr("Volume")
            Rectangle {
                width: parent.width * root.player.volume
                height: parent.height
                radius: 4
                color: Theme.accent
            }
            MouseArea {
                anchors.fill: parent
                anchors.margins: -8
                function set(x) { root.player.volume = Math.max(0, Math.min(1, (x - 8) / (width - 16))) }
                onPressed: mouse => set(mouse.x)
                onPositionChanged: mouse => set(mouse.x)
            }
        }

        Small {
            objectName: "audioPlaylistButton"
            text: qsTr("Playlist ▾")
            variant: root.playlistOpen ? "primary" : "default"
            onClicked: root.playlistRequested()
            Accessible.name: qsTr("Playlists and tracks")
        }
        Small {
            objectName: "audioOutput"
            Layout.maximumWidth: 160
            text: root.player.devices.get(root.player.deviceIndex).name
            onClicked: {
                root.player.refreshDevices()
                root.player.chooseDevice(root.cycle(root.player.devices, root.player.deviceIndex, 1))
            }
            Accessible.name: qsTr("Audio output: %1").arg(text)
        }
        Small {
            text: "✕"
            variant: "ghost"
            onClicked: root.closeRequested()
            Accessible.name: qsTr("Hide the audio player")
            tip: qsTr("Hide the audio player")
        }
    }
}
