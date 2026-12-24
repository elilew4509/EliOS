// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// Numbers to spin with a finger, without an end: after 59 comes 0. A tap on the one above or
// below moves by one.
Item {
    id: root
    property int count: 60
    property int value: 0
    property int step: 1
    property int textSize: 30
    property var format: v => String(v).padStart(2, "0")
    signal moved(int value)
    readonly property int turns: 40
    implicitWidth: 76; implicitHeight: 156
    onValueChanged: place()
    onCountChanged: place()
    Component.onCompleted: place()
    function place() {
        if (list.count && (list.currentIndex % count) * step !== value) {
            list.highlightMoveDuration = 0;
            list.currentIndex = count * turns / 2 + Math.round(value / step);
            list.highlightMoveDuration = 150;
        }
    }
    Rectangle { anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: 52; radius: Theme.radius; color: Theme.raised }
    ListView {
        id: list
        anchors.fill: parent; clip: true
        model: root.count * root.turns
        snapMode: ListView.SnapToItem
        highlightRangeMode: ListView.StrictlyEnforceRange
        preferredHighlightBegin: (height - 52) / 2; preferredHighlightEnd: preferredHighlightBegin + 52
        highlightMoveDuration: 150; maximumFlickVelocity: 1800
        onCurrentIndexChanged: if (moving || tapped) { tapped = false; root.value = (currentIndex % root.count) * root.step; root.moved(root.value); }
        property bool tapped: false
        delegate: Label {
            id: number
            required property int index
            width: list.width; height: 52; horizontalAlignment: Text.AlignHCenter
            text: root.format((index % root.count) * root.step)
            color: ListView.isCurrentItem ? Theme.text : Theme.muted
            font { pixelSize: ListView.isCurrentItem ? root.textSize : root.textSize * 0.72; weight: Font.Medium }
            TapHandler { onTapped: if (number.index !== list.currentIndex) { list.tapped = true; list.currentIndex = number.index; } }
        }
    }
    Accessible.role: Accessible.SpinBox
    Accessible.name: format(value)
}
