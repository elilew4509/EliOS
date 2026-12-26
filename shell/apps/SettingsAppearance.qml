// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Column {
    spacing: 8
    Rectangle {
        id: phosphor
        width: parent.width; height: 240; color: Theme.surface
        // Any colour: a hue and a strength. The sample follows the finger, everything else follows when it lets go.
        property real hue
        property real strength
        readonly property color sample: Theme.tube(hue, strength)
        readonly property bool own: Config.phosphor.startsWith("#")
        function read() { if (Theme.glow.hslHue >= 0) hue = Theme.glow.hslHue; strength = Math.max(0, Theme.glow.hslSaturation); }
        function choose() { Config.phosphor = sample.toString(); }
        Component.onCompleted: read()
        Label { x: 18; y: 14; text: qsTr("Phosphor") }
        Row {
            id: tubes
            x: 18; y: 50; width: parent.width - 36; spacing: 8
            Repeater {
                model: [["green", qsTr("Green")], ["amber", qsTr("Amber")], ["white", qsTr("White")], ["ice", qsTr("Ice")], ["violet", qsTr("Violet")], ["rose", qsTr("Rose")], ["lime", qsTr("Lime")]]
                Rectangle {
                    id: tube
                    required property var modelData
                    readonly property bool current: Config.phosphor === modelData[0]
                    readonly property color glow: Theme.phosphors[modelData[0]]
                    width: Math.floor((tubes.width - 48) / 7); height: 56; color: current ? glow : "#000000"; border { width: current ? 0 : 1; color: glow }
                    Label { anchors.centerIn: parent; text: tube.modelData[1]; color: tube.current ? "#000000" : tube.glow; font.weight: Font.Bold }
                    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: { Config.phosphor = tube.modelData[0]; phosphor.read(); } }
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: modelData[1]
                }
            }
        }
        Column {
            x: 18; y: 120; width: parent.width - 36 - 112; spacing: 8
            Row {
                spacing: 12
                Label { width: 84; height: Theme.touch; verticalAlignment: Text.AlignVCenter; text: qsTr("Color") }
                ColourSlider { width: phosphor.width - 36 - 112 - 96; name: qsTr("Color"); value: phosphor.hue; colour: at => Theme.tube(at, 1); onMoved: v => { phosphor.hue = v; if (phosphor.strength < 0.1) phosphor.strength = 1; } onChosen: phosphor.choose() }
            }
            Row {
                spacing: 12
                Label { width: 84; height: Theme.touch; verticalAlignment: Text.AlignVCenter; text: qsTr("Strength") }
                ColourSlider { width: phosphor.width - 36 - 112 - 96; name: qsTr("Strength"); value: phosphor.strength; colour: at => Theme.tube(phosphor.hue, at); onMoved: v => phosphor.strength = v; onChosen: phosphor.choose() }
            }
        }
        Rectangle {
            x: parent.width - 18 - 96; y: 120; width: 96; height: 2 * Theme.touch + 8
            color: phosphor.own ? phosphor.sample : "#000000"; border { width: phosphor.own ? 0 : 1; color: phosphor.sample }
            Label { anchors.centerIn: parent; text: qsTr("Your own"); color: phosphor.own ? "#000000" : phosphor.sample; font.weight: Font.Bold }
            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: phosphor.choose() }
            Accessible.role: Accessible.RadioButton
            Accessible.name: qsTr("Your own")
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
    Row2 { title: qsTr("Appointments and alarms on the home screen"); detail: qsTr("The next three. Nothing is shown when there are none."); Toggle { checked: Config.homeToday; onToggled: on => Config.homeToday = on } }
}
