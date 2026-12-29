// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
// The fish on the lock screen, with a piece of the pond to see what a change does.
Column {
    id: root
    spacing: 8
    readonly property var keys: ["fishColors", "fishTypes", "fishSize", "fishSpeed", "fishCount", "fishShy", "fishRipples", "fishLeaves"]
    readonly property bool own: Config.fishColors.startsWith("#")
    // A name, a row of blocks, and what it stands at.
    component Dial: Row {
        id: dial
        property string name
        property string says
        property real value // 0 to 1
        signal moved(real value)
        width: parent.width; spacing: 12
        Label { width: 84; height: Theme.touch; verticalAlignment: Text.AlignVCenter; text: dial.name }
        LevelSlider { width: parent.width - 84 - 64 - 24; value: dial.value; onMoved: v => dial.moved(v); Accessible.name: dial.name }
        Label { width: 64; height: Theme.touch; verticalAlignment: Text.AlignVCenter; horizontalAlignment: Text.AlignRight; text: dial.says; color: Theme.muted }
    }
    Row2 { title: qsTr("Fish on the lock screen"); detail: qsTr("They swim behind the clock while it is lit."); Toggle { checked: Config.lockPond; onToggled: on => Config.lockPond = on } }
    Rectangle {
        width: parent.width; height: 250; color: Theme.background; border { width: 1; color: Theme.line }
        Loader {
            id: water
            anchors { fill: parent; margins: 1 }
            active: Config.lockPond
            sourceComponent: Pond {
                clip: true
                ink: Theme.accent; ground: Theme.background
                running: Qt.application.state === Qt.ApplicationActive
                colors: Config.fishColors; types: Config.fishTypes; size: Config.fishSize; speed: Config.fishSpeed; count: Config.fishCount
                shy: Config.fishShy; ripples: Config.fishRipples; leaves: Config.fishLeaves
            }
        }
        Label { visible: !Config.lockPond; anchors.centerIn: parent; text: qsTr("No fish"); color: Theme.muted }
        TapHandler { onTapped: at => { if (water.item) water.item.touch(at.position); } }
    }
    Rectangle {
        width: parent.width; height: dials.height + 28; color: Theme.surface
        Column {
            id: dials
            x: 18; y: 14; width: parent.width - 36; spacing: 8
            Dial { name: qsTr("Size"); says: Math.round(Config.fishSize * 100) + "%"; value: (Config.fishSize - 0.5) / 1.3; onMoved: v => Config.fishSize = Math.round((0.5 + 1.3 * v) * 20) / 20 }
            Dial { name: qsTr("Speed"); says: Math.round(Config.fishSpeed * 100) + "%"; value: (Config.fishSpeed - 0.25) / 2.25; onMoved: v => Config.fishSpeed = Math.round((0.25 + 2.25 * v) * 20) / 20 }
            Dial { name: qsTr("Number"); says: Config.fishCount; value: Config.fishCount / 12; onMoved: v => Config.fishCount = Math.max(1, Math.round(v * 12)) }
        }
    }
    Rectangle {
        id: tint
        width: parent.width; height: paints.height + 28; color: Theme.surface
        property real hue: 0.05
        property real strength: 1
        readonly property color sample: Theme.tube(hue, strength)
        function choose() { Config.fishColors = sample.toString(); }
        Component.onCompleted: if (root.own) { const c = Qt.color(Config.fishColors); hue = Math.max(0, c.hslHue); strength = c.hslSaturation; }
        Column {
            id: paints
            x: 18; y: 14; width: parent.width - 36; spacing: 8
            Label { text: qsTr("Color") }
            Flow {
                width: parent.width; spacing: 8
                PushButton { text: qsTr("Real fish"); primary: Config.fishColors === "natural"; onClicked: Config.fishColors = "natural" }
                PushButton { text: qsTr("Like the theme"); primary: Config.fishColors === "theme"; onClicked: Config.fishColors = "theme" }
                PushButton { text: qsTr("Your own"); primary: root.own; onClicked: tint.choose() }
            }
            Label { visible: !root.own && Config.fishColors !== "natural"; width: parent.width; text: qsTr("White spots stay white."); color: Theme.muted; size: Theme.small }
            ColourSlider { visible: root.own; width: parent.width; name: qsTr("Color"); value: tint.hue; colour: at => Theme.tube(at, 1); onMoved: v => { tint.hue = v; if (tint.strength < 0.1) tint.strength = 1; } onChosen: tint.choose() }
            ColourSlider { visible: root.own; width: parent.width; name: qsTr("Strength"); value: tint.strength; colour: at => Theme.tube(tint.hue, at); onMoved: v => tint.strength = v; onChosen: tint.choose() }
        }
    }
    Rectangle {
        width: parent.width; height: kinds.height + 28; color: Theme.surface
        Column {
            id: kinds
            x: 18; y: 14; width: parent.width - 36; spacing: 10
            Label { text: qsTr("Types") }
            Label { width: parent.width; text: qsTr("As many as you like. The first seven are koi."); color: Theme.muted; size: Theme.small; wrapMode: Text.Wrap }
            Flow {
                width: parent.width; spacing: 8
                Repeater {
                    model: [["kohaku", qsTr("Red patches")], ["sanke", qsTr("Black spots")], ["showa", qsTr("Dark")], ["tancho", qsTr("Red disc")], ["ogon", qsTr("Gold")], ["asagi", qsTr("Blue")],
                        ["butterfly", qsTr("Long fins")], ["goldfish", qsTr("Goldfish")], ["minnow", qsTr("Minnows")]]
                    PushButton {
                        required property var modelData
                        readonly property bool there: Config.fishTypes.includes(modelData[0])
                        text: modelData[1]; primary: there
                        onClicked: { // the last one stays: for none there is the switch above
                            const left = Config.fishTypes.filter(t => t !== modelData[0]);
                            if (!there) Config.fishTypes = left.concat(modelData[0]);
                            else if (left.length) Config.fishTypes = left;
                        }
                    }
                }
            }
        }
    }
    Row2 { title: qsTr("Shy of fingers"); detail: qsTr("A touch on the water makes them dart away."); Toggle { checked: Config.fishShy; onToggled: on => Config.fishShy = on } }
    Row2 { title: qsTr("Ripples"); Toggle { checked: Config.fishRipples; onToggled: on => Config.fishRipples = on } }
    Row2 { title: qsTr("Water lilies"); Toggle { checked: Config.fishLeaves; onToggled: on => Config.fishLeaves = on } }
    Row2 { title: qsTr("As they were at first"); PushButton { text: qsTr("Reset"); onClicked: root.keys.forEach(key => Config.reset(key)) } }
}
