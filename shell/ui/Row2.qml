// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// A line of a settings-like list: title, optional detail, and something on the right.
Rectangle {
    id: root
    property string title
    property string detail
    property string glyph
    property bool chevron: false
    property bool pressable: chevron
    property color titleColor: Theme.text
    default property alias side: side.data
    signal clicked()
    width: parent ? parent.width : 0
    implicitHeight: Math.max(60, texts.implicitHeight + 22)
    color: tap.pressed && pressable ? Theme.pressed : Theme.surface
    radius: Theme.radius
    Glyph { id: icon; visible: root.glyph; name: root.glyph; x: 16; anchors.verticalCenter: parent.verticalCenter; color: Theme.muted }
    Column {
        id: texts
        anchors { verticalCenter: parent.verticalCenter; left: parent.left; leftMargin: root.glyph ? 54 : 18; right: side.left; rightMargin: 12 }
        spacing: 2
        Label { width: parent.width; text: root.title; color: root.titleColor }
        Label { width: parent.width; text: root.detail; visible: text; color: Theme.muted; font.pixelSize: Theme.small; wrapMode: Text.Wrap; maximumLineCount: 3 }
    }
    Row {
        id: side
        anchors { verticalCenter: parent.verticalCenter; right: parent.right; rightMargin: root.chevron ? 44 : 16 }
        spacing: 10
    }
    Glyph { visible: root.chevron; name: "chevron-right"; size: 20; color: Theme.muted; anchors { verticalCenter: parent.verticalCenter; right: parent.right; rightMargin: 14 } }
    TapHandler { id: tap; enabled: root.pressable; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.clicked() }
}
