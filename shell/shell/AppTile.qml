// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
Item {
    id: root
    property var app
    property bool labelled: true
    property int iconSize: 72
    property color ink: Theme.text
    signal opened()
    signal held(point at)     // long enough to be picked up; at: the finger, in the window
    signal carried(point at)  // and moved since
    signal dropped(point at)
    property bool faint: false // it is being carried
    property bool opening: false // tapped, and no window yet
    readonly property bool lit: tap.pressed || opening
    Rectangle { // feedback at once, whatever the app's own start takes
        anchors { horizontalCenter: parent.horizontalCenter; top: icon.top; margins: -7 }
        width: icon.width + 14; height: icon.height + 14
        visible: root.lit; color: Theme.accent
    }
    AppIcon {
        id: icon
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.labelled ? 10 : (root.height - height) / 2
        icon: root.app.icon; name: root.app.name; size: root.iconSize; color: root.lit ? Theme.inverse : Theme.accent
    }
    Label {
        visible: root.labelled
        anchors { top: icon.bottom; topMargin: 8 }
        width: parent.width; horizontalAlignment: Text.AlignHCenter
        text: root.app.name; color: root.ink; size: 14
    }
    opacity: faint ? 0.35 : 1
    TapHandler {
        id: tap
        gesturePolicy: TapHandler.DragThreshold
        onTapped: root.opened()
        onLongPressed: { finger.carrying = true; root.held(finger.point.scenePosition); }
    }
    PointHandler { // goes on when the finger leaves the tile
        id: finger
        property bool carrying: false
        onPointChanged: if (carrying && active) root.carried(point.scenePosition)
        onActiveChanged: if (!active && carrying) { carrying = false; root.dropped(point.scenePosition); }
    }
    Accessible.role: Accessible.Button
    Accessible.name: app.name
}
