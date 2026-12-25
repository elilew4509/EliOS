// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import org.kde.layershell as LayerShell
import EliOS.Ui
import EliOS.System
Window {
    id: root
    property int unread
    visible: true
    height: 28
    color: Theme.background
    LayerShell.Window.scope: "elios-bar"
    LayerShell.Window.layer: LayerShell.Window.LayerTop
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: 28
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone
    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.pressed }
    Row {
        x: 16; height: parent.height; spacing: 10
        Label { height: parent.height; text: Clock.time; size: 14; font.weight: Font.Bold; color: Theme.accent }
        Label { height: parent.height; text: "│"; size: 14; color: Theme.line }
        Label { height: parent.height; text: Clock.shortDate; size: 14; color: Theme.muted }
        Rectangle {
            visible: root.unread > 0; width: count.width + 12; height: 18; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter
            Label { id: count; anchors.centerIn: parent; text: qsTr("%1 new").arg(root.unread); size: 14; color: Theme.inverse }
        }
    }
    Row {
        anchors { right: parent.right; rightMargin: 16 }
        height: parent.height; spacing: 10
        Row {
            visible: Config.showMeters; height: parent.height; spacing: 6
            Label { height: parent.height; text: "CPU"; size: 14; color: Theme.muted }
            Bars { width: 49; height: 10; cell: 4; gap: 1; value: Meters.cpu; on: Meters.cpu > 0.9 ? Theme.danger : Theme.accent; anchors.verticalCenter: parent.verticalCenter }
            Label { width: 32; height: parent.height; text: Math.round(Meters.cpu * 100) + "%"; size: 14; horizontalAlignment: Text.AlignRight }
            Label { height: parent.height; text: "│ GPU"; size: 14; color: Theme.muted }
            Label { height: parent.height; text: Meters.gpu === "off" ? qsTr("off") : Meters.gpu === "asleep" ? qsTr("asleep") : Meters.gpuMhz ? qsTr("%1 MHz").arg(Meters.gpuMhz) : qsTr("awake"); size: 14 }
            Label { height: parent.height; text: "│"; size: 14; color: Theme.line }
        }
        Glyph { visible: Alarms.list.some(a => a.on) || Config.timerEnd > 0; name: "alarm"; size: 24; color: Theme.muted; anchors.verticalCenter: parent.verticalCenter }
        Glyph { visible: Config.doNotDisturb; name: "bell-off"; size: 24; color: Theme.muted; anchors.verticalCenter: parent.verticalCenter }
        Glyph { visible: Bluetooth.connectedCount > 0; name: "bluetooth"; size: 24; anchors.verticalCenter: parent.verticalCenter }
        Glyph {
            visible: Wifi.available && Wifi.powered
            name: Wifi.network ? "wifi-" + Wifi.bars : "wifi-none"; size: 24
            color: Wifi.network ? Theme.text : Theme.muted; anchors.verticalCenter: parent.verticalCenter
        }
        Battery { visible: Device.hasBattery; anchors.verticalCenter: parent.verticalCenter }
        Label { visible: Device.hasBattery; height: parent.height; text: (Device.charging ? "+" : "") + Device.battery + "%"; size: 14 }
    }
}
