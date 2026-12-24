// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
// What is playing, with its three buttons: in the control center and on the lock screen.
Rectangle {
    id: root
    signal opened()
    height: 64; radius: Theme.radius; color: Theme.raised
    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.opened() }
    Column {
        anchors { left: parent.left; leftMargin: 16; right: keys.left; rightMargin: 4; verticalCenter: parent.verticalCenter }
        spacing: 2
        Label { width: parent.width; text: NowPlaying.title; font.weight: Font.DemiBold }
        Label { width: parent.width; visible: text; text: NowPlaying.artist; color: Theme.muted; font.pixelSize: Theme.small }
    }
    Row {
        id: keys
        anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
        PushButton { glyph: "previous"; onClicked: NowPlaying.send("Previous") }
        PushButton { glyph: NowPlaying.playing ? "pause" : "play"; onClicked: NowPlaying.send("PlayPause") }
        PushButton { glyph: "next"; onClicked: NowPlaying.send("Next") }
    }
}
