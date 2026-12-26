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
    // Its numbers are made when it is first seen: several of these in a hidden form took a third of an app's start.
    property bool seen: false
    onVisibleChanged: if (visible) seen = true
    Component.onCompleted: { if (visible) seen = true; place(); }
    function place() {
        if (list.count && (list.currentIndex < count || (list.currentIndex % count) * step !== value)) { // never at the very beginning
            list.highlightMoveDuration = 0;
            list.currentIndex = count * turns / 2 + Math.round(value / step);
            list.highlightMoveDuration = 150;
        }
    }
    Rectangle { anchors.verticalCenter: parent.verticalCenter; width: parent.width; height: 52; color: Theme.surface; Frame { color: Theme.muted } }
    ListView {
        highlightResizeDuration: 0
        id: list
        anchors.fill: parent; clip: true
        model: root.seen ? root.count * root.turns : 0
        onCountChanged: root.place()
        snapMode: ListView.SnapToItem
        highlightRangeMode: ListView.StrictlyEnforceRange
        preferredHighlightBegin: (height - 52) / 2; preferredHighlightEnd: preferredHighlightBegin + 52
        highlightMoveDuration: 150; maximumFlickVelocity: 1800
        onCurrentIndexChanged: if (!count) {} else if (moving || tapped) { tapped = false; root.value = (currentIndex % root.count) * root.step; root.moved(root.value); }
        property bool tapped: false
        delegate: Label {
            id: number
            required property int index
            width: list.width; height: 52; horizontalAlignment: Text.AlignHCenter
            text: root.format((index % root.count) * root.step)
            color: ListView.isCurrentItem ? Theme.text : Theme.muted
            size: ListView.isCurrentItem ? root.textSize : root.textSize * 0.72; font.weight: Font.Bold
            TapHandler { onTapped: if (number.index !== list.currentIndex) { list.tapped = true; list.currentIndex = number.index; } }
        }
    }
    Accessible.role: Accessible.SpinBox
    Accessible.name: format(value)
}
