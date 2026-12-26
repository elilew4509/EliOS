// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
AppWindow {
    id: root
    title: qsTr("Get Apps")
    // Each was opened in EliOS on 2026-12-26 without logging in. Not here: Discord turns the browser away, and Spotify's songs need copy protection.
    readonly property var known: [["Google Docs", "docs.google.com/document/"], ["Google Classroom", "classroom.google.com/"], ["Google Drive", "drive.google.com/"], ["Gmail", "mail.google.com/"],
        ["Google Translate", "translate.google.com/"], ["Google Maps", "www.google.com/maps"], ["Microsoft 365", "www.office.com/"], ["Outlook", "outlook.office.com/"], ["Wikipedia", "www.wikipedia.org/"],
        ["Khan Academy", "www.khanacademy.org/"], ["Quizlet", "quizlet.com/"], ["Kahoot!", "kahoot.it/"], ["Desmos", "www.desmos.com/calculator"], ["GeoGebra", "www.geogebra.org/calculator"],
        ["Wolfram|Alpha", "www.wolframalpha.com/"], ["Duolingo", "www.duolingo.com/"], ["IXL", "www.ixl.com/"], ["Chess.com", "www.chess.com/"], ["GitHub", "github.com/"], ["Reddit", "www.reddit.com/"], ["WhatsApp", "web.whatsapp.com/"]]
    function appOf(site) { return Applications.list.find(a => a.site && a.exec.includes('"https://' + site[1] + '"')); }
    // Always in sight, wherever the list is.
    Label { id: failed; anchors { left: parent.left; right: parent.right; top: parent.top; leftMargin: 16; rightMargin: 16 } wrapMode: Text.Wrap; color: Theme.danger; text: Catalogue.error }
    // No ListView: that one jumps when the catalogue is read again, and these are few.
    Flickable {
        anchors { fill: parent; topMargin: failed.text ? failed.height + 10 : 0; leftMargin: 16; rightMargin: 16 }
        clip: true; boundsBehavior: Flickable.StopAtBounds
        contentHeight: list.height
        Column {
            id: list
            width: parent.width; topPadding: 8; bottomPadding: 18; spacing: 8
            Label { bottomPadding: 6; width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; size: Theme.small; text: qsTr("From Alpine Linux. Every app runs in a sandbox: it can't see your files or other apps unless you allow it in Settings.") }
            Repeater {
                model: Catalogue.list
                Row2 {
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
            // Many apps of other tablets are websites as well. One of those can have its icon here too.
            Label { topPadding: 14; width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; size: Theme.small; text: qsTr("Websites as apps, each with its own icon, window and login. YouTube and Canvas are there already.") }
            Repeater {
                model: Applications.list.filter(a => a.site && !root.known.some(k => { const app = root.appOf(k); return app && app.id === a.id; }))
                Row2 {
                    required property var modelData
                    title: modelData.name; detail: (/--app "https:\/\/([^\/?#"]+)/.exec(modelData.exec) || ["", ""])[1]
                    PushButton { text: qsTr("Remove"); onClicked: Applications.removeSite(modelData.id) }
                }
            }
            PushButton { glyph: "plus"; text: qsTr("Add a website"); onClicked: { name.text = address.text = ""; wrong.text = ""; adding.open(); address.input.forceActiveFocus(); } }
            Label { width: parent.width; topPadding: 10; wrapMode: Text.Wrap; color: Theme.muted; size: Theme.small; text: qsTr("One tap puts these on the home screen, another takes them away.") }
            Flow {
                width: parent.width; spacing: 8
                Repeater {
                    model: root.known
                    PushButton { // on or off, always in its place
                        required property var modelData
                        readonly property var app: root.appOf(modelData)
                        glyph: app ? "home" : "plus"; primary: app !== undefined; text: modelData[0]
                        onClicked: if (app) Applications.removeSite(app.id); else Applications.addSite(modelData[0], "https://" + modelData[1])
                    }
                }
            }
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
