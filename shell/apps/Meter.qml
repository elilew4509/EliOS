// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
Rectangle {
    id: root
    property string title
    property string detail
    property real value
    height: 104; color: Theme.surface; border { width: 1; color: Theme.line }
    Label { x: 16; y: 12; text: root.title; color: Theme.muted; size: Theme.small }
    Label { x: 16; y: 32; width: parent.width - 32; text: root.detail; font.weight: Font.Bold }
    Bars { x: 16; y: 72; width: parent.width - 32; height: 14; value: root.value || 0; on: root.value > 0.9 ? Theme.danger : Theme.accent }
}
