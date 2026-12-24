// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Column {
    id: root
    property var f: Device.facts()
    spacing: 8
    Label { text: "EliOS"; font { pixelSize: 44; weight: Font.Light } leftPadding: 6 }
    Row2 { title: qsTr("Version"); Label { text: Qt.application.version } }
    Row2 { title: qsTr("Base system"); Label { text: root.f.os || "" } }
    Row2 { title: qsTr("Device"); Label { text: root.f.model || qsTr("Unknown") } }
    Row2 { title: qsTr("Kernel"); Label { text: root.f.kernel || "" } }
    Row2 { title: qsTr("Memory"); Label { text: qsTr("%1 of %2 used").arg(Theme.bytes(root.f.memUsed)).arg(Theme.bytes(root.f.memTotal)) } }
    Row2 { title: qsTr("Storage"); Label { text: qsTr("%1 of %2 used").arg(Theme.bytes(root.f.diskUsed)).arg(Theme.bytes(root.f.diskTotal)) } }
    Label { width: parent.width; padding: 6; wrapMode: Text.Wrap; color: Theme.muted; font.pixelSize: Theme.small; text: qsTr("Based on Orchard Linux and Alpine Linux. EliOS is an independent project and is not affiliated with Apple or Orchard Linux.") }
}
