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
    Row {
        x: 16; height: parent.height; spacing: 10
        Label { height: parent.height; text: Clock.time; font { pixelSize: 14; weight: Font.DemiBold } }
        Label { height: parent.height; text: Clock.shortDate; font.pixelSize: 14; color: Theme.muted }
        Rectangle { visible: root.unread > 0; width: 8; height: 8; radius: 4; color: Theme.accent; anchors.verticalCenter: parent.verticalCenter }
    }
    Row {
        anchors { right: parent.right; rightMargin: 16 }
        height: parent.height; spacing: 10
        Glyph { visible: Alarms.list.some(a => a.on) || Config.timerEnd > 0; name: "alarm"; size: 17; color: Theme.muted; anchors.verticalCenter: parent.verticalCenter }
        Glyph { visible: Config.doNotDisturb; name: "bell-off"; size: 17; color: Theme.muted; anchors.verticalCenter: parent.verticalCenter }
        Glyph { visible: Bluetooth.connectedCount > 0; name: "bluetooth"; size: 17; anchors.verticalCenter: parent.verticalCenter }
        Glyph {
            visible: Wifi.available && Wifi.powered
            name: Wifi.network ? "wifi-" + Wifi.bars : "wifi-none"; size: 18
            color: Wifi.network ? Theme.text : Theme.muted; anchors.verticalCenter: parent.verticalCenter
        }
        Battery { visible: Device.hasBattery; anchors.verticalCenter: parent.verticalCenter }
        Label { visible: Device.hasBattery; height: parent.height; text: Device.battery + "%"; font.pixelSize: 14 }
    }
}
