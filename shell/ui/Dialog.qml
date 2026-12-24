// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// A question on top of an app or panel. Put the content in it; it covers its parent.
Rectangle {
    id: root
    property string title
    default property alias content: column.data
    signal dismissed()
    function open() { visible = true; }
    function close() { visible = false; }
    visible: false
    anchors.fill: parent
    z: 10
    color: Theme.dark ? "#0c0e11" : "#cfcac0" // opaque: cheaper than dimming what is behind
    MouseArea { anchors.fill: parent; onClicked: { root.close(); root.dismissed(); } }
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        // High up, so that the keyboard doesn't cover it.
        y: Math.max(16, (parent.height - height) * 0.3)
        width: Math.min(parent.width - 24, 440); height: column.implicitHeight + 44
        radius: Theme.radius + 6
        color: Theme.surface
        MouseArea { anchors.fill: parent }
        Column {
            id: column
            x: 22; y: 22; width: parent.width - 44
            spacing: 16
            Label { width: parent.width; text: root.title; font { pixelSize: Theme.title; weight: Font.DemiBold } wrapMode: Text.Wrap }
        }
    }
}
