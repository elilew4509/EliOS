// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// Sixty dots in a circle: a clock face that costs one dot of drawing per second.
Item {
    id: root
    property real size: 320
    property int lit: 0
    width: size; height: size
    Repeater {
        model: 60
        Rectangle {
            required property int index
            readonly property real a: index * Math.PI / 30
            readonly property real r: root.size / 2 - 10
            width: index % 5 ? 8 : 14; height: width; radius: width / 2
            x: Math.round(root.size / 2 + r * Math.sin(a) - width / 2)
            y: Math.round(root.size / 2 - r * Math.cos(a) - width / 2)
            color: index < root.lit ? Theme.accent : Theme.raised
        }
    }
}
