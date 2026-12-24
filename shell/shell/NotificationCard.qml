// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Rectangle {
    id: root
    property var note
    signal opened()
    height: column.implicitHeight + 24
    radius: Theme.radius
    color: tap.pressed ? Theme.pressed : Theme.raised
    TapHandler { id: tap; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.opened() }
    Column {
        id: column
        x: 16; y: 12; width: parent.width - 32 - 40
        spacing: 3
        Label { width: parent.width; text: root.note.app + "  ·  " + Qt.formatTime(root.note.time, Config.clock24h ? "HH:mm" : "h:mm ap"); color: Theme.muted; font.pixelSize: Theme.small }
        Label { width: parent.width; text: root.note.summary; font.weight: Font.DemiBold; color: root.note.urgency > 1 ? Theme.danger : Theme.text }
        Label { width: parent.width; visible: text; text: root.note.body.replace(/<[^>]*>/g, ""); wrapMode: Text.Wrap; maximumLineCount: 4; font.pixelSize: 15 }
        Row {
            spacing: 8; topPadding: root.note.actions.length ? 6 : 0
            Repeater {
                model: root.note.actions
                PushButton { required property var modelData; text: modelData.label; color: Theme.surface; onClicked: Notifications.invoke(root.note.id, modelData.id) }
            }
        }
    }
    PushButton { anchors { right: parent.right; top: parent.top } glyph: "close"; color: "transparent"; onClicked: Notifications.dismiss(root.note.id) }
}
