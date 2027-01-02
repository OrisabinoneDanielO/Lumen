import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts

// The audio player's playlists (0.4), opened from the strip's "Playlist ▾":
// choose, create, rename or delete a playlist, and its tracks: click one to
// play it, drag its handle to reorder, remove with the cross, "Add music…"
// or drop audio files on the list. The playing track is highlighted. It
// scrolls when the window is short (roomBelow).
GlassPopup {
    id: root
    // A playlist's menu (it is chosen first) and a track's.
    function openPlaylistMenu(chip, x, y, keyboard) {
        const id = chip.playlistId
        rowMenu.popup(chip, x, y, keyboard, [
            { name: "playlistMenuRename", text: qsTr("Rename"),
              run: () => { root.player.selectPlaylist(id); root.startNaming("rename") } },
            { name: "playlistMenuRemove", text: qsTr("Remove"), danger: true, confirm: true,
              run: () => { root.player.selectPlaylist(id); root.player.removePlaylist() } }
        ])
    }
    function openTrackMenu(row, x, y, keyboard) {
        const index = row.index
        rowMenu.popup(row, x, y, keyboard, [
            { name: "trackMenuPlay", text: qsTr("Play"), run: () => root.player.playTrack(index) },
            { name: "trackMenuUp", text: qsTr("Move up"), visible: index > 0,
              run: () => root.player.moveTrack(index, index - 1) },
            { name: "trackMenuDown", text: qsTr("Move down"), visible: index < list.count - 1,
              run: () => root.player.moveTrack(index, index + 1) },
            { name: "trackMenuRemove", text: qsTr("Remove"), danger: true, confirm: true,
              run: () => root.player.removeTrack(index) }
        ])
    }
    ContextMenu {
        id: rowMenu
        objectName: "audioMenu"
    }


    required property QtObject player
    signal closeRequested()
    growFrom: Item.TopRight

    // "": nothing being typed; "new" or "rename": the name line is showing.
    property string naming: ""
    // Delete asks once more (the next click).
    property bool confirmDelete: false
    readonly property int rowHeight: 30

    function clock(ms) {
        if (!ms || ms <= 0)
            return ""
        const total = Math.round(ms / 1000)
        const s = total % 60
        return Math.floor(total / 60) + ":" + (s < 10 ? "0" : "") + s
    }
    function currentName() {
        for (let i = 0; i < player.playlists.count; ++i)
            if (player.playlists.get(i).id === player.playlistId)
                return player.playlists.get(i).name
        return ""
    }
    function startNaming(kind) {
        confirmDelete = false
        naming = kind
        nameInput.text = kind === "rename" ? currentName() : ""
        nameInput.forceActiveFocus()
        nameInput.selectAll()
    }
    function finishNaming() {
        const ok = naming === "new" ? player.createPlaylist(nameInput.text) : player.renamePlaylist(nameInput.text)
        if (ok)
            naming = ""
    }
    Component.onCompleted: player.loadDurations()
    Connections {
        target: root.player
        function onPlaylistChanged() {
            root.confirmDelete = false
            root.player.loadDurations()
        }
    }

    objectName: "audioPlaylistPopover"
    width: Theme.popoverNarrow
    height: Math.min(column.implicitHeight + 24, 560, roomBelow)

    component Small: LButton {
        size: "small"
    }

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: Theme.popoverPadding
        spacing: 8

        PopoverHeader {
            title: qsTr("PLAYLISTS")
            onCloseRequested: root.closeRequested()
            Small {
                objectName: "audioPlaylistNew"
                text: qsTr("New")
                onClicked: root.startNaming("new")
            }
            Small {
                objectName: "audioPlaylistRename"
                text: qsTr("Rename")
                enabled: root.player.playlistId !== ""
                opacity: enabled ? 1 : 0.5
                onClicked: root.startNaming("rename")
            }
            Small {
                objectName: "audioPlaylistDelete"
                text: root.confirmDelete ? qsTr("Delete it?") : qsTr("Delete")
                variant: root.confirmDelete ? "warn" : "default"
                enabled: root.player.playlistId !== ""
                opacity: enabled ? 1 : 0.5
                onClicked: {
                    if (root.confirmDelete) {
                        root.confirmDelete = false
                        root.player.removePlaylist()
                    } else {
                        root.naming = ""
                        root.confirmDelete = true
                    }
                }
            }
        }

        Rectangle {
            visible: root.naming !== ""
            Layout.fillWidth: true
            Layout.preferredHeight: 30
            radius: 6
            color: Theme.raised
            border.color: Theme.accent
            TextInput {
                id: nameInput
                objectName: "audioPlaylistName"
                anchors.fill: parent
                anchors.margins: 6
                color: Theme.text
                font.pixelSize: Theme.fontCaption
                verticalAlignment: TextInput.AlignVCenter
                onAccepted: root.finishNaming()
                Keys.onEscapePressed: root.naming = ""
            }
            LText {
                anchors.fill: parent
                anchors.margins: 6
                verticalAlignment: Text.AlignVCenter
                visible: nameInput.text === ""
                text: qsTr("Playlist name, then Enter")
                color: Theme.textMuted
                font.pixelSize: Theme.fontCaption
            }
        }

        Flow {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            spacing: 4
            Repeater {
                model: root.player.playlists
                delegate: Small {
                    id: chip
                    required property int index
                    required property string id
                    required property string name
                    readonly property string playlistId: id
                    objectName: "audioPlaylist-" + index
                    text: name
                    variant: id === root.player.playlistId ? "primary" : "default"
                    onClicked: root.player.selectPlaylist(id)
                    ContextArea {
                        onRequested: (x, y, keyboard) => root.openPlaylistMenu(chip, x, y, keyboard)
                    }
                }
            }
            LText {
                visible: root.player.playlists.count === 0
                text: qsTr("No playlists yet. Use New to make one.")
                color: Theme.textMuted
                font.pixelSize: Theme.fontCaption
            }
        }

        SectionLabel { text: qsTr("TRACKS") }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: Math.max(64, Math.min(list.count * root.rowHeight, 360)) + 2
            Layout.minimumHeight: 64
            Layout.fillHeight: true
            radius: 6
            color: Theme.sunken
            border.color: drop.containsDrag ? Theme.accent : Theme.border
            clip: true

            ListView {
                id: list
                objectName: "audioTrackList"
                anchors.fill: parent
                anchors.margins: 1
                model: root.player.tracks
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                // Where a dragged track would land.
                property int dropRow: -1

                delegate: Rectangle {
                    id: row
                    required property int index
                    required property string title
                    required property bool current
                    required property int duration
                    objectName: "audioTrack-" + index
                    width: ListView.view.width
                    height: root.rowHeight
                    color: current ? Theme.accent : (rowArea.containsMouse ? Theme.raised : "transparent")
                    property color ink: current ? Theme.textOnAccent : Theme.text

                    ContextArea {
                        z: 5
                        onRequested: (x, y, keyboard) => root.openTrackMenu(row, x, y, keyboard)
                    }
                    MouseArea {
                        id: rowArea
                        objectName: "audioTrackPlay-" + row.index
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: root.player.playTrack(row.index)
                    }
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 4
                        anchors.rightMargin: 6
                        spacing: 6
                        Item {
                            objectName: "audioTrackHandle-" + row.index
                            Layout.preferredWidth: 22
                            Layout.fillHeight: true
                            Accessible.name: qsTr("Drag to move %1").arg(row.title)
                            LText {
                                anchors.centerIn: parent
                                text: "⠿"
                                color: row.ink
                                opacity: 0.7
                            }
                            MouseArea {
                                anchors.fill: parent
                                preventStealing: true
                                cursorShape: Qt.SizeVerCursor
                                function target(mouse) {
                                    const y = mapToItem(list.contentItem, mouse.x, mouse.y).y
                                    return Math.max(0, Math.min(list.count - 1, Math.floor(y / root.rowHeight)))
                                }
                                onPressed: mouse => list.dropRow = row.index
                                onPositionChanged: mouse => list.dropRow = target(mouse)
                                onReleased: mouse => {
                                    const to = target(mouse)
                                    list.dropRow = -1
                                    if (to !== row.index)
                                        root.player.moveTrack(row.index, to)
                                }
                                onCanceled: list.dropRow = -1
                            }
                        }
                        LText {
                            Layout.fillWidth: true
                            text: row.title
                            elide: Text.ElideRight
                            color: row.ink
                            font.bold: row.current
                        }
                        LText {
                            objectName: "audioTrackTime-" + row.index
                            text: root.clock(row.duration)
                            color: row.ink
                            opacity: 0.8
                            font.pixelSize: Theme.fontCaption
                        }
                        RemoveButton {
                            objectName: "audioTrackRemove-" + row.index
                            label: "✕"
                            labelColor: armed ? Theme.warnText : row.ink
                            Accessible.name: armed ? qsTr("Click again to remove") : qsTr("Remove %1").arg(row.title)
                            onConfirmed: root.player.removeTrack(row.index)
                        }
                    }
                }

                // A line where a dragged track would go.
                Rectangle {
                    visible: list.dropRow >= 0
                    parent: list.contentItem
                    x: 0
                    width: list.width
                    height: 2
                    color: Theme.accent
                    y: list.dropRow * root.rowHeight
                    z: 5
                }
            }

            LText {
                anchors.centerIn: parent
                visible: list.count === 0
                text: root.player.playlistId === "" ? qsTr("Make a playlist first")
                                                    : qsTr("Drop audio files here, or use Add music…")
                color: Theme.textMuted
                font.pixelSize: Theme.fontCaption
            }

            DropArea {
                id: drop
                objectName: "audioDrop"
                anchors.fill: parent
                keys: ["text/uri-list"]
                onDropped: dropEvent => {
                    if (dropEvent.hasUrls)
                        root.player.addFiles(dropEvent.urls)
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Small {
                objectName: "audioAdd"
                text: qsTr("Add music…")
                enabled: root.player.playlistId !== ""
                opacity: enabled ? 1 : 0.5
                // No file window without a screen (tests, CI): files come
                // through player.addFiles then.
                onClicked: if (Qt.platform.pluginName !== "offscreen") addDialog.active = true
            }
        }
    }

    // Dialogs are created only when used.
    Loader {
        id: addDialog
        active: false
        sourceComponent: FileDialog {
            title: qsTr("Add music to the playlist")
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
