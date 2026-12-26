// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.layershell as LayerShell
import EliOS.Ui
import EliOS.System
Panel {
    id: root
    title: qsTr("Control")
    signal openSettings(string page)
    signal powerMenu()
    signal openPlayer()
    signal openMonitor()
    signal screenshot()
    width: 396; height: column.implicitHeight + 56
    Column {
        id: column
        x: 20; y: 20; width: parent.width - 40
        spacing: Theme.gap
        Grid {
            columns: 2; spacing: Theme.gap
            readonly property real cell: (parent.width - spacing) / 2
            ControlTile {
                width: parent.cell; glyph: "wifi-3"; title: qsTr("Wi-Fi")
                enabled: Wifi.available; on: Wifi.powered
                detail: !Wifi.available ? qsTr("Not available") : !Wifi.powered ? qsTr("Off") : Wifi.network || qsTr("Not connected")
                onClicked: Wifi.powered = !Wifi.powered
                onHeld: root.openSettings("wifi")
            }
            ControlTile {
                width: parent.cell; glyph: "bluetooth"; title: qsTr("Bluetooth")
                enabled: Bluetooth.available; on: Bluetooth.powered
                detail: !Bluetooth.available ? qsTr("Not available") : !Bluetooth.powered ? qsTr("Off") : Bluetooth.connectedCount ? qsTr("%n connected", "", Bluetooth.connectedCount) : qsTr("On")
                onClicked: Bluetooth.powered = !Bluetooth.powered
                onHeld: root.openSettings("bluetooth")
            }
            ControlTile {
                width: parent.cell; glyph: "rotate"; title: qsTr("Rotation")
                on: Device.hasRotationSensor && Config.autoRotate
                detail: !Device.hasRotationSensor ? qsTr("Tap to turn") : Config.autoRotate ? qsTr("Automatic") : qsTr("Locked")
                onClicked: {
                    if (Device.hasRotationSensor)
                        Config.autoRotate = !Config.autoRotate;
                    else
                        Config.rotation = { "normal": "90", "90": "180", "180": "270", "270": "normal" }[Config.rotation];
                }
            }
            ControlTile {
                width: parent.cell; glyph: Config.doNotDisturb ? "bell-off" : "bell"; title: qsTr("Quiet")
                on: Config.doNotDisturb; detail: on ? qsTr("No banners") : qsTr("Off")
                onClicked: Config.doNotDisturb = !Config.doNotDisturb
            }
        }
        NowBar { width: parent.width; visible: NowPlaying.available; onOpened: root.openPlayer() }
        LevelSlider {
            width: parent.width; glyph: "sun"; visible: Device.hasBacklight
            value: Config.brightness; onMoved: v => Config.brightness = v
        }
        LevelSlider {
            width: parent.width; glyph: Audio.muted || Audio.volume === 0 ? "volume-off" : "volume"; visible: Audio.available
            value: Audio.muted ? 0 : Audio.volume; onMoved: v => { Audio.muted = false; Audio.volume = v; }
        }
        Row {
            width: parent.width; spacing: Theme.gap
            Label {
                width: parent.width - 4 * (Theme.touch + Theme.gap); height: Theme.touch
                color: Theme.muted; size: Theme.small
                text: !Device.hasBattery ? "" : Device.charging ? qsTr("%1% and charging").arg(Device.battery) : qsTr("%1% battery").arg(Device.battery)
            }
            PushButton { glyph: "camera"; onClicked: root.screenshot() }
            PushButton { glyph: Config.darkTheme ? "sun" : "moon"; onClicked: Config.darkTheme = !Config.darkTheme }
            PushButton { glyph: "settings"; onClicked: root.openSettings("") }
            PushButton { glyph: "power"; onClicked: root.powerMenu() }
        }
        Rectangle {
            width: parent.width; height: 88; color: tap.pressed ? Theme.pressed : Theme.background; border { width: 1; color: Theme.line }
            Column {
                x: 14; y: 14; width: parent.width - 28
                MeterLine { width: parent.width; name: "CPU"; value: Meters.cpu; text: Math.round(value * 100) + "%" + (Meters.cpuMhz ? " " + (Meters.cpuMhz / 1000).toFixed(1) + " GHz" : "") }
                MeterLine { width: parent.width; name: "GPU"; value: Math.max(0, Meters.gpuAwake); on: Theme.accent; text: Meters.gpu === "off" ? qsTr("off") : Meters.gpu === "asleep" ? qsTr("asleep") : qsTr("awake") }
                MeterLine { width: parent.width; name: "MEM"; value: Meters.memory }
            }
            TapHandler { id: tap; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.openMonitor() }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("System Monitor")
        }
    }
}
