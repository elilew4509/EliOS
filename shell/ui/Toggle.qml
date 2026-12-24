// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
Rectangle {
    id: root
    property bool checked
    signal toggled(bool on)
    implicitWidth: 56; implicitHeight: 32
    color: Theme.background
    border { width: 1; color: checked ? Theme.accent : Theme.line }
    Rectangle {
        x: root.checked ? 20 : 3; y: 3; width: 33; height: 26
        color: root.checked ? Theme.accent : Theme.raised
        Label { anchors.centerIn: parent; text: root.checked ? "ON" : "OFF"; color: root.checked ? Theme.inverse : Theme.muted; font.weight: Font.Bold; size: 14 }
    }
    TapHandler { margin: 10; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.toggled(!root.checked) }
    Accessible.role: Accessible.CheckBox
    Accessible.checked: checked
}
