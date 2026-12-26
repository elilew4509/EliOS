// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import "cards.mjs" as Pile
// Practice with the cards of a note: think, turn the card, say whether you knew it.
Rectangle {
    id: root
    property var all: []     // the note's
    property var cards: all  // those of this round
    property var round: Pile.begin(cards.length)
    property bool turned: false  // the answer shows
    property bool backwards: false // the meaning is asked for, and the word is the answer
    readonly property var card: cards[round.pile[0]] || null
    readonly property int laid: round.count - round.pile.length
    signal done()
    color: Theme.surface
    function again(which) { cards = which; round = Pile.begin(which.length); turned = false; }
    function answer(knew) { if (!card) return; round = Pile.answer(round, knew); turned = false; }
    function key(event) { // Space turns it; then 1 or left: not yet; 2, right, Space or Return: I knew it
        const k = event.key, on = [Qt.Key_Space, Qt.Key_Return, Qt.Key_Enter].includes(k);
        if (!card) { if (on) done(); return on; }
        if (!turned) { if (on) turned = true; return on; }
        if (on || k === Qt.Key_Right || k === Qt.Key_2) answer(true); else if (k === Qt.Key_Left || k === Qt.Key_1) answer(false); else return false;
        return true;
    }
    MouseArea { anchors.fill: parent } // the note lies below
    // How far it is.
    Row {
        id: far
        x: 24; y: 18; width: parent.width - 48; height: Theme.touch; spacing: 12
        Label { height: parent.height; width: parent.width - way.width - 12; text: qsTr("%1 of %2 known").arg(root.laid).arg(root.round.count); color: Theme.muted }
        PushButton { id: way; glyph: "repeat"; text: root.backwards ? qsTr("Meaning first") : qsTr("Word first"); onClicked: { root.backwards = !root.backwards; root.turned = false; } }
    }
    Rectangle {
        id: face
        visible: root.card !== null
        anchors { top: far.bottom; bottom: keys.top; left: parent.left; right: parent.right; margins: 24 }
        color: Theme.background; border { width: 1; color: Theme.line }
        Flickable {
            anchors { fill: parent; margins: 24 }
            contentHeight: Math.max(height, texts.height); clip: true; boundsBehavior: Flickable.StopAtBounds
            Column {
                id: texts
                width: parent.width; spacing: 24
                y: Math.max(0, (parent.height - height) / 2)
                Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; size: 28; font.weight: Font.Bold; text: !root.card ? "" : root.backwards ? root.card.back : root.card.front }
                Rectangle { visible: root.turned; anchors.horizontalCenter: parent.horizontalCenter; width: 80; height: 1; color: Theme.line }
                Label { visible: root.turned; width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; size: 28; text: !root.card ? "" : root.backwards ? root.card.front : root.card.back }
            }
            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.turned = !root.turned }
        }
    }
    Column {
        visible: root.card === null
        anchors.centerIn: parent; width: Math.min(420, parent.width - 48); spacing: 14
        Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; size: 28; font.weight: Font.Bold; text: root.round.missed.length ? qsTr("Done") : qsTr("All known") }
        Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; color: Theme.muted; text: qsTr("%1 of %2 at the first try").arg(root.round.count - root.round.missed.length).arg(root.round.count) }
        PushButton { visible: root.round.missed.length > 0 && root.round.missed.length < root.all.length; width: parent.width; primary: true; text: qsTr("Only the missed (%1)").arg(root.round.missed.length); onClicked: root.again(root.round.missed.map(i => root.cards[i])) }
        PushButton { width: parent.width; text: qsTr("All again"); onClicked: root.again(root.all) }
        PushButton { width: parent.width; text: qsTr("Back to the note"); onClicked: root.done() }
    }
    Row {
        id: keys
        visible: root.card !== null
        anchors { bottom: parent.bottom; left: parent.left; right: parent.right; margins: 24 }
        height: 60; spacing: 12
        PushButton { visible: !root.turned; width: parent.width; height: parent.height; primary: true; text: qsTr("Turn the card"); onClicked: root.turned = true }
        PushButton { visible: root.turned; width: (parent.width - 12) / 2; height: parent.height; text: qsTr("Not yet"); onClicked: root.answer(false) }
        PushButton { visible: root.turned; width: (parent.width - 12) / 2; height: parent.height; primary: true; text: qsTr("I knew it"); onClicked: root.answer(true) }
    }
}
