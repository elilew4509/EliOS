// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
Rectangle {
    id: root
    property string glyph
    property string title
    property string detail
    property bool on
    signal clicked()
    signal held()
    readonly property color ink: !enabled ? Theme.muted : on ? Theme.onAccent : Theme.text
    height: 72; radius: Theme.radius
    color: on && enabled ? Theme.accent : tap.pressed ? Theme.pressed : Theme.raised
    Glyph { x: 14; anchors.verticalCenter: parent.verticalCenter; name: root.glyph; color: root.ink }
    Column {
        anchors { left: parent.left; leftMargin: 48; right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
        Label { width: parent.width; text: root.title; color: root.ink; font.weight: Font.Medium }
        Label { width: parent.width; text: root.detail; color: root.ink; font.pixelSize: Theme.small }
    }
    TapHandler { id: tap; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.clicked(); onLongPressed: root.held() }
    Accessible.role: Accessible.Button
    Accessible.name: title + ", " + detail
}
