import QtQuick

// Puts text on the clipboard (Qt Quick only does it through a text item).
TextEdit {
    function put(words) {
        text = words
        selectAll()
        copy()
        text = ""
    }
    visible: false
}
