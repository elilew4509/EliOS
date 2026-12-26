// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
// What is playing, with its three buttons: in the control center and on the lock screen.
Rectangle {
    id: root
    signal opened()
    height: 64; color: Theme.background; border { width: 1; color: Theme.line }
    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.opened() }
    Column {
        anchors { left: parent.left; leftMargin: 16; right: keys.left; rightMargin: 4; verticalCenter: parent.verticalCenter }
        spacing: 2
        Label { width: parent.width; text: NowPlaying.title; font.weight: Font.Bold }
        Label { width: parent.width; visible: text; text: NowPlaying.artist; color: Theme.muted; size: Theme.small }
    }
    Row {
        id: keys
        anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
        PushButton { visible: NowPlaying.list; glyph: "previous"; onClicked: NowPlaying.send("Previous") }
        PushButton { glyph: NowPlaying.playing ? "pause" : "play"; onClicked: NowPlaying.send("PlayPause") }
        PushButton { visible: NowPlaying.list; glyph: "next"; onClicked: NowPlaying.send("Next") }
    }
}
