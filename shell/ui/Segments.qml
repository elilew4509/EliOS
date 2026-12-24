// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// A few views of one app, side by side; one is chosen.
Rectangle {
    id: root
    property var options: [] // [value, label]
    property var value
    signal chosen(var value)
    width: row.width + 8; height: Theme.touch
    radius: Theme.radius; color: Theme.surface
    Row {
        id: row
        x: 4; y: 4
        Repeater {
            model: root.options
            Rectangle {
                id: part
                required property var modelData
                readonly property bool current: modelData[0] === root.value
                width: label.implicitWidth + 36; height: root.height - 8; radius: Theme.radius - 3
                color: current ? Theme.raised : tap.pressed ? Theme.pressed : Theme.surface
                Label { id: label; anchors.centerIn: parent; text: part.modelData[1]; color: part.current ? Theme.text : Theme.muted; font.weight: part.current ? Font.DemiBold : Font.Normal }
                TapHandler { id: tap; margin: 4; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.chosen(part.modelData[0]) }
                Accessible.role: Accessible.PageTab
                Accessible.name: modelData[1]
            }
        }
    }
}
