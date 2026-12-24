// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// Lines around something, with a name in the upper one: +-- NAME ---+. "twice" is the double line of a question.
Item {
    id: root
    property string title
    property bool twice: false
    property color color: Theme.line
    property color ground: Theme.surface // behind the name
    anchors.fill: parent
    Rectangle { anchors.fill: parent; color: "transparent"; border { width: 1; color: root.color } }
    Rectangle { visible: root.twice; anchors { fill: parent; margins: 3 } color: "transparent"; border { width: 1; color: root.color } }
    Rectangle {
        visible: root.title; x: 16; y: -7; width: Math.min(name.implicitWidth + 16, parent.width - 32); height: 14; color: root.ground
        Label { id: name; x: 8; width: parent.width - 16; height: 14; text: root.title.toUpperCase(); size: 14; color: Theme.muted }
    }
}
