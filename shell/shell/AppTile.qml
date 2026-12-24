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
    signal held()
    Rectangle { // feedback at once, whatever the app's own start takes
        anchors { horizontalCenter: parent.horizontalCenter; top: icon.top; margins: -7 }
        width: icon.width + 14; height: icon.height + 14
        visible: tap.pressed; color: Theme.accent
    }
    AppIcon {
        id: icon
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.labelled ? 10 : (root.height - height) / 2
        icon: root.app.icon; name: root.app.name; size: root.iconSize; color: tap.pressed ? Theme.inverse : Theme.accent
    }
    Label {
        visible: root.labelled
        anchors { top: icon.bottom; topMargin: 8 }
        width: parent.width; horizontalAlignment: Text.AlignHCenter
        text: root.app.name; color: root.ink; size: 14
    }
    TapHandler { id: tap; gesturePolicy: TapHandler.DragThreshold; onTapped: root.opened(); onLongPressed: root.held() }
    Accessible.role: Accessible.Button
    Accessible.name: app.name
}
