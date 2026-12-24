// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// What a list shows while there is nothing in it: what belongs here, and how to add the first.
Column {
    id: root
    property string glyph
    property string title
    property string detail
    anchors.centerIn: parent
    width: Math.min(parent.width - 48, 340); spacing: 8
    Glyph { anchors.horizontalCenter: parent.horizontalCenter; name: root.glyph; size: 44; color: Theme.muted }
    Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: root.title; font { pixelSize: Theme.title; weight: Font.DemiBold } }
    Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: root.detail; color: Theme.muted; wrapMode: Text.Wrap }
}
