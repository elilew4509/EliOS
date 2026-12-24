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
            property color ink: "#1c2026"
            anchors { top: parent.top; left: parent.left; right: parent.right; bottom: bar.top }
            fillColor: Theme.background; colour: ink; thickness: 5
        }
        Label { x: 22; y: 8; visible: text; text: root.message; color: "#b93a2c" }
        Rectangle {
            id: bar
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: 68; color: Theme.background
            readonly property bool tight: width < 900
            Row {
                anchors.centerIn: parent; spacing: bar.tight ? 14 : 28
                Row {
                    spacing: 6
                    Repeater {
                        model: ["pen", "marker", "eraser"]
                        PushButton { required property string modelData; glyph: modelData; primary: pad.tool === modelData; onClicked: pad.tool = modelData }
                    }
                }
                Row {
                    spacing: 2
                    Repeater {
                        model: ["#1c2026", "#c8412f", "#e08a4f", "#d4a72c", "#3f8f5b", "#2f77b5", "#7a5cc0"]
                        Item {
                            id: swatch
                            required property string modelData
                            readonly property bool chosen: Qt.colorEqual(pad.ink, modelData) && pad.tool !== "eraser"
                            width: bar.tight ? 40 : 48; height: 48
                            Rectangle { anchors.centerIn: parent; width: swatch.chosen ? 38 : 30; height: width; radius: width / 2; color: swatch.modelData; border { width: swatch.chosen ? 3 : 1; color: swatch.chosen ? Theme.text : Theme.muted } }
                            TapHandler { onTapped: { pad.ink = swatch.modelData; if (pad.tool === "eraser") pad.tool = "pen"; } }
                            Accessible.role: Accessible.Button
                            Accessible.name: modelData
                        }
                    }
                }
                Row {
                    spacing: 6
                    Repeater {
                        model: [2.5, 5, 10]
                        Rectangle {
                            id: size
                            required property real modelData
                            width: 48; height: 48; radius: Theme.radius; color: pad.thickness === modelData ? Theme.raised : Theme.background
                            Rectangle { anchors.centerIn: parent; width: 4 + size.modelData * 1.8; height: width; radius: width / 2; color: Theme.text }
                            TapHandler { onTapped: pad.thickness = size.modelData }
                        }
                    }
                }
            }
        }
    }
    Dialog {
        id: ask
        title: qsTr("Throw this sketch away?")
        PushButton { width: parent.width; danger: true; text: qsTr("Move to trash"); onClicked: { ask.close(); root.message = root.file ? FileSystem.trash(root.file) : ""; if (!root.message) { root.drawing = false; root.files = root.all(); } } }
        PushButton { width: parent.width; text: qsTr("Keep it"); onClicked: ask.close() }
    }
}
