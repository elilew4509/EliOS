// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Column {
    spacing: 8
    Rectangle {
        width: parent.width; height: 124; color: Theme.surface
        Label { x: 18; y: 14; text: qsTr("Phosphor") }
        Row {
            x: 18; y: 50; spacing: 12
            Repeater {
                model: [["green", qsTr("Green")], ["amber", qsTr("Amber")], ["white", qsTr("White")], ["ice", qsTr("Ice")]]
                Rectangle {
                    id: tube
                    required property var modelData
                    readonly property bool current: Config.phosphor === modelData[0]
                    readonly property color glow: Theme.phosphors[modelData[0]]
                    width: 104; height: 56; color: current ? glow : "#000000"; border { width: current ? 0 : 1; color: glow }
                    Label { anchors.centerIn: parent; text: tube.modelData[1]; color: tube.current ? "#000000" : tube.glow; font.weight: Font.Bold }
                    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: Config.phosphor = tube.modelData[0] }
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: modelData[1]
                }
            }
        }
    }
    Choice {
        title: qsTr("Screen"); detail: qsTr("Dark letters are easier to read in sunlight.")
        options: [[true, qsTr("Glowing letters")], [false, qsTr("Dark letters")]]; value: Config.darkTheme; onChosen: v => Config.darkTheme = v
    }
    Choice {
        title: qsTr("Home screen"); value: Theme.wallpapers.includes(Config.wallpaper) ? Config.wallpaper : "scan"; onChosen: v => Config.wallpaper = v
        options: [["scan", qsTr("Lines")], ["grid", qsTr("Grid")], ["dots", qsTr("Dots")], ["blank", qsTr("Plain")]]
    }
    Row2 { title: qsTr("Processor and GPU in the status bar"); detail: qsTr("Measured every two seconds while the screen is on."); Toggle { checked: Config.showMeters; onToggled: on => Config.showMeters = on } }
    Row2 { title: qsTr("On-screen keyboard"); detail: qsTr("Opens by itself when you tap a text field."); Toggle { checked: Config.showKeyboard; onToggled: on => Config.showKeyboard = on } }
    Choice {
        title: qsTr("Keyboard layout"); detail: qsTr("Hold a key for its other letters, and the top row for digits.")
        options: [["qwerty", "QWERTY"], ["qwertz", "QWERTZ"], ["azerty", "AZERTY"]]; value: Config.keyboardLayout; onChosen: v => Config.keyboardLayout = v
    }
}
