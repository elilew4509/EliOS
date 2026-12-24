// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// Digits built of blocks, as programs without a large font used to write them. For the time.
Item {
    id: root
    property string text
    property int block: 12
    property color color: Theme.accent
    property color shade: Theme.raised // the glow around a block
    readonly property var shapes: ({
        "0": ["###", "# #", "# #", "# #", "###"], "1": [" # ", "## ", " # ", " # ", "###"], "2": ["###", "  #", "###", "#  ", "###"],
        "3": ["###", "  #", "###", "  #", "###"], "4": ["# #", "# #", "###", "  #", "  #"], "5": ["###", "#  ", "###", "  #", "###"],
        "6": ["###", "#  ", "###", "# #", "###"], "7": ["###", "  #", "  #", "  #", "  #"], "8": ["###", "# #", "###", "# #", "###"],
        "9": ["###", "# #", "###", "  #", "###"], ":": [" ", "#", " ", "#", " "], "-": ["   ", "   ", "###", "   ", "   "] })
    readonly property var cells: {
        const all = []; let x = 0;
        for (const c of text) {
            const shape = shapes[c] || ["  "];
            shape.forEach((row, y) => Array.from(row).forEach((dot, i) => { if (dot === "#") all.push({ x: x + i, y: y }); }));
            x += shape[0].length + 1;
        }
        return { all: all, width: Math.max(0, x - 1) };
    }
    // Characters are twice as high as wide, and so are the blocks.
    readonly property int high: Math.round(block * 1.5)
    implicitWidth: cells.width * block; implicitHeight: 5 * high
    Repeater { model: root.cells.all; Rectangle { required property var modelData; x: modelData.x * root.block - 3; y: modelData.y * root.high - 3; width: root.block + 5; height: root.high + 5; color: root.shade } }
    Repeater { model: root.cells.all; Rectangle { required property var modelData; x: modelData.x * root.block; y: modelData.y * root.high; width: root.block - 1; height: root.high - 1; color: root.color } }
    Accessible.role: Accessible.StaticText
    Accessible.name: text
}
