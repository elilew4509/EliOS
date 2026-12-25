// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
// A row of blocks, each in the colour it stands for. "moved" while the finger is on it, "chosen" when it lets go.
Item {
    id: root
    property real value // 0 to 1
    property var colour: at => "#000000" // of a place from 0 to 1
    property string name
    readonly property int count: 40
    signal moved(real value)
    signal chosen()
    implicitHeight: Theme.touch
    Repeater {
        model: root.count
        Rectangle {
            required property int index
            readonly property bool current: index === Math.round(root.value * (root.count - 1))
            readonly property real pace: root.width / root.count
            x: Math.round(index * pace); width: Math.round((index + 1) * pace) - x - 2
            y: current ? 0 : 12; height: root.height - 2 * y
            color: root.colour(index / (root.count - 1))
        }
    }
    MouseArea {
        anchors.fill: parent
        preventStealing: true
        function set(x) { root.moved(Math.max(0, Math.min(1, x / width))); }
        onPressed: mouse => set(mouse.x)
        onPositionChanged: mouse => set(mouse.x)
        onReleased: root.chosen()
        onCanceled: root.chosen()
    }
    Accessible.role: Accessible.Slider
    Accessible.name: name
}
