// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import org.kde.layershell as LayerShell
import EliOS.Ui
// A panel over the apps. It holds the keyboard, which also makes the compositor report touches
// beside it ("dismiss"). Panels are created when opened and destroyed when closed, so a closed
// one uses no memory.
Window {
    id: root
    property int edge: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorRight
    property bool takesKeyboard: true
    property string title // in the frame
    default property alias content: body.data
    visible: true
    color: "transparent"
    LayerShell.Window.scope: "elios-panel"
    LayerShell.Window.layer: LayerShell.Window.LayerOverlay
    LayerShell.Window.anchors: edge
    LayerShell.Window.exclusionZone: 0
    LayerShell.Window.keyboardInteractivity: takesKeyboard ? LayerShell.Window.KeyboardInteractivityExclusive : LayerShell.Window.KeyboardInteractivityNone
    Rectangle {
        id: body
        anchors { fill: parent; margins: 8 }
        color: Theme.surface
        Frame { title: root.title; color: Theme.muted }
    }
}
