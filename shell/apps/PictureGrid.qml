// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
// Small pictures of files, side by side. Only those on the screen are in memory.
GridView {
    highlightFollowsCurrentItem: false
    id: root
    property real shape: 1 // height by width
    signal chosen(int index)
    readonly property int columns: Math.max(2, Math.round(width / 210))
    clip: true
    cellWidth: Math.floor(width / columns); cellHeight: Math.floor((cellWidth - 10) * shape) + 10
    cacheBuffer: 0
    delegate: Item {
        id: cell
        required property int index
        required property string modelData
        width: root.cellWidth; height: root.cellHeight
        Rectangle {
            width: parent.width - 10; height: parent.height - 10; color: Theme.surface
            Image {
                anchors.fill: parent
                asynchronous: true; cache: false; fillMode: Image.PreserveAspectCrop; clip: true
                sourceSize: Qt.size(width * Screen.devicePixelRatio, height * Screen.devicePixelRatio)
                source: width > 0 ? "image://picture/crop/" + encodeURIComponent(cell.modelData) : ""
            }
            Rectangle { anchors.fill: parent; visible: tap.pressed; color: "transparent"; border { width: 4; color: Theme.accent } }
            TapHandler { id: tap; gesturePolicy: TapHandler.DragThreshold; onTapped: root.chosen(cell.index) }
        }
        Accessible.role: Accessible.Button
        Accessible.name: modelData.split("/").pop()
    }
}
