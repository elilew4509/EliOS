// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Column {
    spacing: 8
    Label { text: Audio.headphones ? qsTr("Bluetooth headphones. What is already playing moves to them when it starts again.") : Audio.available ? qsTr("Speakers") : qsTr("No sound hardware was found."); color: Theme.muted; leftPadding: 6; width: parent.width; wrapMode: Text.Wrap }
    LevelSlider { visible: Audio.available; width: parent.width; glyph: Audio.muted ? "volume-off" : "volume"; value: Audio.muted ? 0 : Audio.volume; onMoved: v => { Audio.muted = false; Audio.volume = v; } }
    Row2 { title: qsTr("Quiet"); detail: qsTr("Notifications arrive without a banner."); Toggle { checked: Config.doNotDisturb; onToggled: on => Config.doNotDisturb = on } }
}
