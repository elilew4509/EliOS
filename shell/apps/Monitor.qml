// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
AppWindow {
    id: root
    title: qsTr("System Monitor")
    property var f: Device.facts()
    property var processes: Device.processes()
    property var victim: null
    onBack: () => { if (!victim) return false; victim = null; return true; }
    function refresh() { f = Device.facts(); processes = Device.processes(); }
    Timer { interval: 2500; repeat: true; running: root.active; onTriggered: root.refresh() } // asleep in the background
    Row {
        id: meters
        x: 16; width: parent.width - 32; spacing: 12
        Meter { width: (parent.width - 24) / 3; title: qsTr("Memory"); value: root.f.memUsed / root.f.memTotal; detail: qsTr("%1 of %2").arg(Theme.bytes(root.f.memUsed)).arg(Theme.bytes(root.f.memTotal)) }
        Meter { width: (parent.width - 24) / 3; title: qsTr("Processor"); value: root.f.load / root.f.cpus; detail: qsTr("load %1").arg(root.f.load.toFixed(2)) }
        Meter { width: (parent.width - 24) / 3; title: qsTr("Storage"); value: root.f.diskUsed / root.f.diskTotal; detail: qsTr("%1 free").arg(Theme.bytes(root.f.diskTotal - root.f.diskUsed)) }
    }
    ListView {
        anchors { top: meters.bottom; topMargin: 14; left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 16; rightMargin: 16 }
        clip: true; model: root.processes.length; reuseItems: true
        delegate: Row2 {
            id: row
            required property int index
            readonly property var p: root.processes[index] || ({ name: "", pid: 0, cpu: 0, memory: 0, mine: false })
            implicitHeight: 52; color: tap2.pressed ? Theme.pressed : Theme.background; title: p.name
            TapHandler { id: tap2; enabled: row.p.mine; onTapped: root.victim = row.p }
            Label { text: row.p.cpu.toFixed(0) + "%"; color: Theme.muted; width: 60; horizontalAlignment: Text.AlignRight }
            Label { text: Theme.bytes(row.p.memory); width: 90; horizontalAlignment: Text.AlignRight }
        }
    }
    Dialog {
        visible: root.victim !== null; onDismissed: root.victim = null
        title: root.victim ? qsTr("End %1?").arg(root.victim.name) : ""
        Label { width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; text: qsTr("Unsaved work in it is lost.") }
        PushButton { width: parent.width; danger: true; text: qsTr("End it"); onClicked: { Device.endProcess(root.victim.pid); root.victim = null; } }
        PushButton { width: parent.width; text: qsTr("Cancel"); onClicked: root.victim = null }
    }
}
