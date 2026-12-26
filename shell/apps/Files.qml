// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
AppWindow {
    id: root
    property string path: Arguments[0] || FileSystem.home
    property bool hidden: false
    property int serial: 0
    readonly property var listing: { serial; return FileSystem.list(path, hidden); }
    property var chosen: null
    property string message: ""
    title: path === FileSystem.home ? qsTr("Home") : path === "/" ? qsTr("Computer") : path.split("/").pop()
    canGoBack: path !== "/" && path !== FileSystem.home
    onBack: () => {
        if (nameDialog.visible) { nameDialog.close(); return true; }
        if (chosen) { chosen = null; return true; }
        if (path === "/" || path === FileSystem.home) return false;
        path = FileSystem.parentOf(path); return true;
    }
    function open(path, app) {
        chosen = null;
        message = !app ? qsTr("No app opens this kind of file. Get Apps may have one.") : Applications.launch(app.id, path) ? "" : qsTr("%1 could not be started.").arg(app.name);
    }
    function report(text) { message = text; serial++; }
    actions: [
        PushButton { glyph: "eye"; primary: root.hidden; onClicked: root.hidden = !root.hidden },
        PushButton { glyph: "plus"; onClicked: { nameDialog.target = null; name.text = ""; nameDialog.open(); name.input.forceActiveFocus(); } },
        PushButton { glyph: "home"; onClicked: root.path = FileSystem.home }
    ]
    onPathChanged: message = ""
    Label { id: note; visible: text; x: 22; width: parent.width - 44; height: visible ? 36 : 0; text: root.message || root.listing.error; color: Theme.danger }
    ListView {
        id: list
        anchors { top: note.bottom; left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 14; rightMargin: 14 }
        clip: true; reuseItems: true
        model: root.listing.entries
        delegate: Row2 {
            id: row
            required property var modelData
            width: ListView.view.width; color: Theme.background; implicitHeight: 60
            title: modelData.name; glyph: modelData.kind; pressable: true
            detail: (modelData.folder ? "" : Theme.bytes(modelData.size) + "  ·  ") + modelData.modified.toLocaleDateString(Qt.locale(), Locale.ShortFormat)
            onClicked: { if (modelData.folder) root.path = modelData.path; else root.open(modelData.path, Applications.openers(modelData.path)[0]); }
            PushButton { glyph: "more"; color: Theme.background; onClicked: root.chosen = row.modelData }
        }
    }
    Label { anchors.centerIn: parent; visible: !list.count && !root.listing.error; text: qsTr("This folder is empty"); color: Theme.muted }
    Dialog {
        visible: root.chosen !== null && !nameDialog.visible; onDismissed: root.chosen = null
        title: root.chosen ? root.chosen.name : ""
        Repeater {
            model: root.chosen && !root.chosen.folder ? Applications.openers(root.chosen.path).slice(0, 4) : []
            PushButton { required property var modelData; width: parent.width; text: qsTr("Open with %1").arg(modelData.name); onClicked: { Applications.prefer(modelData.id, root.chosen.path); root.open(root.chosen.path, modelData); } }
        }
        PushButton { width: parent.width; text: qsTr("Rename"); glyph: "edit"; onClicked: { nameDialog.target = root.chosen; name.text = root.chosen.name; nameDialog.open(); name.input.forceActiveFocus(); } }
        PushButton { width: parent.width; text: qsTr("Move to trash"); glyph: "trash"; danger: true; onClicked: { root.report(FileSystem.trash(root.chosen.path)); root.chosen = null; } }
        PushButton { width: parent.width; text: qsTr("Cancel"); onClicked: root.chosen = null }
    }
    Dialog {
        id: nameDialog
        property var target: null
        property string problem: ""
        onVisibleChanged: problem = ""
        onDismissed: root.chosen = null
        function save() {
            problem = target ? FileSystem.rename(target.path, name.text) : FileSystem.createFolder(root.path, name.text);
            if (!problem) { root.chosen = null; close(); root.serial++; }
        }
        title: target ? qsTr("Rename") : qsTr("New folder")
        Field { id: name; width: parent.width; placeholder: qsTr("Name"); onAccepted: nameDialog.save() }
        Label { visible: text; text: nameDialog.problem; color: Theme.danger; width: parent.width; wrapMode: Text.Wrap }
        PushButton { width: parent.width; primary: true; text: nameDialog.target ? qsTr("Rename") : qsTr("Create"); onClicked: nameDialog.save() }
    }
}
