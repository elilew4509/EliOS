// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Column {
    spacing: 8
    Choice { title: qsTr("Theme"); options: [[true, qsTr("Dark")], [false, qsTr("Light")]]; value: Config.darkTheme; onChosen: v => Config.darkTheme = v }
    Rectangle {
        width: parent.width; height: 116; radius: Theme.radius; color: Theme.surface
        Label { x: 18; y: 14; text: qsTr("Accent") }
        Row {
            x: 18; y: 50; spacing: 12
            Repeater {
                model: Theme.accents
                Rectangle {
                    required property string modelData
                    width: 48; height: 48; radius: 24; color: modelData
                    border { width: Config.accent === modelData ? 4 : 0; color: Theme.text }
                    TapHandler { onTapped: Config.accent = parent.modelData }
                }
            }
        }
    }
    Rectangle {
        width: parent.width; height: 158; radius: Theme.radius; color: Theme.surface
        Label { x: 18; y: 14; text: qsTr("Home screen") }
        Row {
            x: 18; y: 50; spacing: 12
            Repeater {
                model: Object.keys(Theme.wallpapers)
                Rectangle {
                    required property string modelData
                    width: 80; height: 90; radius: 12
                    gradient: Gradient { GradientStop { position: 0; color: Theme.wallpapers[modelData][0] } GradientStop { position: 1; color: Theme.wallpapers[modelData][1] } }
                    border { width: Config.wallpaper === modelData ? 4 : 0; color: Theme.text }
                    TapHandler { onTapped: Config.wallpaper = parent.modelData }
                }
            }
        }
    }
    Row2 { title: qsTr("On-screen keyboard"); detail: qsTr("Opens by itself when you tap a text field."); Toggle { checked: Config.showKeyboard; onToggled: on => Config.showKeyboard = on } }
    Choice {
        title: qsTr("Keyboard layout"); detail: qsTr("Hold a key for its other letters, and the top row for digits.")
        options: [["qwerty", "QWERTY"], ["qwertz", "QWERTZ"], ["azerty", "AZERTY"]]; value: Config.keyboardLayout; onChosen: v => Config.keyboardLayout = v
    }
}
