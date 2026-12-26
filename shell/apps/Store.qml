// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
AppWindow {
    id: root
    title: qsTr("Get Apps")
    ListView {
        highlightFollowsCurrentItem: false
        id: list
        anchors { fill: parent; leftMargin: 16; rightMargin: 16 }
        clip: true; spacing: 8; boundsBehavior: Flickable.StopAtBounds
        model: Catalogue.list
        header: Column {
            width: list.width; bottomPadding: 10; spacing: 8
            Label { width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; size: Theme.small; text: qsTr("From Alpine Linux. Every app runs in a sandbox: it can't see your files or other apps unless you allow it in Settings.") }
            Label { width: parent.width; visible: text; wrapMode: Text.Wrap; color: Theme.danger; text: Catalogue.error }
        }
        // Many apps of other tablets are websites as well. One of those can have its icon here too.
        footer: Column {
            width: list.width; topPadding: 18; bottomPadding: 18; spacing: 8
            Label { width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; size: Theme.small; text: qsTr("Websites as apps, each with its own icon, window and login. YouTube and Canvas are there already.") }
            Repeater {
                model: Applications.list.filter(a => a.site)
                Row2 {
                    required property var modelData
                    title: modelData.name; detail: (/--app "https:\/\/([^\/?#"]+)/.exec(modelData.exec) || ["", ""])[1]
                    PushButton { text: qsTr("Remove"); onClicked: Applications.removeSite(modelData.id) }
                }
            }
            PushButton { glyph: "plus"; text: qsTr("Add a website"); onClicked: { name.text = address.text = ""; wrong.text = ""; adding.open(); address.input.forceActiveFocus(); } }
        }
        delegate: Row2 {
            id: row
            required property var modelData
            readonly property bool mine: Catalogue.busy === modelData.key
            readonly property var app: Applications.find(modelData.id)
            title: modelData.name; detail: modelData.summary
            implicitHeight: 76
            Label { visible: row.mine; height: Theme.touch; color: Theme.muted; text: Catalogue.progress > 0 ? Math.round(Catalogue.progress * 100) + "%" : qsTr("Starting...") }
            PushButton { visible: !row.mine && row.modelData.installed; text: qsTr("Remove"); enabled: !Catalogue.busy; onClicked: Catalogue.remove(row.modelData.key) }
            PushButton { visible: !row.mine && !row.modelData.installed; text: qsTr("Install"); primary: true; enabled: !Catalogue.busy; onClicked: Catalogue.install(row.modelData.key) }
        }
    }
    Dialog {
        id: adding
        title: qsTr("A website as an app")
        function add() {
            const typed = address.text.trim(), site = typed.replace(/^https?:\/\/(www\.)?/, "").split("/")[0];
            if (Applications.addSite(name.text.trim() || site, typed.replace(/^http:/, "https:"))) { close(); Qt.inputMethod.hide(); }
            else wrong.text = qsTr("This is no address. It looks like docs.example.com");
        }
        Field { id: address; width: parent.width; placeholder: qsTr("Address"); input.inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText; onAccepted: name.input.forceActiveFocus() }
        Field { id: name; width: parent.width; placeholder: qsTr("Name"); onAccepted: adding.add() }
        Label { id: wrong; width: parent.width; visible: text; wrapMode: Text.Wrap; color: Theme.danger }
        PushButton { text: qsTr("Add"); primary: true; onClicked: adding.add() }
    }
}
