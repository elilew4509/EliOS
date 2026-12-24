// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Column {
    id: root
    spacing: 8
    readonly property var zones: Config.timeZones()
    readonly property var found: {
        const t = search.text.trim().toLowerCase().replace(/ /g, "_");
        return t ? zones.filter(z => z.toLowerCase().includes(t)).slice(0, 12) : [];
    }
    Row2 { title: qsTr("24-hour clock"); Toggle { checked: Config.clock24h; onToggled: on => Config.clock24h = on } }
    Row2 {
        title: qsTr("Time zone")
        readonly property string where: { Config.timeZone; return Config.currentZone(); }
        detail: where ? where.replace(/_/g, " ") : qsTr("Not set: the clock shows UTC. Search for a large city near you.")
        PushButton { visible: Config.timeZone !== ""; text: qsTr("Clear"); onClicked: Config.timeZone = "" }
    }
    Field { id: search; width: parent.width; color: Theme.surface; placeholder: qsTr("Search, for example Berlin or New York") }
    Repeater {
        model: root.found
        Row2 {
            required property string modelData
            title: modelData.split("/").pop().replace(/_/g, " "); detail: modelData.split("/").slice(0, -1).join(", ").replace(/_/g, " "); pressable: true
            onClicked: { const zone = modelData; search.input.focus = false; Config.timeZone = zone; search.text = ""; }
        }
    }
    Label { visible: search.text !== "" && !root.found.length; x: 18; text: qsTr("No time zone is called that."); color: Theme.muted }
    Label { x: 18; width: parent.width - 36; wrapMode: Text.Wrap; color: Theme.muted; font.pixelSize: Theme.small; text: qsTr("The time itself comes from the internet. Open apps other than EliOS's own notice a new time zone when they start again.") }
}
