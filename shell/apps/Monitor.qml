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
    readonly property real drawing: { const p = processes.find(p => p.name.startsWith("elios-compos")); return p ? p.cpu : -1; }
    Shown { id: shown; window: root }
    Binding { target: Meters; property: "running"; value: shown.on } // asleep in the background
    Connections { target: Meters; function onChanged() { root.f = Device.facts(); root.processes = Device.processes(); } }
    Column {
        id: meters
        x: 16; y: 8; width: parent.width - 32; spacing: 16
        Row {
            width: parent.width; spacing: 12
            Rectangle {
                width: Math.floor((parent.width - 12) * 0.62); height: 156; color: Theme.surface
                Frame { title: qsTr("Processor") }
                Label { x: 16; y: 14; text: Math.round(Meters.cpu * 100) + "%"; size: 28; font.weight: Font.Bold; color: Meters.cpu > 0.9 ? Theme.danger : Theme.accent }
                Label {
                    x: 88; y: 14; width: parent.width - 104; height: 28; horizontalAlignment: Text.AlignRight; color: Theme.muted; size: Theme.small
                    text: (Meters.cpuMhz ? qsTr("%1 of %2 MHz").arg(Meters.cpuMhz).arg(Meters.cpuMaxMhz) + " · " : "") + qsTr("load %1").arg(root.f.load.toFixed(2))
                }
                History { x: 16; y: 50; width: parent.width - 32; lines: 4; values: Meters.history }
                Row {
                    x: 16; y: 124; width: parent.width - 32; spacing: 16
                    Repeater {
                        model: Math.min(4, Meters.cores.length)
                        MeterLine {
                            required property int index
                            width: (parent.width - 16 * (Math.min(4, Meters.cores.length) - 1)) / Math.min(4, Meters.cores.length)
                            name: "#" + (index + 1); nameWidth: 20; textWidth: 36; value: Meters.cores[index] || 0
                        }
                    }
                }
            }
            Rectangle {
                width: parent.width - 12 - Math.floor((parent.width - 12) * 0.62); height: 156; color: Theme.surface
                Frame { title: qsTr("GPU") }
                Label { x: 16; y: 14; text: Meters.gpu === "off" ? qsTr("off") : Meters.gpu === "asleep" ? qsTr("asleep") : qsTr("awake"); size: 28; font.weight: Font.Bold; color: Meters.gpu === "awake" ? Theme.accent : Theme.muted }
                Label { x: 128; y: 14; width: parent.width - 144; height: 28; horizontalAlignment: Text.AlignRight; color: Theme.muted; size: Theme.small; visible: Meters.gpuMhz > 0; text: qsTr("%1 MHz").arg(Meters.gpuMhz) }
                Label {
                    x: 16; y: 50; width: parent.width - 32; wrapMode: Text.Wrap; size: Theme.small; color: Theme.muted; maximumLineCount: 4
                    text: Meters.gpu === "off" ? qsTr("The processor draws the screen: the driver for this GPU is still an experiment.")
                        : Meters.gpuAwake >= 0 ? qsTr("Had power %1% of the time. EliOS itself draws with the processor.").arg(Math.round(Meters.gpuAwake * 100)) : qsTr("EliOS itself draws with the processor.")
                }
                MeterLine { x: 16; y: 124; width: parent.width - 32; visible: root.drawing >= 0; name: qsTr("Screen"); nameWidth: 52; textWidth: 76; value: Math.max(0, root.drawing) / 100; text: qsTr("%1% CPU").arg(Math.round(root.drawing)) }
            }
        }
        Row {
            width: parent.width; spacing: 12
            Meter { width: (parent.width - 12) / 2; title: qsTr("Memory"); value: root.f.memUsed / root.f.memTotal; detail: qsTr("%1 of %2").arg(Theme.bytes(root.f.memUsed)).arg(Theme.bytes(root.f.memTotal)) }
            Meter { width: (parent.width - 12) / 2; title: qsTr("Storage"); value: root.f.diskUsed / root.f.diskTotal; detail: qsTr("%1 free").arg(Theme.bytes(root.f.diskTotal - root.f.diskUsed)) }
        }
    }
    ListView {
        highlightFollowsCurrentItem: false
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
