// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
AppWindow {
    id: root
    property string file: Arguments[0] || ""
    property bool changed: false
    property string message: ""
    title: (file ? file.split("/").pop() : qsTr("New text")) + (changed ? " •" : "")
    actions: [PushButton { text: qsTr("Save"); primary: root.changed; enabled: root.changed; onClicked: root.save() }]
    function save() {
        if (!file) { nameDialog.open(); name.input.forceActiveFocus(); return; }
        message = TextFile.save(file, edit.text);
        if (!message) changed = false;
    }
    Shortcut { sequences: [StandardKey.Save]; enabled: root.changed; onActivated: root.save() }
    onBack: () => { if (!nameDialog.visible) return false; nameDialog.close(); return true; }
    onClosing: event => { if (changed && !leave.visible) { event.accepted = false; leave.open(); } }
    Component.onCompleted: {
        if (!file) return;
        const r = TextFile.load(file);
        message = r.error;
        edit.readOnly = r.error !== "";
        edit.text = r.text;
        changed = false;
    }
    Label { id: note; visible: text; x: 22; height: visible ? 36 : 0; width: parent.width - 44; text: root.message; color: Theme.danger }
    Flickable {
        id: flick
        anchors { top: note.bottom; left: parent.left; right: parent.right; bottom: parent.bottom; margins: 8 }
        contentHeight: Math.max(height, edit.implicitHeight); clip: true; boundsBehavior: Flickable.StopAtBounds
        TextEdit {
            id: edit
            width: flick.width; height: Math.max(implicitHeight, flick.height); padding: 14
            textFormat: TextEdit.PlainText; wrapMode: TextEdit.Wrap; focus: true
            color: Theme.text; selectionColor: Theme.accent; selectedTextColor: Theme.inverse
            font { family: Theme.face(17); pixelSize: Theme.snap(17) }
            onTextChanged: root.changed = true
            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhMultiLine // also for lists and settings of programs
            TextTools { flick: flick }
            onCursorRectangleChanged: {
                const r = cursorRectangle;
                if (r.y < flick.contentY) flick.contentY = r.y;
                else if (r.y + r.height > flick.contentY + flick.height) flick.contentY = r.y + r.height - flick.height;
            }
        }
    }
    Dialog {
        id: nameDialog
        title: qsTr("Save as")
        property string problem: ""
        function save() {
            const path = FileSystem.home + "/" + name.text;
            problem = !name.text.trim() || name.text.includes("/") ? qsTr("That name can't be used.") : TextFile.exists(path) ? qsTr("Something with that name is already here.") : TextFile.save(path, edit.text);
            if (!problem) { root.file = path; root.changed = false; close(); }
        }
        Field { id: name; width: parent.width; placeholder: qsTr("notes.txt"); onAccepted: nameDialog.save() }
        Label { visible: text; text: nameDialog.problem; color: Theme.danger; width: parent.width; wrapMode: Text.Wrap }
        PushButton { width: parent.width; primary: true; text: qsTr("Save"); onClicked: nameDialog.save() }
    }
    Dialog {
        id: leave
        title: qsTr("Close without saving?")
        PushButton { width: parent.width; text: qsTr("Keep editing"); primary: true; onClicked: leave.close() }
        PushButton { width: parent.width; text: qsTr("Discard changes"); danger: true; onClicked: Qt.quit() }
    }
}
