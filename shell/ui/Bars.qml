// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// A level as a row of blocks. Only the blocks that change are drawn again.
Row {
    id: root
    property real value
    property int cell: 8
    property int gap: 2
    property color on: Theme.accent
    property color off: Theme.raised
    readonly property int count: Math.max(1, Math.floor((width + gap) / (cell + gap)))
    readonly property int lit: value > 0 ? Math.max(1, Math.round(Math.min(1, value) * count)) : 0
    spacing: gap
    Repeater {
        model: root.count
        Rectangle { required property int index; width: root.cell; height: root.height; color: index < root.lit ? root.on : root.off }
    }
}
