// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import EliOS.System
// Selecting by touch, for a TextEdit or TextInput: put it inside. Hold or tap twice for a word, then drag its ends.
Item {
    id: root
    readonly property Item edit: parent
    property Flickable flick: null   // that the edit is in, if it scrolls
    readonly property bool secret: edit.echoMode !== undefined && edit.echoMode !== TextInput.Normal
    readonly property bool some: edit.selectionStart !== edit.selectionEnd
    property bool open: false        // the menu
    property bool byTouch: false     // this selection was: only then it has handles
    property bool dragging: false
    readonly property Item over: Window.contentItem
    readonly property string known: { // the selection, if the dictionary has it
        const w = open && some && !secret && edit.selectionEnd - edit.selectionStart < 60 ? edit.selectedText.trim() : "";
        return w && !/[\n\d]/.test(w) && Meanings.look(w).word !== undefined ? w : "";
    }
    // A misspelled word gets a menu of its own; "..." shows the usual one.
    property bool spells: false
    property bool usual: false
    readonly property string bad: spells && !usual && open && some && edit.selectionEnd - edit.selectionStart < 60 && Spelling.wrong(edit.selectedText) ? edit.selectedText : ""
    function correct(word) { const at = edit.selectionStart; root.close(); edit.remove(at, edit.selectionEnd); edit.insert(at, word); }
    onOpenChanged: if (!open) usual = false
    Loader { id: meaning; active: false; parent: root.over; anchors.fill: parent; z: 22; sourceComponent: LookUp { cards: Meanings.notes } }
    anchors.fill: parent

    function show(x, y) {
        edit.forceActiveFocus();
        const at = edit.positionAt(x, y), inside = edit.selectionStart <= at && at <= edit.selectionEnd;
        if (!some || !inside) {
            edit.cursorPosition = at;
            if (!secret && /\S/.test(edit.getText(Math.max(0, at - 1), at + 1)))
                edit.selectWord();
        }
        kept = [edit.selectionStart, edit.selectionEnd];
        byTouch = true;
        open = true;
    }
    // The edit takes the end of the touch for a tap, which ends a selection.
    property var kept: null
    function keep() {
        if (kept && open)
            select(kept[0], kept[1]);
        kept = null;
    }
    // Not edit.select(): that one says textChanged, though nothing has changed.
    function select(anchor, end) { edit.cursorPosition = anchor; edit.moveCursorSelection(end); }
    function close() { open = false; byTouch = false; }
    // A place in the edit, on the window. It moves with the scrolling, so the bindings below name what it depends on.
    function place(position, dependencies) {
        const r = edit.positionToRectangle(position), p = edit.mapToItem(over, r.x, r.y);
        return Qt.rect(p.x, p.y, r.width, r.height);
    }
    readonly property real moves: (flick ? flick.contentY + flick.height : 0) + edit.width + edit.height
    readonly property rect from: byTouch ? place(edit.selectionStart, moves) : Qt.rect(0, 0, 0, 0)
    readonly property rect to: byTouch ? place(edit.selectionEnd, moves) : Qt.rect(0, 0, 0, 0)
    readonly property rect visibleArea: {
        const it = flick || edit, p = moves ? it.mapToItem(over, 0, 0) : Qt.point(0, 0);
        return Qt.rect(p.x, p.y, it.width, it.height);
    }

    TapHandler {
        id: tap
        longPressThreshold: 0.4
        onPressedChanged: if (!pressed && root.kept) Qt.callLater(root.keep)
        onLongPressed: root.show(point.position.x, point.position.y)
        onTapped: (point, button) => {
            if (tapCount === 2) { root.show(point.position.x, point.position.y); Qt.callLater(root.keep); }
            else if (tapCount === 1) root.close();
        }
    }
    Connections {
        target: root.edit
        function onTextChanged() { root.close(); }
        function onActiveFocusChanged() { if (!root.edit.activeFocus) { root.close(); root.edit.deselect(); } }
    }

    component Handle: Item {
        id: handle
        property bool last: false
        readonly property rect at: last ? root.to : root.from
        parent: root.over
        visible: root.byTouch && root.some && root.edit.activeFocus && at.y + at.height > root.visibleArea.y && at.y < root.visibleArea.y + root.visibleArea.height
        width: 48; height: 52; z: 20
        x: at.x - width / 2; y: at.y + at.height - 6
        Rectangle { x: parent.width / 2 - 1; y: 6 - handle.at.height; width: 2; height: handle.at.height + 12; color: Theme.accent }
        Rectangle { x: parent.width / 2 - 8; y: 16; width: 16; height: 16; color: Theme.background; border { width: 2; color: Theme.accent } }
        MouseArea {
            anchors.fill: parent
            preventStealing: true
            property real dx
            property real dy
            property int other
            onPressed: mouse => {
                const p = mapToItem(root.over, mouse.x, mouse.y);
                dx = p.x - handle.at.x; dy = p.y - handle.at.y - handle.at.height / 2;
                other = handle.last ? root.edit.selectionStart : root.edit.selectionEnd;
                root.dragging = true;
                root.select(other, handle.last ? root.edit.selectionEnd : root.edit.selectionStart);
            }
            onPositionChanged: mouse => {
                const p = mapToItem(root.edit, mouse.x, mouse.y), at = root.edit.positionAt(p.x - dx, p.y - dy);
                if (at !== other)
                    root.edit.moveCursorSelection(at); // the cursor goes with the finger, and the edit's Flickable with the cursor
            }
            onReleased: { root.dragging = false; root.open = true; }
            onCanceled: root.dragging = false
        }
    }
    Handle {}
    Handle { last: true }

    Rectangle {
        id: menu
        parent: root.over
        z: 21
        visible: root.open && !root.dragging && root.edit.activeFocus
        width: row.width + 12; height: 60
        // Above the selection, or below it if there is no room.
        readonly property real above: root.from.y - height - 10
        x: Math.max(8, Math.min(root.over ? root.over.width - width - 8 : 0, (root.from.x + (root.to.y > root.from.y ? root.from.x : root.to.x)) / 2 - width / 2))
        y: above >= root.visibleArea.y - height ? Math.max(4, above) : Math.min(root.to.y + root.to.height + 30, (root.over ? root.over.height : 0) - height - 8)
        color: Theme.surface
        border { width: 1; color: Theme.accent }
        MouseArea { anchors.fill: parent }
        Row {
            id: row
            x: 6; y: 6; spacing: 6
            Repeater {
                model: root.bad ? Spelling.instead(root.bad) : []
                PushButton { required property string modelData; text: modelData; activeFocusOnTab: false; onClicked: root.correct(modelData) }
            }
            PushButton { visible: root.bad !== ""; text: qsTr("It's right"); activeFocusOnTab: false; onClicked: { const w = root.bad; root.close(); Spelling.allow(w); } }
            PushButton { visible: root.bad !== ""; glyph: "more"; activeFocusOnTab: false; onClicked: root.usual = true; Accessible.name: qsTr("More") }
            PushButton { visible: root.bad === "" && root.some && !root.secret && !root.edit.readOnly; text: qsTr("Cut"); activeFocusOnTab: false; onClicked: { root.edit.cut(); root.close(); } }
            PushButton { visible: root.bad === "" && root.some && !root.secret; text: qsTr("Copy"); activeFocusOnTab: false; onClicked: { root.edit.copy(); root.edit.deselect(); root.close(); } }
            PushButton { visible: root.bad === "" && root.edit.canPaste && !root.edit.readOnly; text: qsTr("Paste"); activeFocusOnTab: false; onClicked: { root.edit.paste(); root.close(); } }
            PushButton { visible: root.bad === "" && root.edit.length > 0 && !root.secret && root.edit.selectionEnd - root.edit.selectionStart < root.edit.length; text: qsTr("Select all"); activeFocusOnTab: false; onClicked: { root.edit.selectAll(); root.byTouch = true; } }
            PushButton { visible: root.known !== ""; text: qsTr("Look up"); activeFocusOnTab: false; onClicked: { const w = root.known; root.close(); meaning.active = true; meaning.item.ask([w]); } }
        }
    }
}
