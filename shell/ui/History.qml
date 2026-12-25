// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// The past of a level (0 to 1), newest at the right, as lines of characters. Two steps to a line.
Label {
    id: root
    property var values: []
    property int lines: 5
    readonly property int columns: Math.floor(width / 8)
    size: 16; height: lines * 16
    lineHeightMode: Text.FixedHeight; lineHeight: 16; elide: Text.ElideNone; verticalAlignment: Text.AlignTop
    color: Theme.accent
    text: {
        const seen = values.slice(-columns), steps = seen.map(v => Math.max(v > 0 ? 1 : 0, Math.round(v * lines * 2)));
        const out = [];
        for (let y = lines - 1; y >= 0; y--)
            out.push((y ? " " : "·").repeat(columns - steps.length) + steps.map(s => s > 2 * y + 1 ? "█" : s > 2 * y ? "▄" : y ? " " : "·").join(""));
        return out.join("\n");
    }
}
