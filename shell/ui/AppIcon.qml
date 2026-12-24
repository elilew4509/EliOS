// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// An app's icon, or its initial on a plain tile when it has none.
Item {
    id: root
    property string icon
    property string name
    property int size: 72
    width: size; height: size
    Image {
        id: image
        anchors.fill: parent
        asynchronous: true
        fillMode: Image.PreserveAspectFit
        sourceSize: Qt.size(root.size * Screen.devicePixelRatio, root.size * Screen.devicePixelRatio)
        source: root.icon ? "image://icon/" + root.icon : ""
    }
    Rectangle {
        anchors.fill: parent
        visible: image.status !== Image.Ready && image.status !== Image.Loading
        radius: root.size * 0.22
        color: Theme.raised
        Label { anchors.centerIn: parent; text: root.name.charAt(0).toUpperCase(); font.pixelSize: root.size * 0.45 }
    }
}
