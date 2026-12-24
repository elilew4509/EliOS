// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.layershell as LayerShell
import EliOS.Ui
import EliOS.System
Panel {
    title: qsTr("Volume")
    takesKeyboard: false
    edge: LayerShell.Window.AnchorTop
    width: 300; height: 84
    LevelSlider { anchors { fill: parent; margins: 10 } value: Audio.muted ? 0 : Audio.volume; glyph: Audio.muted ? "volume-off" : "volume"; onMoved: v => Audio.volume = v }
}
