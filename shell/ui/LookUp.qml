// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.System
// What a word in a text means, on top of the app one is in.
Dialog {
    id: root
    property alias cards: meanings.cards
    property string told: ""
    property bool good: true
    // The first of these that is known: "carbon dioxide" before "carbon".
    function ask(words) {
        const known = words.map(w => Meanings.look(w)).find(e => e.word !== undefined);
        meanings.entry = known || {}; told = known ? "" : qsTr("\"%1\" isn't in this dictionary.").arg(words[words.length - 1]); good = false;
        page.contentY = 0;
        open();
    }
    title: qsTr("Dictionary")
    Flickable {
        id: page
        visible: meanings.entry.word !== undefined
        width: parent.width; height: Math.min(meanings.height, root.height * 0.55); contentHeight: meanings.height; clip: true; boundsBehavior: Flickable.StopAtBounds
        WordMeanings { id: meanings; width: page.width; onWanted: word => root.ask([word]); onTold: (text, good) => { root.told = text; root.good = good; } }
    }
    Label { visible: text; width: parent.width; wrapMode: Text.Wrap; text: root.told; color: root.good ? Theme.accent : Theme.text }
    PushButton { width: parent.width; primary: true; text: qsTr("Done"); onClicked: { root.close(); root.dismissed(); } }
}
