// SPDX-License-Identifier: GPL-2.0-or-later
import QtCore
import QtQuick
import Qt.labs.folderlistmodel
import QtWebEngine
import EliOS.Ui
// Files to hand to a page: those in Downloads, and in the other folders when Settings lets this app see them.
Rectangle {
    id: root
    property var request: null
    property var chosen: []
    property string folder: "Downloads"
    readonly property bool several: request !== null && request.mode === FileDialogRequest.FileModeOpenMultiple
    signal dismissed()
    visible: false; color: Theme.background
    function ask(r) {
        if (r.mode === FileDialogRequest.FileModeSave || r.mode === FileDialogRequest.FileModeUploadFolder) { r.dialogReject(); return; }
        request = r; chosen = []; visible = true;
    }
    function close() { visible = false; }
    function done(files) { const r = request; request = null; close(); if (r) { if (files.length) r.dialogAccept(files); else r.dialogReject(); } }
    onDismissed: done([])
    MouseArea { anchors.fill: parent }
    Label { x: 20; height: 60; text: root.several ? qsTr("Choose files") : qsTr("Choose a file"); size: Theme.title }
    Row {
        anchors { right: parent.right; rightMargin: 14 } height: 60; spacing: 8
        PushButton { anchors.verticalCenter: parent.verticalCenter; visible: root.several; enabled: root.chosen.length > 0; primary: true; text: qsTr("Use %1").arg(root.chosen.length); onClicked: root.done(root.chosen) }
        PushButton { anchors.verticalCenter: parent.verticalCenter; text: qsTr("Cancel"); onClicked: root.done([]) }
    }
    Segments { id: places; x: 16; y: 66; options: [["Downloads", qsTr("Downloads")], ["Documents", qsTr("Documents")], ["Pictures", qsTr("Pictures")]]; value: root.folder; onChosen: value => root.folder = value }
    FolderListModel {
        id: files
        folder: root.visible ? StandardPaths.writableLocation(StandardPaths.HomeLocation) + "/" + root.folder : ""
        showDirs: false; sortField: FolderListModel.Time
    }
    ListView {
        highlightFollowsCurrentItem: false
        id: list
        anchors { fill: parent; topMargin: 128; leftMargin: 16; rightMargin: 16 }
        clip: true; spacing: 6; model: files
        delegate: Row2 {
            required property string fileName
            required property url fileUrl
            required property int fileSize
            readonly property string path: decodeURIComponent(fileUrl.toString().replace("file://", ""))
            width: list.width; title: fileName; detail: Theme.bytes(fileSize); pressable: true; chosen: root.chosen.includes(path)
            onClicked: { if (!root.several) root.done([path]); else root.chosen = chosen ? root.chosen.filter(p => p !== path) : root.chosen.concat([path]); }
        }
        Label {
            visible: files.count === 0; width: list.width; wrapMode: Text.Wrap; color: Theme.muted
            text: root.folder === "Downloads" ? qsTr("Nothing in Downloads") : qsTr("Nothing to see. If there are files in %1, allow this app \"Your files\" in Settings, Apps, and open it again.").arg(root.folder)
        }
    }
}
