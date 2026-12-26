// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
// Where does the screen feel fingers? Fields that were touched stay lit, so a place that feels nothing stands out.
Rectangle {
    id: root
    signal done()
    readonly property int columns: Math.round(width / 64)
    readonly property int rows: Math.round(height / 64)
    property int most: 0
    property int felt: 0
    color: Theme.background
    function light(points) {
        for (const p of points) {
            const cell = cells.itemAt(Math.min(rows - 1, Math.max(0, Math.floor(p.y / height * rows))) * columns + Math.min(columns - 1, Math.max(0, Math.floor(p.x / width * columns))));
            if (cell && !cell.felt) { cell.felt = true; felt++; }
        }
    }
    Repeater {
        id: cells
        model: root.columns * root.rows
        Rectangle {
            required property int index
            property bool felt: false
            x: index % root.columns * root.width / root.columns; y: Math.floor(index / root.columns) * root.height / root.rows
            width: root.width / root.columns - 2; height: root.height / root.rows - 2
            color: felt ? Theme.pressed : Theme.surface
        }
    }
    MultiPointTouchArea {
        id: area
        anchors.fill: parent; maximumTouchPoints: 10; mouseEnabled: false
        onPressed: points => root.light(points)
        onUpdated: points => root.light(points)
        property var fingers: []
        onTouchUpdated: points => { fingers = points.map(p => ({ x: p.x, y: p.y })); root.most = Math.max(root.most, points.length); }
    }
    Repeater {
        model: area.fingers
        Item {
            required property var modelData
            Rectangle { x: parent.modelData.x - 45; y: parent.modelData.y - 45; width: 90; height: 90; color: "transparent"; border { width: 3; color: Theme.accent } }
            Label { x: parent.modelData.x - 45; y: parent.modelData.y - 72; text: Math.round(parent.modelData.x) + "," + Math.round(parent.modelData.y); color: Theme.accent }
        }
    }
    Label { anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 16 } text: qsTr("%1 of %2 fields felt a finger, at most %3 at once").arg(root.felt).arg(root.columns * root.rows).arg(root.most) }
    PushButton { anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 40 } text: qsTr("Done"); primary: true; onClicked: root.done() }
}
