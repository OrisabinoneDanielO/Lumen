import QtQuick
import QtQuick.Layouts

// The quick finder (Ctrl+K or Ctrl+F): one box that finds songs (title,
// author, lyrics), Bible passages, media, presentations and plan items. Up
// and Down move, Enter puts the chosen one in Preview, Shift+Enter shows it
// now, Alt+Enter adds it to the plan, Escape closes. Keys typed here never
// reach the show.
GlassPopup {
    id: root

    required property QtObject controller
    property QtObject scripture: null // the Bibles, or null
    signal closeRequested()
    growFrom: Item.Top
    solidRadius: 10

    height: column.implicitHeight + 2 * Theme.popoverPadding

    property var results: []
    property int current: 0
    // Finding verses by their words reads the whole Bible: only when asked.
    property string verseQuery: ""
    property string status: ""
    readonly property bool pending: debounce.running

    function open() {
        input.text = ""
        results = []
        current = 0
        verseQuery = ""
        status = ""
        input.forceActiveFocus()
    }

    function groupName(kind) {
        switch (kind) {
        case "passage":
        case "verse":
        case "words": return qsTr("SCRIPTURE")
        case "song": return qsTr("SONGS")
        case "media": return qsTr("MEDIA")
        case "deck": return qsTr("PRESENTATIONS")
        default: return qsTr("SERVICE PLAN")
        }
    }

    function search() {
        debounce.stop()
        const query = input.text.trim()
        const found = []
        status = ""
        if (query !== "") {
            const bibles = root.scripture !== null && root.scripture.available
            if (bibles && root.scripture.isReference(query)) {
                const passage = root.scripture.find(query)
                if (passage.ok)
                    found.push({ kind: "passage", title: passage.label + " (" + passage.translation + ")",
                                 reference: passage.label,
                                 detail: passage.verses.length > 0 ? passage.verses[0].text : "" })
            }
            for (const result of root.controller.quickFind(query))
                found.push(result)
            if (bibles && !root.scripture.isReference(query) && query.length >= 3) {
                if (verseQuery === query) {
                    const answer = root.scripture.find(query)
                    if (answer.ok && answer.kind === "words") {
                        for (const hit of answer.results.slice(0, 8))
                            found.push({ kind: "verse", title: hit.label, reference: hit.label, detail: hit.text })
                        if (answer.results.length === 0)
                            status = answer.summary
                    }
                } else {
                    found.push({ kind: "words", title: qsTr("Find verses with “%1”").arg(query), detail: "" })
                }
            }
        }
        results = found
        current = 0
        list.positionViewAtBeginning()
    }

    // how: "preview", "live" or "plan".
    function choose(how) {
        if (pending)
            search()
        const result = results[current]
        if (!result)
            return
        if (result.kind === "words") {
            verseQuery = input.text.trim()
            const at = current
            search()
            current = Math.min(at, Math.max(0, results.length - 1))
            list.positionViewAtIndex(current, ListView.Contain)
            return
        }
        const scriptural = result.kind === "passage" || result.kind === "verse"
        if (how === "plan") {
            if (result.kind === "plan")
                return
            let added = false
            if (scriptural) {
                root.scripture.lookup(result.reference)
                added = root.scripture.addToPlan()
            } else {
                added = root.controller.quickAdd(result.kind, result.id)
            }
            status = added ? qsTr("Added to the plan: %1").arg(result.title)
                           : qsTr("Not added to the plan")
            return
        }
        const live = how === "live" && root.controller.mode !== "edit"
        let done = false
        if (scriptural) {
            done = root.scripture.previewTyped(result.reference)
            if (done && live)
                done = root.scripture.showNow()
        } else {
            done = root.controller.quickOpen(result.kind, result.id, result.row, live)
        }
        if (done)
            root.closeRequested()
        else
            status = qsTr("It could not be opened")
    }

    function move(by) {
        if (results.length === 0)
            return
        current = (current + by + results.length) % results.length
        list.positionViewAtIndex(current, ListView.Contain)
    }

    Timer {
        id: debounce
        interval: 100
        onTriggered: root.search()
    }

    ColumnLayout {
        id: column
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: Theme.popoverPadding
        spacing: Theme.space2

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: Theme.controlLarge
            radius: Theme.controlRadius
            color: Theme.window
            border.color: Theme.next
            TextInput {
                id: input
                objectName: "quickFinderInput"
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                verticalAlignment: TextInput.AlignVCenter
                color: Theme.text
                selectionColor: Theme.next
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontTitle
                clip: true
                Accessible.role: Accessible.EditableText
                Accessible.name: placeholder.text
                onTextChanged: debounce.restart()
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Escape)
                        root.closeRequested()
                    else if (event.key === Qt.Key_Down)
                        root.move(1)
                    else if (event.key === Qt.Key_Up)
                        root.move(-1)
                    else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter)
                        root.choose(event.modifiers & Qt.AltModifier ? "plan"
                                    : event.modifiers & Qt.ShiftModifier ? "live" : "preview")
                    else
                        return
                    event.accepted = true
                }
            }
            LText {
                id: placeholder
                anchors.fill: input
                verticalAlignment: Text.AlignVCenter
                visible: input.text === ""
                text: qsTr("Find a song, a verse, media or a plan item")
                color: Theme.textMuted
            }
        }

        ListView {
            id: list
            objectName: "quickFinderResults"
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(contentHeight, Math.max(120, root.maxListHeight))
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: root.results
            delegate: Column {
                id: entry
                required property int index
                required property var modelData
                width: list.width
                SectionLabel {
                    visible: entry.index === 0
                             || root.groupName(entry.modelData.kind) !== root.groupName(root.results[entry.index - 1].kind)
                    height: visible ? implicitHeight + 10 : 0
                    verticalAlignment: Text.AlignBottom
                    bottomPadding: 2
                    text: root.groupName(entry.modelData.kind)
                }
                Rectangle {
                    objectName: "quickResult-" + entry.index
                    readonly property string kind: entry.modelData.kind
                    readonly property string title: entry.modelData.title
                    width: parent.width
                    height: 40
                    radius: 6
                    color: entry.index === root.current ? Theme.rowSelected
                           : rowMouse.containsMouse ? Theme.raised : "transparent"
                    Accessible.role: Accessible.ListItem
                    Accessible.name: title
                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            root.current = entry.index
                            root.choose("preview")
                        }
                    }
                    Column {
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.right: addButton.left
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        LText {
                            width: parent.width
                            text: entry.modelData.title
                            color: entry.index === root.current ? Theme.chosenText : Theme.text
                        }
                        LText {
                            width: parent.width
                            visible: text !== ""
                            text: entry.modelData.detail || ""
                            font.pixelSize: Theme.fontCaption
                            color: Theme.textMuted
                        }
                    }
                    LButton {
                        id: addButton
                        objectName: "quickAdd-" + entry.index
                        anchors.right: parent.right
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        visible: entry.modelData.kind !== "plan" && entry.modelData.kind !== "words"
                        width: visible ? implicitWidth : 0
                        size: "small"
                        text: qsTr("+ Add")
                        tip: qsTr("Add to plan")
                        onClicked: {
                            root.current = entry.index
                            root.choose("plan")
                            input.forceActiveFocus()
                        }
                    }
                }
            }
        }

        LText {
            objectName: "quickFinderStatus"
            Layout.fillWidth: true
            visible: text !== ""
            text: root.status !== "" ? root.status
                  : input.text.trim() !== "" && root.results.length === 0 && !debounce.running ? qsTr("Nothing found") : ""
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            font.pixelSize: Theme.fontCaption
            color: Theme.textMuted
        }
        LText {
            Layout.fillWidth: true
            text: qsTr("Enter: Preview · Shift+Enter: Live · Alt+Enter: Add to plan · Esc: Close")
            wrapMode: Text.WordWrap
            elide: Text.ElideNone
            font.pixelSize: Theme.fontCaption
            color: Theme.textMuted
        }
    }
    // The list scrolls rather than run off the window.
    readonly property real maxListHeight: roomBelow - 130
}
