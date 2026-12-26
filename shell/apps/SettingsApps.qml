// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Column {
    id: root
    property string open: ""
    spacing: 8
    // Videos runs in the sandbox like the added ones, but with fixed rules (Applications::launch): there is nothing to choose.
    function own(app) { return app.trusted || app.id === "video"; }
    function put(list, id, on) { return on ? list.concat([id]) : list.filter(x => x !== id); }
    Label { text: qsTr("%n installed", "", Applications.list.length); color: Theme.muted; leftPadding: 6 }
    Repeater {
        // Added ones first: those have the most to choose.
        model: Applications.list.filter(a => !own(a)).concat(Applications.list.filter(own))
        Column {
            id: entry
            required property var modelData
            readonly property string app: modelData.id
            width: root.width; spacing: 2
            Row2 {
                title: entry.modelData.name
                detail: root.own(entry.modelData) ? qsTr("Part of EliOS") : qsTr("In a sandbox. Tap for what it may use")
                pressable: true
                onClicked: root.open = root.open === entry.app ? "" : entry.app
                AppIcon { icon: entry.modelData.icon; name: entry.modelData.name; size: 40 }
            }
            Row2 {
                visible: root.open === entry.app && !root.own(entry.modelData)
                title: qsTr("Network"); detail: qsTr("From its next start")
                Toggle { checked: Config.offlineApps.indexOf(entry.app) < 0; onToggled: on => Config.offlineApps = root.put(Config.offlineApps, entry.app, !on) }
            }
            Row2 {
                visible: root.open === entry.app && !root.own(entry.modelData)
                title: qsTr("Your files"); detail: qsTr("Documents, Pictures and Downloads. From its next start")
                Toggle { checked: Config.fileApps.indexOf(entry.app) >= 0; onToggled: on => Config.fileApps = root.put(Config.fileApps, entry.app, on) }
            }
            Row2 {
                visible: root.open === entry.app
                title: qsTr("On the home screen"); detail: qsTr("The search finds it in any case")
                Toggle { checked: !Config.homeHidden.includes(entry.app); onToggled: on => Config.homeHidden = root.put(Config.homeHidden, entry.app, !on) }
            }
        }
    }
}
