// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.layershell as LayerShell
import EliOS.Ui
Panel {
    id: root
    property var note
    signal opened()
    signal closed()
    takesKeyboard: false
    edge: LayerShell.Window.AnchorTop
    width: 440; height: card.height + 16
    NotificationCard { id: card; width: parent.width; note: root.note; onOpened: root.opened() }
    onNoteChanged: if (note && note.urgency < 2) rest.restart(); else rest.stop() // the next one has its whole time, too
    Timer { id: rest; interval: 5000; onTriggered: root.closed() }
}
