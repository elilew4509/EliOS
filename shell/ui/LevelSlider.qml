// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// A row of blocks that fills: easy to hit, and only the changed blocks are drawn again.
Rectangle {
    id: root
    property real value
    property string glyph
    readonly property int inset: glyph ? 48 : 12
    signal moved(real value)
    implicitHeight: Theme.touch
    color: Theme.surface
    border { width: 1; color: Theme.line }
    Glyph { visible: root.glyph; x: 13; anchors.verticalCenter: parent.verticalCenter; name: root.glyph; size: 24 }
    // The blocks begin after the symbol; a touch on it is silence, or the least.
    Bars { x: root.inset; y: 12; width: parent.width - root.inset - 12; height: parent.height - 24; cell: 9; gap: 3; value: root.value }
    MouseArea {
        anchors.fill: parent
        preventStealing: true
        function set(x) { root.moved(Math.max(0, Math.min(1, (x - root.inset) / (width - root.inset - 12)))); }
        onPressed: mouse => set(mouse.x)
        onPositionChanged: mouse => set(mouse.x)
    }
    Accessible.role: Accessible.Slider
}
