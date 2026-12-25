// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Column {
    id: root
    property var chosen: null
    spacing: 8
    Searching { id: searching; onOnChanged: if (on) Wifi.scan(); Component.onCompleted: if (on) Wifi.scan() }
    Timer { interval: 15000; running: searching.on && Wifi.powered && !root.chosen; repeat: true; onTriggered: Wifi.scan() }
    Row2 {
        title: qsTr("Wi-Fi")
        detail: !Wifi.available ? qsTr("No Wi-Fi hardware was found.") : Wifi.error || (Wifi.state === "connecting" ? qsTr("Connecting...") : Wifi.network ? qsTr("Connected to %1").arg(Wifi.network) : "")
        Toggle { visible: Wifi.available; checked: Wifi.powered; onToggled: on => Wifi.powered = on }
    }
    Column {
        visible: root.chosen !== null
        width: parent.width; spacing: 8
        Label { text: root.chosen ? qsTr("Password for %1").arg(root.chosen.name) : ""; width: parent.width; topPadding: 8 }
        Field { id: password; width: parent.width; secret: true; placeholder: qsTr("Password"); onAccepted: if (join.enabled) join.clicked() }
        Row {
            spacing: 8
            PushButton {
                id: join
                text: qsTr("Connect"); primary: true; enabled: password.text.length >= 8 && password.text.length <= 63
                onClicked: { Wifi.connectTo(root.chosen.path, password.text); password.text = ""; root.chosen = null; }
            }
            PushButton { text: qsTr("Cancel"); onClicked: { password.text = ""; root.chosen = null; } }
        }
    }
    Repeater {
        model: Wifi.networks
        Row2 {
            id: row
            required property var modelData
            title: modelData.name; glyph: "wifi-" + modelData.bars
            titleColor: modelData.connected ? Theme.accent : Theme.text
            detail: modelData.connected ? qsTr("Connected") : modelData.enterprise ? qsTr("Company sign-in isn't supported yet") : modelData.known ? qsTr("Saved") : ""
            pressable: !modelData.connected && !modelData.enterprise
            onClicked: {
                if (modelData.secure && !modelData.known) { root.chosen = modelData; password.input.forceActiveFocus(); }
                else Wifi.connectTo(modelData.path);
            }
            Glyph { visible: row.modelData.secure; name: "lock"; size: 18; color: Theme.muted; anchors.verticalCenter: parent.verticalCenter }
            PushButton { visible: row.modelData.known; text: qsTr("Forget"); onClicked: Wifi.forget(row.modelData.path) }
        }
    }
    Label { visible: Wifi.powered && !Wifi.networks.length; text: Wifi.scanning ? qsTr("Looking for networks...") : qsTr("No networks found."); color: Theme.muted; padding: 12 }
}
