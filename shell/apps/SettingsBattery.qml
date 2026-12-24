// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Column {
    id: root
    readonly property var d: Device.batteryDetails
    spacing: 8
    Label { visible: !Device.hasBattery; text: qsTr("No battery was found."); color: Theme.muted; padding: 6 }
    Row2 { visible: Device.hasBattery; title: qsTr("%1%").arg(Device.battery); detail: Device.charging ? qsTr("Charging") : qsTr("On battery") }
    Row2 { visible: root.d.fullMah !== undefined && root.d.designMah > 0; title: qsTr("Health"); Label { text: qsTr("%1% of new").arg(Math.round(100 * root.d.fullMah / root.d.designMah)) } }
    Row2 { visible: root.d.cycles !== undefined; title: qsTr("Charge cycles"); Label { text: root.d.cycles || 0 } }
    Row2 { visible: root.d.celsius !== undefined; title: qsTr("Temperature"); Label { text: qsTr("%1 °C").arg((root.d.celsius || 0).toFixed(1)) } }
    Row2 { visible: root.d.amps !== undefined; title: qsTr("Current"); Label { text: qsTr("%1 A").arg((root.d.amps || 0).toFixed(2)) } }
}
