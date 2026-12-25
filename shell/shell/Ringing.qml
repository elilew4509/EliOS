// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
// An alarm or the timer, over everything. Large and in fixed places, for eyes that are not awake yet.
Rectangle {
    id: root
    property var what: ({ kind: "alarm", label: "", time: new Date() })
    signal stopped()
    signal snoozed()
    color: Theme.background
    MouseArea { anchors.fill: parent } // nothing below may be touched
    focus: true
    Keys.onPressed: event => { event.accepted = true; if ([Qt.Key_Escape, Qt.Key_Return, Qt.Key_Enter].includes(event.key)) stopped(); else if (event.key === Qt.Key_Space) what.kind === "alarm" ? snoozed() : stopped(); }
    Column {
        anchors.centerIn: parent; spacing: 36
        DotRing {
            id: ring
            anchors.horizontalCenter: parent.horizontalCenter
            size: Math.min(380, root.height - 260); lit: 60
            Column {
                anchors.centerIn: parent; width: ring.size * 0.72; spacing: 6
                Glyph { anchors.horizontalCenter: parent.horizontalCenter; name: root.what.kind === "timer" ? "clock" : "alarm"; size: 36; color: Theme.accent }
                Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: root.what.kind === "timer" ? "0:00" : Clock.bigTime; size: 80; color: Theme.accent }
                Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: root.what.label || (root.what.kind === "timer" ? qsTr("Time is up") : qsTr("Alarm")); size: Theme.title; wrapMode: Text.Wrap; maximumLineCount: 2 }
            }
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter; spacing: 16
            PushButton { visible: root.what.kind === "alarm"; width: 230; height: 84; textSize: 20; text: qsTr("10 more minutes"); onClicked: root.snoozed() }
            PushButton { width: 230; height: 84; textSize: 22; primary: true; text: qsTr("Stop"); onClicked: root.stopped() }
        }
    }
}
