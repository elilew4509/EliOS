// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.layershell as LayerShell
import EliOS.Ui
import EliOS.System
Panel {
    id: root
    title: qsTr("Messages")
    signal openNote(var note)
    edge: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorLeft
    width: 440; height: Math.min(Screen.height - 60, Math.max(190, list.contentHeight + 116))
    Label { x: 22; y: 18; height: 48; text: Clock.longDate; size: Theme.title; font.weight: Font.Bold }
    PushButton { anchors { right: parent.right; rightMargin: 14 } y: 18; visible: list.count; text: qsTr("Clear"); onClicked: Notifications.dismissAll() }
    ListView {
        highlightFollowsCurrentItem: false
        id: list
        anchors { fill: parent; topMargin: 76; leftMargin: 14; rightMargin: 14; bottomMargin: 14 }
        clip: true; spacing: 8; boundsBehavior: Flickable.StopAtBounds
        model: Notifications.list
        delegate: NotificationCard {
            required property var modelData
            note: modelData
            width: ListView.view.width
            onOpened: { if (note.hasDefault) Notifications.invoke(note.id); else Notifications.dismiss(note.id); root.openNote(note); }
        }
    }
    Label { anchors.centerIn: parent; anchors.verticalCenterOffset: 24; visible: !list.count; text: qsTr("Nothing new"); color: Theme.muted }
}
