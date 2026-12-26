// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Column {
    id: root
    property var f: Device.facts()
    signal developer()
    spacing: 8
    Label { text: "EliOS"; size: 44; leftPadding: 6 }
    Row2 {
        title: qsTr("Version")
        Label { text: (root.f.version || Qt.application.version) + (isNaN(root.f.versionDate) ? "" : qsTr(" of %1").arg(root.f.versionDate.toLocaleDateString(Qt.locale(), "d MMMM yyyy"))) }
    }
    Row2 { title: qsTr("Base system"); Label { text: root.f.os || "" } }
    Row2 { title: qsTr("Device"); Label { text: root.f.model || qsTr("Unknown") } }
    Row2 { title: qsTr("Kernel"); Label { text: root.f.kernel || "" } }
    Row2 { title: qsTr("Memory"); Label { text: qsTr("%1 of %2 used").arg(Theme.bytes(root.f.memUsed)).arg(Theme.bytes(root.f.memTotal)) } }
    Row2 { title: qsTr("Storage"); Label { text: qsTr("%1 of %2 used").arg(Theme.bytes(root.f.diskUsed)).arg(Theme.bytes(root.f.diskTotal)) } }
    Row2 { title: qsTr("Developer"); detail: qsTr("Drawing speed, touch, and a report for finding faults"); chevron: true; onClicked: root.developer() }
    Label { width: parent.width; padding: 6; wrapMode: Text.Wrap; color: Theme.muted; size: Theme.small; text: qsTr("Based on Orchard Linux and Alpine Linux. EliOS is an independent project and is not affiliated with Apple or Orchard Linux.") }
}
