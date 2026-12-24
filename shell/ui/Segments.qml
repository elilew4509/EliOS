// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// A few views of one app, side by side; one is chosen.
Rectangle {
    id: root
    property var options: [] // [value, label]
    property var value
    signal chosen(var value)
    width: row.width + 8; height: Theme.touch
    color: Theme.surface; border { width: 1; color: Theme.line }
    Row {
        id: row
        x: 4; y: 4
        Repeater {
            model: root.options
            Rectangle {
                id: part
                required property var modelData
                readonly property bool current: modelData[0] === root.value
                width: label.implicitWidth + 32; height: root.height - 8
                color: current ? Theme.accent : tap.pressed ? Theme.pressed : Theme.surface
                Label { id: label; anchors.centerIn: parent; text: part.modelData[1]; color: part.current ? Theme.inverse : Theme.muted; font.weight: part.current ? Font.Bold : Font.Normal }
                TapHandler { id: tap; margin: 4; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.chosen(part.modelData[0]) }
                Accessible.role: Accessible.PageTab
                Accessible.name: modelData[1]
            }
        }
    }
}
