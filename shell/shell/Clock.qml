// SPDX-License-Identifier: GPL-2.0-or-later
pragma Singleton
import QtQuick
import EliOS.System
QtObject {
    property date now: new Date()
    readonly property string time: Qt.formatTime(now, Config.clock24h ? "HH:mm" : "h:mm ap")
    readonly property string bigTime: Qt.formatTime(now, Config.clock24h ? "HH:mm" : "h:mm ap").replace(/ ?[ap]m$/i, "")
    readonly property string shortDate: now.toLocaleDateString(Qt.locale(), "ddd d MMM")
    readonly property string longDate: now.toLocaleDateString(Qt.locale(), "dddd, d MMMM")
    // Wakes once a minute, on the minute, instead of every second.
    property Timer timer: Timer {
        running: true
        interval: 60000 - (new Date().getTime() % 60000) + 20
        onTriggered: { parent.now = new Date(); interval = 60000 - (new Date().getTime() % 60000) + 20; start(); }
        property var parent
        Component.onCompleted: parent = Clock
    }
    function refresh() { now = new Date(); }
}
