// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// NAME [blocks] value, in one line
Row {
    id: root
    property string name
    property real value
    property string text: Math.round(value * 100) + "%"
    property color on: value > 0.9 ? Theme.danger : Theme.accent
    property int nameWidth: 36
    property int textWidth: 92
    height: 20; spacing: 10
    Label { visible: root.width >= root.nameWidth + 40; width: root.nameWidth; height: parent.height; text: root.name; size: Theme.small; color: Theme.muted }
    Bars { visible: width > 20; width: root.width - root.nameWidth - root.textWidth - 20; height: 12; anchors.verticalCenter: parent.verticalCenter; cell: 6; value: root.value; on: root.on }
    Label { width: Math.min(root.textWidth, root.width >= root.nameWidth + 40 ? root.width - root.nameWidth - 10 : root.width); height: parent.height; text: root.text; size: Theme.small; horizontalAlignment: Text.AlignRight }
}
