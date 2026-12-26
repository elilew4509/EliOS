// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
// For finding out what a real iPad does: how fast it draws, where it feels fingers, and all of its logs in one file.
Column {
    id: root
    spacing: 8
    property string measured: ""
    property string saved: ""
    property int answers: 0 // still to come: the first one only sets the counters to zero
    signal touchTest()

    Rectangle {
        width: parent.width; height: 216; color: Theme.surface; clip: true
        Label { x: 18; y: 14; text: qsTr("Drawing") }
        Label { x: 18; y: 42; width: parent.width - 220; wrapMode: Text.Wrap; size: Theme.small; color: Theme.muted; text: root.measured || qsTr("Moves the text below for three seconds and measures what the compositor needs for each picture. Try it upright, too.") }
        PushButton { anchors.right: parent.right; anchors.rightMargin: 16; y: 16; enabled: !moving.running; text: qsTr("Measure"); onClicked: { root.measured = ""; root.answers = 2; Compositor.send("stats"); moving.start(); } }
        Component.onCompleted: if (Arguments[1] === "moving") { moving.loops = Animation.Infinite; moving.start(); } // for tools/bench, which asks for the numbers itself
        Item {
            x: 18; y: 100; width: parent.width - 36; height: 100; clip: true
            Column {
                id: lines
                width: parent.width
                Repeater { model: 24; Label { required property int index; width: lines.width; size: Theme.small; color: Theme.accent; text: (index + "  the quick brown fox jumps over the lazy dog  0123456789  ").repeat(2); wrapMode: Text.NoWrap; elide: Text.ElideRight } }
            }
        }
        SequentialAnimation {
            id: moving
            NumberAnimation { target: lines; property: "y"; from: 0; to: -300; duration: 1500 }
            NumberAnimation { target: lines; property: "y"; from: -300; to: 0; duration: 1500 }
            ScriptAction { script: if (root.answers) Compositor.send("stats") }
        }
        Connections {
            target: Compositor
            function onStats(frames, ms, longest) {
                if (--root.answers === 0) root.measured = qsTr("%1 pictures a second. On average %2 ms each, the longest %3 ms.").arg((frames / 3).toFixed(0)).arg((ms / Math.max(1, frames)).toFixed(1)).arg(longest.toFixed(1));
            }
        }
    }
    Row2 { title: qsTr("Touch"); detail: qsTr("Shows where the screen feels fingers, up to ten at once"); chevron: true; onClicked: root.touchTest() }
    Rectangle {
        width: parent.width; height: report.implicitHeight + 28; color: Theme.surface
        Column {
            id: report
            x: 18; y: 14; width: parent.width - 36; spacing: 10
            Label { text: qsTr("Report") }
            Label { width: parent.width; wrapMode: Text.Wrap; size: Theme.small; color: Theme.muted; text: qsTr("Hardware, drivers, services and logs in one text file in Documents. It has no passwords in it, but the names of your Wi-Fi networks and Bluetooth devices may be. Look at it before you give it to somebody.") }
            Row {
                spacing: 8
                PushButton { text: Report.busy ? qsTr("Collecting...") : qsTr("Save a report"); enabled: !Report.busy; onClicked: { root.saved = ""; Report.save(); } }
                PushButton { visible: root.saved; text: qsTr("Open"); onClicked: Applications.launch("elios-text", root.saved) }
            }
            Label { width: parent.width; visible: text; wrapMode: Text.Wrap; size: Theme.small; color: Report.error ? Theme.danger : Theme.muted; text: Report.error || (root.saved ? root.saved.slice(FileSystem.home.length + 1) : "") }
        }
        Connections { target: Report; function onSaved(path) { root.saved = path; } }
    }
    Row2 { title: qsTr("From a computer"); detail: qsTr("Over the USB cable, with a key that the installer put here. Nobody can log in with a password."); Label { text: "ssh tablet@172.16.42.1"; color: Theme.accent } }
}
