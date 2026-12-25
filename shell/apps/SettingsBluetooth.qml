// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Column {
    spacing: 8
    Searching { onOnChanged: Bluetooth.discover(on); Component.onCompleted: if (on) Bluetooth.discover(true) }
    Component.onDestruction: Bluetooth.discover(false)
    Row2 {
        title: qsTr("Bluetooth")
        detail: !Bluetooth.available ? qsTr("No Bluetooth hardware was found.") : Bluetooth.error || (Bluetooth.discovering ? qsTr("Looking for devices...") : "")
        Toggle { visible: Bluetooth.available; checked: Bluetooth.powered; onToggled: on => { Bluetooth.powered = on; } }
    }
    Row2 {
        visible: Bluetooth.prompt; title: Bluetooth.prompt; glyph: "keyboard"
        detail: Bluetooth.promptTyped > 0 ? "*".repeat(Bluetooth.promptTyped) : ""
        PushButton { visible: Bluetooth.promptNeedsAnswer; text: qsTr("No"); onClicked: Bluetooth.answer(false) }
        PushButton { visible: Bluetooth.promptNeedsAnswer; text: qsTr("Yes"); primary: true; onClicked: Bluetooth.answer(true) }
    }
    Repeater {
        model: Bluetooth.powered ? Bluetooth.devices : []
        Row2 {
            id: row
            required property var modelData
            title: modelData.name; glyph: (modelData.kind || "").startsWith("input-") ? "keyboard" : modelData.audio ? "headphones" : "bluetooth"
            readonly property bool there: modelData.paired && modelData.connected // a keyboard connects before it is paired
            readonly property bool busy: Bluetooth.busy === modelData.path && !there
            detail: busy ? (modelData.paired ? qsTr("Connecting...") : qsTr("Pairing...")) : (there ? qsTr("Connected") : modelData.paired ? qsTr("Paired") : "") + (modelData.battery >= 0 ? qsTr(", %1% battery").arg(modelData.battery) : "")
            PushButton { visible: row.modelData.paired; text: qsTr("Forget"); onClicked: Bluetooth.remove(row.modelData.path) }
            PushButton { enabled: !row.busy; text: row.there ? qsTr("Disconnect") : row.modelData.paired ? qsTr("Connect") : qsTr("Pair"); onClicked: row.there ? Bluetooth.disconnect(row.modelData.path) : Bluetooth.connectTo(row.modelData.path) }
        }
    }
}
