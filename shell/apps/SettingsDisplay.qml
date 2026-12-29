// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Column {
    spacing: 8
    Label { text: qsTr("Brightness"); color: Theme.muted; leftPadding: 6 }
    LevelSlider { width: parent.width; glyph: "sun"; value: Config.brightness; onMoved: v => Config.brightness = v }
    Row2 {
        title: qsTr("Turn with the iPad"); detail: Device.hasRotationSensor ? "" : qsTr("No motion sensor was found.")
        Toggle { visible: Device.hasRotationSensor; checked: Config.autoRotate; onToggled: on => Config.autoRotate = on }
    }
    Choice {
        title: qsTr("Orientation"); visible: !Config.autoRotate || !Device.hasRotationSensor
        options: [["normal", qsTr("Upright")], ["90", qsTr("Left")], ["180", qsTr("Upside down")], ["270", qsTr("Right")]]
        value: Config.rotation; onChosen: v => Config.rotation = v
    }
    Choice {
        title: qsTr("Turn the screen off after")
        options: [[30, qsTr("30 s")], [120, qsTr("2 min")], [300, qsTr("5 min")], [0, qsTr("Never")]]
        value: Config.screenOffSeconds; onChosen: v => Config.screenOffSeconds = v
    }
    Choice {
        title: qsTr("Then sleep after"); detail: qsTr("Saves the most power. Not while something plays or an alarm is set.")
        options: [[30, qsTr("30 s")], [300, qsTr("5 min")], [0, qsTr("Never")]]
        value: Config.sleepSeconds; onChosen: v => Config.sleepSeconds = v
    }
}
