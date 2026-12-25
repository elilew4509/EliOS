// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
Rectangle {
    id: root
    property string text
    property string glyph
    property int textSize: Theme.body
    property bool primary: false
    property bool danger: false
    signal clicked()
    readonly property color ink: !enabled ? Theme.muted : full ? Theme.inverse : danger ? Theme.danger : Theme.text
    implicitWidth: Math.max(Theme.touch, row.implicitWidth + (text ? 36 : 24))
    implicitHeight: Theme.touch
    color: Theme.surface
    // Pressed, or the likeliest choice: turned round, as a terminal marks things.
    readonly property bool full: enabled && (primary !== tap.pressed)
    Rectangle { anchors.fill: parent; visible: root.full; color: root.danger ? Theme.danger : Theme.accent }
    component Bracket: Item {
        property bool closing: false
        readonly property color line: root.full ? Theme.inverse : root.enabled ? Theme.muted : Theme.line
        width: 6; height: parent.height
        Rectangle { x: parent.closing ? 4 : 0; y: 6; width: 2; height: parent.height - 12; color: parent.line }
        Rectangle { y: 6; width: 6; height: 2; color: parent.line }
        Rectangle { y: parent.height - 8; width: 6; height: 2; color: parent.line }
    }
    Bracket { x: 4 }
    Bracket { x: parent.width - 10; closing: true }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 8
        Glyph { visible: root.glyph; name: root.glyph; color: root.ink; size: 22; anchors.verticalCenter: parent.verticalCenter }
        Label { visible: root.text; text: root.text; color: root.ink; size: root.textSize; font.weight: Font.Bold; anchors.verticalCenter: parent.verticalCenter }
    }
    activeFocusOnTab: true
    Keys.onPressed: event => { if ([Qt.Key_Space, Qt.Key_Return, Qt.Key_Enter].includes(event.key)) { event.accepted = true; root.clicked(); } }
    Rectangle { visible: root.activeFocus; anchors { fill: parent; margins: -3 } color: "transparent"; border { width: 2; color: Theme.accent } }
    TapHandler { id: tap; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.clicked() }
    Accessible.role: Accessible.Button
    Accessible.name: text || glyph
}
