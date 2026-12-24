// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
Rectangle {
    id: root
    property bool checked
    signal toggled(bool on)
    implicitWidth: 56; implicitHeight: 32
    radius: 16
    color: checked ? Theme.accent : Theme.pressed
    Rectangle {
        width: 26; height: 26; radius: 13; y: 3
        x: root.checked ? 27 : 3
        color: root.checked ? Theme.onAccent : Theme.surface
    }
    TapHandler { margin: 10; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.toggled(!root.checked) }
    Accessible.role: Accessible.CheckBox
    Accessible.checked: checked
}
