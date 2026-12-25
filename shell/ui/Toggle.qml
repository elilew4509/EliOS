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
    activeFocusOnTab: true
    Keys.onPressed: event => { if ([Qt.Key_Space, Qt.Key_Return, Qt.Key_Enter].includes(event.key)) { event.accepted = true; root.toggled(!root.checked); } }
    Rectangle { visible: root.activeFocus; anchors { fill: parent; margins: -4 } color: "transparent"; border { width: 2; color: Theme.accent } }
    TapHandler { margin: 10; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.toggled(!root.checked) }
    Accessible.role: Accessible.CheckBox
    Accessible.checked: checked
}
