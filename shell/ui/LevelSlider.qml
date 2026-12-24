// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// A row of blocks that fills: easy to hit, and only the changed blocks are drawn again.
Rectangle {
    id: root
    property real value
    property string glyph
    signal moved(real value)
    implicitHeight: Theme.touch
    color: Theme.surface
    border { width: 1; color: Theme.line }
    Glyph { x: 13; anchors.verticalCenter: parent.verticalCenter; name: root.glyph; size: 24 }
    // The blocks begin after the symbol; a touch on it is silence, or the least.
    Bars { x: 48; y: 12; width: parent.width - 60; height: parent.height - 24; cell: 9; gap: 3; value: root.value }
    MouseArea {
        anchors.fill: parent
        preventStealing: true
        function set(x) { root.moved(Math.max(0, Math.min(1, (x - 48) / (width - 60)))); }
        onPressed: mouse => set(mouse.x)
        onPositionChanged: mouse => set(mouse.x)
    }
    Accessible.role: Accessible.Slider
}
