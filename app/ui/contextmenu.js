.pragma library

// The Menu key and Shift+F10: the menu of the list item that holds the
// keyboard (the nearest ancestor with a ContextArea). False if none has one.
function openFocused(item) {
    for (; item; item = item.parent) {
        for (let i = 0; i < item.children.length; ++i) {
            const child = item.children[i]
            if (child.isContextArea === true && child.visible && child.enabled) {
                child.openFromKeyboard()
                return true
            }
        }
    }
    return false
}
