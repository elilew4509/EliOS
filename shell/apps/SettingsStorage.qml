// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Column {
    id: root
    spacing: 8
    property string asking: "" // "trash" or an app's id: a second tap deletes
    readonly property var names: ({ Documents: qsTr("Documents"), Music: qsTr("Music"), Pictures: qsTr("Pictures"), Downloads: qsTr("Downloads"), "": qsTr("Settings and other files") })
    readonly property var glyphs: ({ Documents: "folder", Music: "music", Pictures: "image", Downloads: "folder", "": "settings" })
    Component.onCompleted: Storage.refresh()
    Connections { target: Qt.application; function onActiveChanged() { if (Qt.application.active) Storage.refresh(); } } // back from Files
    Timer { running: root.asking; interval: 4000; onTriggered: root.asking = "" }
    property double asked: 0
    function ask(what) {
        const now = Date.now();
        if (asking === what && now - asked < 700) return false; // a double tap is no answer
        if (asking === what) { asking = ""; return true; }
        asking = what; asked = now; return false;
    }

    Rectangle {
        width: parent.width; height: 96; color: Theme.surface
        Label { x: 18; y: 12; text: Storage.known ? qsTr("%1 free of %2").arg(Theme.bytes(Storage.free)).arg(Theme.bytes(Storage.total)) : qsTr("Looking..."); size: Theme.title }
        Bars { x: 18; y: 54; width: parent.width - 36; height: 24; value: Storage.total ? 1 - Storage.free / Storage.total : 0; on: value > 0.9 ? Theme.danger : Theme.accent }
    }
    Label { width: parent.width; visible: text; padding: 6; wrapMode: Text.Wrap; color: Theme.danger; text: Storage.error }
    Row2 { title: qsTr("EliOS and installed apps"); glyph: "grid"; Label { text: Storage.known ? Theme.bytes(Storage.system) : "" } }
    Repeater {
        model: Storage.folders
        Row2 {
            required property var modelData
            title: root.names[modelData.name]; glyph: root.glyphs[modelData.name]
            chevron: modelData.path !== ""
            onClicked: Applications.launch("elios-files", modelData.path)
            Label { text: Theme.bytes(modelData.bytes) }
        }
    }
    Row2 {
        title: qsTr("Trash"); glyph: "trash"; detail: Storage.trash > 0 ? qsTr("Emptying it deletes these files for good") : ""
        Label { height: Theme.touch; text: Storage.known ? Theme.bytes(Storage.trash) : "" }
        PushButton {
            visible: Storage.trash > 0; enabled: !Storage.busy; danger: true; primary: root.asking === "trash"
            text: root.asking === "trash" ? qsTr("Really empty?") : qsTr("Empty")
            onClicked: if (root.ask("trash")) Storage.emptyTrash()
        }
    }
    // The user's own things as one file, for a computer or a new installation.
    property var backups: FileWork.backups()
    property string told: ""
    property bool failed: false
    Connections {
        target: FileWork
        function onFinished(error, path) { root.failed = error !== ""; root.told = error || (path ? qsTr("Saved in Downloads. Copy it to a computer, too: from Files, over Wi-Fi.") : ""); root.backups = FileWork.backups(); Storage.refresh(); }
        function onIsBack(what) {
            const parts = [what.error || (!what.files ? qsTr("Your things are back. No file was missing.") : what.files === 1 ? qsTr("Your things are back. One file came.") : qsTr("Your things are back. %1 files came.").arg(what.files))];
            if (what.beside && what.beside.length) parts.push(qsTr("There already with other contents, so these lie beside: %1").arg(what.beside.slice(0, 8).join(", ") + (what.beside.length > 8 ? "..." : "")));
            root.failed = Boolean(what.error); root.told = parts.join("\n"); Storage.refresh();
        }
    }
    Label { topPadding: 12; leftPadding: 6; color: Theme.muted; text: qsTr("Backup") }
    Row2 {
        title: FileWork.busy ? FileWork.text + (FileWork.progress >= 0 ? " " + Math.round(FileWork.progress * 100) + "%" : "...") : qsTr("Back up my things"); glyph: "archive"
        detail: qsTr("Documents, notes, calendar, pictures and settings, in one file. Not encrypted. Without music, videos, passwords and logins.")
        PushButton { text: FileWork.busy ? qsTr("Cancel") : qsTr("Back up"); onClicked: { root.told = ""; if (FileWork.busy) FileWork.cancel(); else FileWork.backUp(); } }
    }
    Repeater {
        model: root.backups.slice(0, 3)
        Row2 {
            required property string modelData
            title: modelData.split("/").pop(); glyph: "undo"; detail: qsTr("Replaces nothing that is here")
            PushButton { text: qsTr("Put back"); enabled: !FileWork.busy; onClicked: { root.told = ""; FileWork.putBack(parent.parent.modelData); } }
        }
    }
    Label { width: parent.width; visible: text; padding: 6; wrapMode: Text.Wrap; color: root.failed ? Theme.danger : Theme.accent; text: root.told }
    Label { visible: Storage.apps.length > 0; topPadding: 12; leftPadding: 6; color: Theme.muted; text: qsTr("What apps from elsewhere keep") }
    Repeater {
        model: Storage.apps
        Row2 {
            id: app
            required property var modelData
            readonly property string name: Applications.find(modelData.id).name || ""
            title: name || modelData.id; detail: name ? qsTr("Its settings, saved games and other data") : qsTr("No longer installed")
            Label { height: Theme.touch; text: Theme.bytes(app.modelData.bytes) }
            PushButton {
                enabled: !Storage.busy; danger: true; primary: root.asking === app.modelData.id
                text: root.asking === app.modelData.id ? qsTr("Really delete?") : qsTr("Delete")
                onClicked: if (root.ask(app.modelData.id)) Storage.clearApp(app.modelData.id)
            }
        }
    }
    Label { visible: Storage.largest.length > 0; topPadding: 12; leftPadding: 6; color: Theme.muted; text: qsTr("Largest files. Tap one to see it in its folder") }
    Repeater {
        model: Storage.largest
        Row2 {
            required property var modelData
            title: modelData.name; detail: modelData.path.slice(FileSystem.home.length + 1, -modelData.name.length - 1); chevron: true
            onClicked: Applications.launch("elios-files", FileSystem.parentOf(modelData.path))
            Label { text: Theme.bytes(modelData.bytes) }
        }
    }
}
