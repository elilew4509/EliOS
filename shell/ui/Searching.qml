// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
// Is somebody waiting for what a search finds? Only while the app is in front, and for three minutes:
// a radio that searches drains the battery and disturbs headphones and keyboards.
Item {
    id: root
    property bool tired: false
    readonly property bool on: Window.active && !tired
    Window.onActiveChanged: { tired = false; if (Window.active) patience.restart(); }
    Timer { id: patience; interval: 180000; running: true; onTriggered: root.tired = true }
}
