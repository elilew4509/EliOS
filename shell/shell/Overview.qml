// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import org.kde.layershell as LayerShell
import EliOS.Ui
import EliOS.System
Window {
    id: root
    signal closed()
    visible: true
    color: Theme.background
    LayerShell.Window.scope: "elios-overview"
    LayerShell.Window.layer: LayerShell.Window.LayerOverlay
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: 0
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityExclusive
    Shade { anchors.fill: parent; pattern: "scan"; color: Theme.surface }
    TapHandler { onTapped: root.closed() }
    Item { // a real keyboard: the arrows, and Return
        focus: true
        Keys.onLeftPressed: list.decrementCurrentIndex()
        Keys.onRightPressed: list.incrementCurrentIndex()
        Keys.onReturnPressed: if (list.count) { Compositor.send("show " + Compositor.windows[list.currentIndex].id); root.closed(); }
        Keys.onDeletePressed: if (list.count) Compositor.send("close " + Compositor.windows[list.currentIndex].id)
    }
    ListView {
        highlightResizeDuration: 0
        id: list
        anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter }
        height: pictureHeight + 56
        // Cards have the shape of the screen, whichever way it is turned.
        readonly property real shape: root.width > 0 ? root.height / root.width : 0.75
        readonly property real cardWidth: Math.min(width * 0.6, (root.height - 200) / shape)
        readonly property real pictureHeight: cardWidth * shape
        orientation: ListView.Horizontal
        spacing: 28; leftMargin: 40; rightMargin: 40
        model: Compositor.windows
        delegate: Item {
            id: card
            required property var modelData
            required property int index
            readonly property var app: Applications.find(modelData.app_id)
            width: list.cardWidth; height: list.height
            Item {
                id: slab
                width: parent.width; height: parent.height
                Row {
                    height: 52; spacing: 12
                    AppIcon { size: 36; icon: card.app.icon || ""; name: card.app.name || card.modelData.title || "?"; anchors.verticalCenter: parent.verticalCenter }
                    Label { width: list.cardWidth - 170; height: parent.height; text: card.app.name || card.modelData.title || card.modelData.app_id; font.weight: Font.Bold }
                }
                PushButton { // beside the app on screen, or no longer
                    readonly property bool paired: Compositor.beside > 0 && [Compositor.active, Compositor.beside].includes(card.modelData.id)
                    anchors { right: parent.right; rightMargin: 60 }
                    visible: Compositor.windows.length > 1; glyph: "beside"; primary: paired; color: Theme.background
                    Accessible.name: paired ? qsTr("Alone on the screen") : qsTr("Beside the other app")
                    onClicked: { Compositor.send((paired ? "alone " : "beside ") + card.modelData.id); root.closed(); }
                }
                PushButton { anchors.right: parent.right; glyph: "close"; color: Theme.background; onClicked: Compositor.send("close " + card.modelData.id) }
                Rectangle {
                    y: 56; width: parent.width; height: parent.height - 56
                    color: Theme.surface
                    border { width: 2; color: Compositor.keyboard && card.ListView.isCurrentItem ? Theme.accent : Theme.muted }
                    Image { anchors { fill: parent; margins: 2 } source: card.modelData.thumbnail ? "file://" + card.modelData.thumbnail : ""; fillMode: Image.PreserveAspectCrop; verticalAlignment: Image.AlignTop; cache: false }
                    TapHandler { onTapped: { Compositor.send("show " + card.modelData.id); root.closed(); } }
                }
                DragHandler {
                    id: drag
                    xAxis.enabled: false; yAxis.maximum: 0
                    onActiveChanged: if (!active) {
                        if (slab.y < -120)
                            Compositor.send("close " + card.modelData.id);
                        slab.y = 0;
                    }
                }
            }
        }
    }
    Label { anchors.centerIn: parent; visible: !list.count; text: qsTr("No open apps"); color: Theme.muted; size: Theme.title }
}
