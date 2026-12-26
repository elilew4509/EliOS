// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import EliOS.Ui
import EliOS.System
// The user's films, and one of them on the whole screen. A tap shows the controls; twice at a side skips ten seconds.
Window {
    id: root
    property string file: Arguments[0] || ""
    readonly property bool handed: (Arguments[0] || "") !== "" // from Files: Back goes there
    property var films: file ? [] : Shelf.films()
    property bool controls: true
    property double at: 0      // for showing
    readonly property bool showing: file !== ""
    title: showing ? nameOf(file) : qsTr("Videos")
    visible: true; width: 1024; height: 740; color: showing ? "black" : Theme.background
    visibility: showing ? Window.FullScreen : Window.AutomaticVisibility
    function nameOf(path) { return path.split("/").pop().replace(/\.[^.]*$/, ""); }
    function time(s) {
        const n = Math.floor(s), two = v => String(v).padStart(2, "0");
        return n >= 3600 ? Math.floor(n / 3600) + ":" + two(Math.floor(n / 60) % 60) + ":" + two(n % 60) : Math.floor(n / 60) + ":" + two(n % 60);
    }
    // Subtitles: as chosen last, also in the next film, if it has them.
    property int track: -1
    property bool asked: false
    property string words: ""
    function findTrack() {
        if (asked || !film.captions.length) return;
        asked = true;
        const wish = Shelf.captions();
        track = wish ? Math.max(0, film.captions.indexOf(wish)) : -1;
    }
    // The sound: as chosen last, if this film has it.
    property bool heard: false
    function findVoice() {
        if (heard || !film.voices.length) return;
        heard = true;
        film.setVoice(film.voices.indexOf(Shelf.voice()));
    }
    function nextVoice() { film.setVoice((film.voice + 1) % film.voices.length); Shelf.setVoice(film.voices[film.voice]); wakeUp(); }
    function nextTrack() { track = track + 1 < film.captions.length ? track + 1 : -1; Shelf.setCaptions(track < 0 ? "" : film.captions[track]); words = film.words(track); wakeUp(); }
    Timer { running: root.showing && root.track >= 0; interval: 100; repeat: true; onTriggered: root.words = film.words(root.track) }
    onTrackChanged: if (track < 0) words = ""
    function open(path) { file = path; begin(); }
    function begin() { track = -1; asked = heard = false; film.file = file; const at = Shelf.stoppedAt(file); if (at > 0) film.seek(at); wakeUp(); }
    function remember() { if (file && film.duration > 0) Shelf.stopped(file, film.ended ? film.duration : film.position(), film.duration); }
    function back() {
        if (!showing) return false;
        remember();
        if (handed) { Qt.quit(); return true; }
        film.file = ""; file = ""; films = Shelf.films();
        return true;
    }
    function wakeUp() { controls = true; at = film.position(); rest.restart(); }
    function toggle() { if (film.playing) { film.pause(); remember(); } else film.play(); wakeUp(); }
    function skip(by) { film.seek(film.position() + by); wakeUp(); }
    Component.onCompleted: if (file) begin()
    onClosing: remember()
    // Another app in front: a film is not music. Beside one it goes on.
    Shown { window: root; onChanged: if (!on && root.showing && film.playing) { film.pause(); root.remember(); root.controls = true; } }

    Item {
        anchors.fill: parent; focus: true
        Keys.onPressed: event => {
            event.accepted = true;
            if (event.key === Qt.Key_Back || event.key === Qt.Key_Escape) event.accepted = root.back();
            else if (!root.showing) event.accepted = false;
            else if (event.key === Qt.Key_Space) root.toggle();
            else if (event.key === Qt.Key_Left) root.skip(-10);
            else if (event.key === Qt.Key_Right) root.skip(10);
            else event.accepted = false;
        }
    }

    // ---- the list
    Item {
        anchors.fill: parent; visible: !root.showing
        Label { x: 22; height: 60; text: qsTr("Videos"); size: Theme.title; font.weight: Font.Bold }
        Rectangle { y: 56; width: parent.width; height: 1; color: Theme.line }
        ListView {
            highlightFollowsCurrentItem: false
            id: list
            anchors { fill: parent; topMargin: 68; leftMargin: 14; rightMargin: 14; bottomMargin: 8 }
            clip: true; spacing: 6; model: root.films
            delegate: Row2 {
                required property var modelData
                width: ListView.view.width; title: modelData.name; pressable: true
                detail: { const at = Shelf.stoppedAt(modelData.path); return modelData.folder + ", " + Math.max(1, Math.round(modelData.size / 1e6)) + " MB" + (at > 0 ? ", " + qsTr("goes on at %1").arg(root.time(at)) : ""); }
                onClicked: root.open(modelData.path)
            }
        }
        Empty { visible: !list.count; glyph: "play"; title: qsTr("No videos"); detail: qsTr("Those in Videos, Downloads and Pictures appear here.") }
    }

    // ---- the film
    Film { id: film; anchors.fill: parent; visible: root.showing; onChanged: { root.findTrack(); root.findVoice(); if (ended || problem) root.controls = true; if (!playing) root.at = position(); } }
    Awake { on: film.playing }
    Timer { id: rest; interval: 3500; onTriggered: if (film.playing && !line.held) root.controls = false }
    Timer { running: root.showing && root.controls && film.playing; interval: 500; repeat: true; onTriggered: if (!line.held) root.at = film.position() }
    MouseArea {
        anchors.fill: parent; enabled: root.showing
        property double last: 0
        property int side: 0
        onClicked: mouse => {
            const now = Date.now(), here = mouse.x < width / 3 ? -1 : mouse.x > width * 2 / 3 ? 1 : 0;
            if (now - last < 400 && here && here === side) { root.skip(10 * here); last = now; return; }
            last = now; side = here;
            if (root.controls && film.playing) root.controls = false; else root.wakeUp();
        }
    }
    Rectangle {
        visible: root.showing && root.words !== ""; color: "#d0000000"
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: root.controls ? 90 : 26 }
        width: said.width + 28; height: said.height + 14
        Label { id: said; anchors.centerIn: parent; width: Math.min(implicitWidth, root.width - 80); text: root.words; textFormat: Text.PlainText; color: "#ffffff"; size: 24; elide: Text.ElideNone; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter }
    }
    Label { anchors { centerIn: parent } visible: root.showing && text; width: Math.min(parent.width - 60, 600); horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: film.problem }
    Rectangle {
        visible: root.showing && root.controls; width: parent.width; height: 60; color: Theme.background
        PushButton { id: out; x: 10; anchors.verticalCenter: parent.verticalCenter; glyph: "back"; onClicked: root.back() }
        Label { anchors { left: out.right; leftMargin: 14; right: tongue.visible ? tongue.left : cc.visible ? cc.left : parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } text: root.nameOf(root.file) + (film.silence ? " | " + film.silence : ""); textFormat: Text.PlainText }
        PushButton { id: tongue; visible: film.voices.length > 1; anchors { right: cc.visible ? cc.left : parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } glyph: "volume"; readonly property string name: film.voices[film.voice] ?? ""; text: root.width < 600 ? "" : name; onClicked: root.nextVoice(); Accessible.name: qsTr("Sound: %1").arg(name) }
        PushButton { id: cc; width: Math.max(150, implicitWidth); visible: film.captions.length > 0; anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } text: root.track < 0 ? qsTr("Subtitles: off") : film.captions[root.track]; onClicked: root.nextTrack() }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.line }
    }
    Rectangle {
        visible: root.showing && root.controls && !film.problem; anchors.bottom: parent.bottom; width: parent.width; height: 76; color: Theme.background
        MouseArea { anchors.fill: parent }
        Rectangle { width: parent.width; height: 1; color: Theme.line }
        PushButton { id: go; x: 14; anchors.verticalCenter: parent.verticalCenter; glyph: film.playing ? "pause" : film.ended ? "repeat" : "play"; primary: true; onClicked: root.toggle() }
        Label { id: now; anchors { left: go.right; leftMargin: 14; verticalCenter: parent.verticalCenter } width: 76; horizontalAlignment: Text.AlignRight; text: root.time(line.held ? line.wanted : root.at) }
        Label { id: all; anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } width: 76; text: film.duration > 0 ? root.time(film.duration) : "" }
        Item {
            id: line
            property bool held: false
            property double wanted: 0
            anchors { left: now.right; leftMargin: 14; right: all.left; rightMargin: 14; top: parent.top; bottom: parent.bottom }
            Bars { y: 24; width: parent.width; height: 28; cell: 9; gap: 3; value: film.duration > 0 ? (line.held ? line.wanted : root.at) / film.duration : 0 }
            MouseArea {
                anchors.fill: parent; preventStealing: true; enabled: film.duration > 0
                function set(x) { line.wanted = Math.max(0, Math.min(1, x / width)) * film.duration; }
                onPressed: mouse => { line.held = true; set(mouse.x); }
                onPositionChanged: mouse => set(mouse.x)
                onReleased: { film.seek(line.wanted); root.at = line.wanted; line.held = false; rest.restart(); }
                onCanceled: line.held = false
            }
            Accessible.role: Accessible.Slider
        }
    }
}
