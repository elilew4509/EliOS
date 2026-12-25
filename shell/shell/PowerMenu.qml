// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.layershell as LayerShell
import EliOS.Ui
import EliOS.System
Panel {
    id: root
    title: qsTr("Power")
    signal closed()
    edge: 0
    width: 380; height: column.implicitHeight + 60
    Column {
        id: column
        x: 22; y: 22; width: parent.width - 44; spacing: Theme.gap
        Label { text: qsTr("Turn off EliOS?"); size: Theme.title; font.weight: Font.Bold }
        Label { width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; size: Theme.small; text: qsTr("To start again, this iPad needs a computer with Orchard and a cable. Without one it starts iOS.") }
        Label {
            readonly property date next: Alarms.next
            visible: !isNaN(next); width: parent.width; wrapMode: Text.Wrap; color: Theme.danger; size: Theme.small
            text: visible ? qsTr("The alarm or timer at %1 can't ring while the iPad sleeps or is off.").arg(Theme.time(Qt.formatTime(next, "HH:mm"))) : ""
        }
        PushButton { width: parent.width; text: qsTr("Sleep"); glyph: "moon"; onClicked: { if (Pin.isSet || Config.lockWithoutPin) Compositor.send(Config.lockWithoutPin ? "cover" : "lock"); Device.power("suspend"); root.closed(); } }
        PushButton { width: parent.width; text: qsTr("Restart"); glyph: "rotate"; danger: true; onClicked: Device.power("reboot") }
        PushButton { width: parent.width; text: qsTr("Turn off"); glyph: "power"; danger: true; onClicked: Device.power("poweroff") }
        PushButton { width: parent.width; text: qsTr("Cancel"); onClicked: root.closed() }
    }
}
