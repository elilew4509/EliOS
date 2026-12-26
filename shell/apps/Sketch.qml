// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
AppWindow {
    id: root
    property string file: ""
    property bool drawing: false
    property string message: ""
    property var files: all()
    title: drawing ? "" : qsTr("Sketch")
    canGoBack: drawing
    onBack: () => { if (ask.visible) { ask.close(); return true; } if (!drawing) return false; if (keep()) { drawing = false; files = all(); } return true; }
    onActiveChanged: if (!active) keep()
    onClosing: event => { event.accepted = keep(); message = event.accepted ? "" : message; }
    function all() { return FileSystem.pictures(FileSystem.home + "/Pictures/Sketches", false); }
    // By itself, on leaving. A sheet that nobody drew on never becomes a file.
    function keep() {
        if (!drawing || !pad.modified || pad.blank) return true;
        if (!file) file = pad.create();
        message = pad.save(file);
        return message === "";
    }
    function start(path) { message = ""; file = path; drawing = true; if (!pad.load(path)) message = qsTr("This sketch can't be opened."); }
    actions: [
        PushButton { visible: root.drawing; glyph: "undo"; enabled: pad.canUndo; onClicked: pad.undo() },
        PushButton { visible: root.drawing; glyph: "redo"; enabled: pad.canRedo; onClicked: pad.redo() },
        PushButton { visible: root.drawing; glyph: "trash"; onClicked: ask.open() },
        PushButton { visible: !root.drawing; glyph: "plus"; primary: true; onClicked: root.start("") }
    ]
    PictureGrid {
        anchors { fill: parent; leftMargin: 16; rightMargin: 6 }
        visible: !root.drawing; shape: 0.68
        model: visible ? root.files : []
        onChosen: index => root.start(root.files[index])
    }
    Empty { visible: !root.drawing && !root.files.length; glyph: "pen"; title: qsTr("No sketches yet"); detail: qsTr("Tap + for a sheet of paper. Sketches are saved by themselves, as pictures.") }

    Item {
        anchors.fill: parent
        visible: root.drawing
        SketchPad {
            id: pad
            anchors { top: parent.top; left: parent.left; right: parent.right; bottom: bar.top }
            fillColor: Theme.background; tool: bar.tool; colour: bar.ink; thickness: bar.thickness
        }
        Label { x: 22; y: 8; visible: text; text: root.message; color: "#b93a2c" }
        InkBar { id: bar; anchors { left: parent.left; right: parent.right; bottom: parent.bottom } }
    }
    Dialog {
        id: ask
        title: qsTr("Throw this sketch away?")
        PushButton { width: parent.width; danger: true; text: qsTr("Move to trash"); onClicked: { ask.close(); root.message = root.file ? FileSystem.trash(root.file) : ""; if (!root.message) { root.drawing = false; root.files = root.all(); } } }
        PushButton { width: parent.width; text: qsTr("Keep it"); onClicked: ask.close() }
    }
}
