// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// A thick bar that fills: easy to hit, and only the changed strip is redrawn.
Rectangle {
    id: root
    property real value
    property string glyph
    signal moved(real value)
    implicitHeight: Theme.touch
    radius: Theme.radius
    color: Theme.raised
    clip: true
    Rectangle {
        height: parent.height; radius: parent.radius
        width: Math.max(root.height, root.width * root.value)
        color: Theme.accent
    }
    Glyph { x: 13; anchors.verticalCenter: parent.verticalCenter; name: root.glyph; size: 22; color: Theme.onAccent }
    MouseArea {
        anchors.fill: parent
        preventStealing: true
        function set(x) { root.moved(Math.max(0, Math.min(1, x / width))); }
        onPressed: mouse => set(mouse.x)
        onPositionChanged: mouse => set(mouse.x)
    }
    Accessible.role: Accessible.Slider
}
