// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.layershell as LayerShell
import EliOS.Ui
import EliOS.System
Panel {
    id: root
    property string kind: "volume"
    title: kind === "volume" ? qsTr("Volume") : qsTr("Brightness")
    takesKeyboard: false
    edge: LayerShell.Window.AnchorTop
    width: 300; height: 84
    LevelSlider { visible: root.kind === "brightness"; anchors { fill: parent; margins: 10 } value: Config.brightness; glyph: "sun"; onMoved: v => Config.brightness = v }
    LevelSlider { visible: root.kind === "volume"; anchors { fill: parent; margins: 10 } value: Audio.muted ? 0 : Audio.volume; glyph: Audio.muted ? "volume-off" : "volume"; onMoved: v => Audio.volume = v }
}
