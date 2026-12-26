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
    property bool chosen: false // turned round, as a terminal marks things
    property color titleColor: Theme.text
    default property alias side: side.data
    signal clicked()
    signal held()
    width: parent ? parent.width : 0
    implicitHeight: Math.max(60, texts.implicitHeight + 22)
    color: tap.pressed && pressable ? Theme.pressed : chosen ? Theme.accent : Theme.surface
    Rectangle { width: 3; height: parent.height; visible: tap.pressed && root.pressable; color: Theme.accent }
    Glyph { id: icon; visible: root.glyph; name: root.glyph; x: 16; anchors.verticalCenter: parent.verticalCenter; color: root.chosen ? Theme.inverse : Theme.muted }
    Column {
        id: texts
        anchors { verticalCenter: parent.verticalCenter; left: parent.left; leftMargin: root.glyph ? 54 : 18; right: side.left; rightMargin: 12 }
        spacing: 2
        Label { width: parent.width; text: root.title; color: root.chosen ? Theme.inverse : root.titleColor; font.weight: root.chosen ? Font.Bold : Font.Normal }
        Label { width: parent.width; text: root.detail; visible: text; color: root.chosen ? Theme.inverse : Theme.muted; size: Theme.small; wrapMode: Text.Wrap; maximumLineCount: 3 }
    }
    Row {
        id: side
        anchors { verticalCenter: parent.verticalCenter; right: parent.right; rightMargin: root.chevron ? 44 : 16 }
        spacing: 10
    }
    Glyph { visible: root.chevron; name: "chevron-right"; size: 20; color: Theme.muted; anchors { verticalCenter: parent.verticalCenter; right: parent.right; rightMargin: 14 } }
    activeFocusOnTab: pressable
    Keys.onPressed: event => { if (root.pressable && [Qt.Key_Space, Qt.Key_Return, Qt.Key_Enter].includes(event.key)) { event.accepted = true; root.clicked(); } }
    Rectangle { visible: root.activeFocus; anchors.fill: parent; color: "transparent"; border { width: 2; color: root.chosen ? Theme.inverse : Theme.accent } }
    TapHandler { id: tap; enabled: root.pressable; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.clicked(); onLongPressed: root.held() }
}
