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
    readonly property color ink: !enabled ? Theme.muted : primary ? Theme.onAccent : danger ? Theme.danger : Theme.text
    implicitWidth: Math.max(Theme.touch, row.implicitWidth + (text ? 32 : 24))
    implicitHeight: Theme.touch
    radius: Theme.radius
    color: primary && enabled ? (tap.pressed ? Qt.darker(Theme.accent, 1.15) : Theme.accent)
                              : tap.pressed ? Theme.pressed : Theme.raised
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 8
        Glyph { visible: root.glyph; name: root.glyph; color: root.ink; size: 22; anchors.verticalCenter: parent.verticalCenter }
        Label { visible: root.text; text: root.text; color: root.ink; font { pixelSize: root.textSize; weight: Font.Medium } anchors.verticalCenter: parent.verticalCenter }
    }
    TapHandler { id: tap; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.clicked() }
    Accessible.role: Accessible.Button
    Accessible.name: text || glyph
}
