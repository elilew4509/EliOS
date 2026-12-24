// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
Rectangle {
    id: root
    property string title
    property string detail
    property real value
    height: 104; radius: Theme.radius; color: Theme.surface
    Label { x: 16; y: 12; text: root.title; color: Theme.muted; font.pixelSize: Theme.small }
    Label { x: 16; y: 32; width: parent.width - 32; text: root.detail; font.weight: Font.DemiBold }
    Rectangle {
        x: 16; y: 74; width: parent.width - 32; height: 10; radius: 5; color: Theme.raised
        Rectangle { height: 10; radius: 5; width: Math.max(10, parent.width * Math.min(1, root.value || 0)); color: root.value > 0.9 ? Theme.danger : Theme.accent }
    }
}
