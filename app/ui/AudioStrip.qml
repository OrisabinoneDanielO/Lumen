import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts

// The audio player strip (0.4): background music before the service, walk-in
// music. It is apart from the slides: changing slides, Clear and Black never
// stop it. Playlists are kept in the library; sound goes to the chosen audio
// output of this computer. Shown only when the setting audio/enabled is on.
Rectangle {
    id: root

    required property QtObject player
    signal closeRequested()

    objectName: "audioStrip"
    implicitHeight: 44
    color: Theme.panel
    border.color: Theme.border

    property bool naming: false

    function cycle(model, current, step) {
        return (current + step + model.count) % model.count
    }

    component Small: LButton {
        implicitHeight: 28
        radius: 6
        fontSize: 11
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
        }
        Small {
            objectName: "audioFade"
            text: qsTr("Fade out %1 s").arg(root.player.fadeSeconds)
            enabled: root.player.playing && !root.player.fading
            opacity: enabled ? 1 : 0.5
            onClicked: root.player.fadeOut()
        }

        LText {
            objectName: "audioTitle"
            Layout.fillWidth: true
            Layout.minimumWidth: 80
            text: root.player.message !== "" ? root.player.message
                  : root.player.title !== "" ? root.player.title : qsTr("Nothing playing")
            color: root.player.message !== "" ? Theme.warnText : Theme.text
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
                color: Theme.live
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
            objectName: "audioPlaylist"
            Layout.maximumWidth: 150
            text: root.player.playlists.count === 0 ? qsTr("No playlist")
                  : root.player.playlists.get(Math.max(0, indexOfCurrent())).name
            enabled: root.player.playlists.count > 1
            function indexOfCurrent() {
                for (let i = 0; i < root.player.playlists.count; ++i)
                    if (root.player.playlists.get(i).id === root.player.playlistId)
                        return i
                return 0
            }
            onClicked: root.player.selectPlaylist(root.player.playlists.get(
                root.cycle(root.player.playlists, indexOfCurrent(), 1)).id)
        }
        Small {
            objectName: "audioNewPlaylist"
            text: qsTr("New")
            onClicked: { root.naming = true; nameInput.forceActiveFocus() }
        }
        Rectangle {
            visible: root.naming
            Layout.preferredWidth: 130
            Layout.preferredHeight: 28
            radius: 6
            color: Theme.raised
            border.color: Theme.live
            TextInput {
                id: nameInput
                objectName: "audioPlaylistName"
                anchors.fill: parent
                anchors.margins: 6
                color: Theme.text
                font.pixelSize: 12
                verticalAlignment: TextInput.AlignVCenter
                onAccepted: { root.player.createPlaylist(text); text = ""; root.naming = false }
                Keys.onEscapePressed: { text = ""; root.naming = false }
            }
        }
        Small {
            objectName: "audioAdd"
            text: qsTr("Add songs…")
            enabled: root.player.playlistId !== ""
            opacity: enabled ? 1 : 0.5
            onClicked: addDialog.active = true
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
        }
    }

    // Dialogs are created only when used.
    Loader {
        id: addDialog
        active: false
        sourceComponent: FileDialog {
            title: qsTr("Add songs to the playlist")
            fileMode: FileDialog.OpenFiles
            nameFilters: [qsTr("Audio (*.mp3 *.wav *.flac *.ogg *.oga *.opus *.m4a *.aac *.wma *.aif *.aiff)"),
                          qsTr("All files (*)")]
            Component.onCompleted: open()
            onAccepted: {
                root.player.addFiles(selectedFiles)
                addDialog.active = false
            }
            onRejected: addDialog.active = false
        }
    }
}
