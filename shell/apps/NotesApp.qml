// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
import "cards.mjs" as Pile
AppWindow {
    id: root
    readonly property bool wide: width >= 760
    property string file: ""        // of the open note
    property bool open: false
    property bool dirty: false
    property string was: ""         // what the file holds, as far as we know
    property bool filling: false
    property string message: ""
    property var notes: Notes.list()
    // Two lines like "mitosis – division of a cell" make a pile of cards to practice with.
    property var cards: []
    Timer { id: reader; interval: 400; onTriggered: root.cards = root.open ? Pile.read(edit.text) : [] } // not at every letter
    property var practice: null // the cards on the table
    title: practice ? qsTr("Cards") : wide || !open ? qsTr("Notes") : ""
    canGoBack: practice !== null || !wide && open
    onKey: event => practice !== null && table.item.key(event)
    onBack: () => { if (practice) { practice = null; return true; } if (air.visible) { air.close(); return true; } if (removal.visible) { removal.close(); return true; } if (paper.visible) { paper.close(); return true; } if (!canGoBack) return false; leave(); return true; }
    actions: [
        PushButton { visible: root.open && !root.practice && root.cards.length > 1; glyph: "cards"; onClicked: { root.keep(); edit.focus = false; Qt.inputMethod.hide(); root.practice = Pile.read(edit.text); } Accessible.name: qsTr("Cards") },
        PushButton { visible: root.open && !root.practice; glyph: "check-list"; onClicked: root.toggleList() },
        PushButton { visible: root.open && !root.practice; glyph: "file"; onClicked: paper.start() },
        PushButton { visible: root.open && !root.practice; glyph: "trash"; onClicked: root.dirty || root.file ? removal.open() : root.leave() },
        PushButton { glyph: "plus"; primary: true; visible: !root.practice && (root.wide || !root.open); onClicked: root.begin() }
    ]
    onActiveChanged: if (active) { again(); refresh(); } else keep()
    onClosing: event => { keep(); event.accepted = message === ""; message = ""; }
    Component.onCompleted: if (wide && notes.length) show(notes[0].path)
    Asked { onCame: what => { root.practice = null; search.text = ""; root.show(what); } } // from the search

    Shortcut { sequences: [StandardKey.New]; onActivated: root.begin() }
    Shortcut { sequences: [StandardKey.Find]; onActivated: { if (!root.wide && root.open) root.leave(); search.input.forceActiveFocus(); } }

    function refresh() { notes = Notes.list(search.text); }
    function fill(text) { filling = true; edit.text = text; filling = false; dirty = false; flick.contentY = 0; }
    function show(path) {
        keep(); edit.focus = false;
        const r = TextFile.load(path);
        message = r.error; edit.readOnly = r.error !== "";
        file = path; open = true;
        fill(r.text); was = r.text;
    }
    // Another app may have written into the open note: Dictionary does. Without this the next letter would undo that.
    function again() {
        if (!file || dirty) return;
        const r = TextFile.load(file), at = edit.cursorPosition, y = flick.contentY;
        if (r.error || r.text === was) return;
        fill(r.text); was = r.text;
        edit.cursorPosition = Math.min(at, edit.length); flick.contentY = Math.min(y, Math.max(0, flick.contentHeight - flick.height));
    }
    function begin() { keep(); message = ""; file = ""; open = true; edit.readOnly = false; fill(""); edit.forceActiveFocus(); }
    function leave() { keep(); open = false; edit.focus = false; file = ""; fill(""); }
    // Written by itself, a moment after the last letter. An empty new note never becomes a file.
    function keep() {
        saver.stop();
        if (!dirty || (!file && !edit.text.trim()))
            return;
        if (!file)
            file = Notes.create();
        message = TextFile.save(file, edit.text);
        if (!message) { dirty = false; was = edit.text; refresh(); }
    }
    function when(date) {
        const day = d => new Date(d.getFullYear(), d.getMonth(), d.getDate()).getTime(), ago = Math.round((day(new Date()) - day(date)) / 86400000);
        return ago <= 0 ? Theme.time(Qt.formatTime(date, "HH:mm")) : ago === 1 ? qsTr("Yesterday") : date.toLocaleDateString(Qt.locale(), date.getFullYear() === new Date().getFullYear() ? "d MMM" : "d MMM yyyy");
    }
    function lineStart(at) { return edit.text.lastIndexOf("\n", at - 1) + 1; }
    function replaceBox(at, box) { const c = edit.cursorPosition; edit.remove(at, at + 1); edit.insert(at, box); edit.cursorPosition = c; }
    function toggleList() {
        const at = lineStart(edit.cursorPosition), box = "☐☑".includes(edit.text.charAt(at) || "x");
        if (box) edit.remove(at, at + (edit.text.charAt(at + 1) === " " ? 2 : 1)); else edit.insert(at, "☐ ");
        edit.forceActiveFocus();
    }
    Timer { id: saver; interval: 900; onTriggered: root.keep() }

    // The list.
    Item {
        id: side
        visible: root.wide || !root.open
        width: root.wide ? 330 : parent.width; height: parent.height
        Field {
            id: search
            x: 14; width: parent.width - 28; color: Theme.surface; placeholder: qsTr("Search notes")
            onTextChanged: root.refresh()
        }
        ListView {
            highlightFollowsCurrentItem: false
            id: list
            anchors { fill: parent; topMargin: 60; leftMargin: 14; rightMargin: 14 }
            clip: true; spacing: 4; model: root.notes
            delegate: Rectangle {
                id: entry
                required property var modelData
                width: list.width; height: 78
                color: tap.pressed ? Theme.pressed : root.wide && root.file === modelData.path ? Theme.raised : Theme.background
                Rectangle { width: 4; height: parent.height; visible: root.wide && root.file === entry.modelData.path; color: Theme.accent }
                TapHandler { id: tap; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.show(entry.modelData.path) }
                Label { x: 14; y: 13; width: parent.width - 28 - date.width - 8; text: entry.modelData.title || qsTr("Empty note"); font.weight: Font.Bold }
                Label { id: date; anchors { right: parent.right; rightMargin: 14 } y: 15; text: root.when(entry.modelData.modified); color: Theme.muted; size: Theme.small }
                Label { x: 14; y: 42; width: parent.width - 28; text: entry.modelData.preview || qsTr("No more text"); color: Theme.muted; size: 14 }
            }
        }
        Empty { visible: !list.count; glyph: search.text ? "search" : "text"; title: search.text ? qsTr("Nothing found") : qsTr("No notes yet"); detail: search.text ? "" : qsTr("Tap + to write one. Notes are kept as text files in Documents.") }
    }
    // The paper.
    Rectangle {
        visible: root.wide || root.open
        x: root.wide ? 330 : 0; width: parent.width - x; height: parent.height
        color: Theme.surface
        Rectangle { visible: root.wide; anchors { right: parent.right; bottom: parent.bottom; top: parent.top } width: 20; color: Theme.surface }
        Rectangle { visible: root.wide; anchors { left: parent.left; bottom: parent.bottom; right: parent.right } height: 20; color: Theme.surface }
        Label { id: note; visible: text; x: 32; height: visible ? 40 : 0; width: parent.width - 64; text: root.message; color: Theme.danger }
        Flickable {
            id: flick
            visible: root.open
            anchors { top: note.bottom; topMargin: 6; left: parent.left; right: parent.right; bottom: parent.bottom }
            contentHeight: Math.max(height, edit.implicitHeight); clip: true; boundsBehavior: Flickable.StopAtBounds
            TextEdit {
                id: edit
                readonly property real inset: Math.max(28, (flick.width - 680) / 2)
                width: flick.width; height: Math.max(implicitHeight, flick.height); topPadding: 18; bottomPadding: 60; leftPadding: inset; rightPadding: inset
                textFormat: TextEdit.PlainText; wrapMode: TextEdit.Wrap
                color: Theme.text; selectionColor: Theme.accent; selectedTextColor: Theme.inverse
                font { family: Theme.face(18); pixelSize: Theme.snap(18) }
                onTextChanged: { reader.restart(); if (!root.filling) { root.dirty = true; saver.restart(); } }
                onCursorRectangleChanged: {
                    const r = cursorRectangle;
                    if (r.y < flick.contentY) flick.contentY = r.y; else if (r.y + r.height + 24 > flick.contentY + flick.height) flick.contentY = r.y + r.height + 24 - flick.height;
                }
                TextTools { id: tools; flick: flick; spells: Config.spelling && ["", "en"].includes(Config.suggestions) }
                // Return goes on with a list; on an empty line of it, it ends the list.
                Keys.onReturnPressed: event => {
                    const at = root.lineStart(cursorPosition), line = text.slice(at, cursorPosition);
                    event.accepted = /^[☐☑]/.test(line);
                    if (event.accepted) { if (line.trim().length === 1) remove(at, cursorPosition); else insert(cursorPosition, "\n☐ "); }
                }
                // A tap on the box ticks it, and opens no keyboard.
                MouseArea {
                    x: edit.inset - 14; width: 46; height: parent.height
                    onPressed: mouse => { const at = root.lineStart(edit.positionAt(edit.inset + 2, mouse.y)); box = "☐☑".indexOf(edit.text.charAt(at) || "x"); mouse.accepted = box >= 0; start = at; }
                    property int box: -1
                    property int start: 0
                    onClicked: root.replaceBox(start, box ? "☐" : "☑")
                }
            }
            NoteStyle { document: edit.textDocument; muted: Theme.muted; accent: Theme.accent; spelling: tools.spells; cursor: edit.activeFocus ? edit.cursorPosition : -1 }
            Label { visible: root.open && !edit.text && !edit.preeditText; x: edit.inset; y: 18; text: qsTr("Title"); color: Theme.muted; size: 28; font.weight: Font.Bold }
        }
        Empty { visible: !root.open && root.wide; glyph: "text"; title: qsTr("No note open"); detail: qsTr("Choose one on the left, or tap + to write.") }
    }
    Loader {
        id: table
        anchors.fill: parent; active: root.practice !== null
        sourceComponent: Cards { all: root.practice || []; onDone: root.practice = null }
    }
    Dialog {
        id: paper
        property string made: ""
        property string problem: ""
        property int words: 0
        function start() { root.keep(); edit.focus = false; made = problem = ""; words = Paper.words(edit.text); open(); }
        function make(word) { const r = Paper.make(edit.text, word, Config.doubleSpaced); made = r.path; problem = r.error; }
        title: made ? qsTr("Saved in Downloads") : qsTr("Make a file of this note")
        Label { width: parent.width; wrapMode: Text.Wrap; text: paper.made ? paper.made.split("/").pop() : qsTr("%n words", "", paper.words) }
        Label { visible: !paper.made; width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; size: Theme.small; text: qsTr("# begins a heading, - or 1. a list; **bold** and *italic*. The first line is the title.") }
        Label { visible: text; width: parent.width; wrapMode: Text.Wrap; color: Theme.danger; text: paper.problem }
        Row2 { visible: !paper.made; title: qsTr("Double spaced"); Toggle { checked: Config.doubleSpaced; onToggled: on => Config.doubleSpaced = on } }
        Row {
            visible: !paper.made; width: parent.width; spacing: 12
            PushButton { width: (parent.width - 12) / 2; primary: true; text: qsTr("Word file"); onClicked: paper.make(true) }
            PushButton { width: (parent.width - 12) / 2; primary: true; text: "PDF"; onClicked: paper.make(false) }
        }
        PushButton { visible: paper.made; width: parent.width; primary: true; text: qsTr("Look at it"); onClicked: { const f = paper.made; paper.close(); Applications.launch("elios-reader", f); } }
        PushButton { visible: paper.made; width: parent.width; glyph: "exchange"; text: air.title; onClicked: { const f = paper.made; paper.close(); air.begin([f]); } }
        PushButton { width: parent.width; text: paper.made ? qsTr("Done") : qsTr("Cancel"); onClicked: paper.close() }
    }
    OverWifi { id: air }
    Dialog {
        id: removal
        title: qsTr("Move this note to the trash?")
        PushButton { width: parent.width; danger: true; text: qsTr("Move to trash"); onClicked: { root.dirty = false; const f = root.file; removal.close(); if (f) root.message = FileSystem.trash(f); if (!root.message) root.leave(); root.refresh(); } }
        PushButton { width: parent.width; text: qsTr("Keep it"); onClicked: removal.close() }
    }
}
