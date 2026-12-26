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
    property var carried: null // { paths, name, move }: waits for its new folder
    property bool picking: false // several at once
    property var picked: []
    property var rest: [] // of several, those that are still to be copied or moved
    function pick(path) { picked = picked.includes(path) ? picked.filter(p => p !== path) : picked.concat([path]); }
    function pickFrom(path) { chosen = null; carried = null; message = ""; picked = [path]; picking = true; }
    title: path === FileSystem.home ? qsTr("Home") : path === "/" ? qsTr("Computer") : path.split("/").pop()
    canGoBack: path !== "/" && path !== FileSystem.home
    onBack: () => {
        if (nameDialog.visible) { nameDialog.close(); return true; }
        if (air.visible) { air.close(); return true; }
        if (chosen) { chosen = null; return true; }
        if (removal.visible) { removal.close(); return true; }
        if (picking) { picking = false; return true; }
        if (carried && (path === "/" || path === FileSystem.home)) { carried = null; return true; }
        if (path === "/" || path === FileSystem.home) return false;
        path = FileSystem.parentOf(path); return true;
    }
    function open(path, app) {
        chosen = null;
        message = !app ? qsTr("No app opens this kind of file. Get Apps may have one.") : Applications.launch(app.id, path) ? "" : qsTr("%1 could not be started.").arg(app.name);
    }
    function carry(paths, move) {
        carried = { paths: paths, name: paths.length === 1 ? paths[0].split("/").pop() : qsTr("%n files", "", paths.length), move: move, to: "" };
        chosen = null; picking = false; message = "";
    }
    property var moving: null
    function put() { moving = carried; moving.to = path; carried = null; message = ""; rest = moving.paths; step(); }
    function step() {
        const left = rest.filter(p => !moving.move || FileSystem.parentOf(p) !== moving.to); // those that are there already
        if (!left.length) { rest = []; serial++; return; }
        rest = left.slice(1);
        if (moving.move) FileWork.move(left[0], moving.to); else FileWork.copy(left[0], moving.to);
    }
    function unpack(path) { chosen = null; message = ""; if (FileWork.busy) return; unpacks = true; FileWork.unpack(path); }
    Connections {
        target: FileWork
        function onFinished(error, path) {
            if (root.rest.length && !error) { Qt.callLater(root.step); return; }
            root.rest = [];
            root.report(error);
            if (path && root.unpacks) root.path = path; // to see what was in it
            root.unpacks = false;
        }
    }
    property bool unpacks: false
    function report(text) { message = text; serial++; }
    actions: [
        PushButton { glyph: "exchange"; onClicked: air.begin(root.picked); Accessible.name: qsTr("Over Wi-Fi") },
        PushButton { glyph: "eye"; primary: root.hidden; onClicked: root.hidden = !root.hidden },
        PushButton { glyph: "plus"; onClicked: { nameDialog.target = null; name.text = ""; nameDialog.open(); name.input.forceActiveFocus(); } },
        PushButton { glyph: "home"; onClicked: root.path = FileSystem.home }
    ]
    onPathChanged: { message = ""; picking = false; }
    onPickingChanged: if (!picking) picked = []
    Label { id: note; visible: text; x: 22; width: parent.width - 44; height: visible ? 36 : 0; text: root.message || root.listing.error; color: Theme.danger }
    ListView {
        highlightFollowsCurrentItem: false // it would be animated, unseen, for seconds
        id: list
        anchors { top: note.bottom; left: parent.left; right: parent.right; bottom: bar.top; leftMargin: 14; rightMargin: 14 }
        clip: true; reuseItems: true
        model: root.listing.entries
        delegate: Row2 {
            id: row
            required property var modelData
            width: ListView.view.width; color: chosen ? Theme.accent : Theme.background; implicitHeight: 60
            title: modelData.name; glyph: modelData.kind; pressable: true
            detail: (modelData.folder ? "" : Theme.bytes(modelData.size) + "  ·  ") + modelData.modified.toLocaleDateString(Qt.locale(), "d MMM yyyy")
            chosen: root.picking && root.picked.includes(modelData.path)
            onHeld: if (!root.picking) root.pickFrom(modelData.path)
            onClicked: { if (root.picking) root.pick(modelData.path); else if (modelData.folder) root.path = modelData.path; else if (modelData.kind === "archive") root.unpack(modelData.path); else root.open(modelData.path, Applications.openers(modelData.path)[0]); }
            PushButton { visible: !root.picking; glyph: "more"; color: Theme.background; onClicked: root.chosen = row.modelData }
        }
    }
    // What is on its way, and what waits for "here".
    Rectangle {
        id: bar
        readonly property bool here: root.carried !== null && !FileWork.busy
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        readonly property bool narrow: root.picking && !FileWork.busy && width < 620
        height: narrow ? 104 : here || FileWork.busy || root.picking ? 68 : 0; visible: height > 0; color: Theme.surface
        Rectangle { width: parent.width; height: 1; color: Theme.line }
        Rectangle { visible: FileWork.busy && FileWork.progress >= 0; width: parent.width * FileWork.progress; height: 3; color: Theme.accent }
        Label {
            x: bar.narrow ? 14 : 22; y: bar.narrow ? 8 : (bar.height - height) / 2; width: (bar.narrow ? bar.width : buttons.x) - x - 12
            text: FileWork.busy ? FileWork.text + (FileWork.progress >= 0 ? "  " + Math.floor(FileWork.progress * 100) + "%" : " ...") + (root.rest.length ? qsTr(", then %n more", "", root.rest.length) : "") : root.picking ? qsTr("%n chosen", "", root.picked.length) : root.carried ? root.carried.name : ""
            elide: Text.ElideMiddle
        }
        Row {
            id: buttons
            anchors { right: parent.right; rightMargin: bar.narrow ? 6 : 14; bottom: parent.bottom; bottomMargin: 10 }
            spacing: bar.narrow ? 4 : 10
            PushButton { visible: bar.here; primary: true; text: root.carried && root.carried.move ? qsTr("Move here") : qsTr("Copy here"); onClicked: root.put() }
            Repeater {
                model: root.picking && !FileWork.busy ? [[qsTr("Copy"), () => root.carry(root.picked, false)], [qsTr("Move"), () => root.carry(root.picked, true)],
                    [qsTr("Zip"), () => { const p = root.picked; root.picking = false; FileWork.pack(p); }], [qsTr("Trash"), () => removal.open()]] : []
                PushButton { required property var modelData; text: modelData[0]; enabled: root.picked.length > 0; onClicked: modelData[1]() }
            }
            PushButton { text: qsTr("Cancel"); onClicked: { if (FileWork.busy) { root.rest = []; FileWork.cancel(); } else if (root.picking) root.picking = false; else root.carried = null; } }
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
        Row {
            width: parent.width; spacing: 12
            PushButton { width: (parent.width - 12) / 2; text: qsTr("Copy"); onClicked: root.carry([root.chosen.path], false) }
            PushButton { width: (parent.width - 12) / 2; text: qsTr("Move"); onClicked: root.carry([root.chosen.path], true) }
        }
        PushButton {
            readonly property bool packed: root.chosen !== null && root.chosen.kind === "archive"
            width: parent.width; glyph: "archive"; text: packed ? qsTr("Unpack") : qsTr("Pack into a zip file"); enabled: !FileWork.busy
            onClicked: { const path = root.chosen.path; root.chosen = null; root.message = ""; if (packed) root.unpack(path); else FileWork.pack([path]); }
        }
        Row {
            width: parent.width; spacing: 12
            readonly property bool file: root.chosen !== null && !root.chosen.folder
            PushButton { visible: parent.file; width: (parent.width - 12) / 2; text: qsTr("Over Wi-Fi"); glyph: "exchange"; onClicked: { const path = root.chosen.path; root.chosen = null; air.begin([path]); } }
            PushButton { width: parent.file ? (parent.width - 12) / 2 : parent.width; text: qsTr("Choose several"); glyph: "check-list"; onClicked: root.pickFrom(root.chosen.path) }
        }
        PushButton { width: parent.width; text: qsTr("Rename"); glyph: "edit"; onClicked: { nameDialog.target = root.chosen; name.text = root.chosen.name; nameDialog.open(); name.input.forceActiveFocus(); } }
        PushButton { width: parent.width; text: qsTr("Move to trash"); glyph: "trash"; danger: true; onClicked: { root.report(FileSystem.trash(root.chosen.path)); root.chosen = null; } }
        PushButton { width: parent.width; text: qsTr("Cancel"); onClicked: root.chosen = null }
    }
    // Another phone or computer takes files and sends some, in its browser.
    Dialog {
        id: air
        property var names: []
        function begin(paths) {
            const files = root.listing.entries.filter(e => paths.includes(e.path) && !e.folder);
            names = files.map(e => e.name); root.message = "";
            Exchange.start(files.map(e => e.path)); open();
        }
        onVisibleChanged: if (!visible) { Exchange.stop(); root.serial++; }
        title: qsTr("Over Wi-Fi")
        Awake { on: air.visible }
        Label {
            width: parent.width; wrapMode: Text.Wrap; visible: text; color: Exchange.problem ? Theme.danger : Theme.muted
            text: Exchange.problem || (!Exchange.address ? qsTr("Connect to a Wi-Fi first: Settings, Wi-Fi.") : qsTr("On a phone or computer in the same Wi-Fi, scan this or type the address into the browser."))
        }
        Image { visible: source != ""; anchors.horizontalCenter: parent.horizontalCenter; source: Exchange.picture; width: Math.min(220, root.height - 420); height: width; smooth: false }
        Label { visible: Exchange.address; width: parent.width; horizontalAlignment: Text.AlignHCenter; text: Exchange.address; size: Theme.title; font.weight: Font.Bold }
        Label { visible: Exchange.address; width: parent.width; horizontalAlignment: Text.AlignHCenter; text: qsTr("Code: %1").arg(Exchange.code.slice(0, 4) + " " + Exchange.code.slice(4)) }
        Label {
            visible: Exchange.address; width: parent.width; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
            text: Exchange.state || (air.names.length ? qsTr("To take there: %1").arg(air.names.join(", ")) : qsTr("What is sent arrives in Downloads."))
        }
        Label { visible: Exchange.address; width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; size: Theme.small; text: qsTr("Not encrypted: in a Wi-Fi with strangers, others could read along.") }
        PushButton { width: parent.width; primary: true; text: qsTr("Done"); onClicked: air.close() }
    }
    Dialog {
        id: removal
        title: qsTr("Move %n to the trash?", "", root.picked.length)
        PushButton {
            width: parent.width; danger: true; text: qsTr("Move to trash")
            onClicked: {
                let error = "";
                for (const p of root.picked) if ((error = FileSystem.trash(p))) break;
                removal.close(); root.picking = false; root.report(error);
            }
        }
        PushButton { width: parent.width; text: qsTr("Keep them"); onClicked: removal.close() }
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
