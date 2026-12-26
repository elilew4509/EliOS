// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.System
// What a word means: for Dictionary, and for LookUp in the other apps. A tap on a word that means the same asks for that one.
Column {
    id: root
    property var entry: ({})  // Meanings.look
    property bool cards: true // not where the notes can't be reached
    property int kept: -1     // the meaning that was just made a card
    signal wanted(string word)
    signal told(string text, bool good)
    onEntryChanged: kept = -1
    spacing: 14
    Label { width: parent.width; wrapMode: Text.Wrap; size: 28; font.weight: Font.Bold; text: root.entry.word || "" }
    Repeater {
        model: root.entry.meanings || []
        Column {
            id: one
            required property var modelData
            required property int index
            readonly property bool begins: index === 0 || root.entry.meanings[index - 1].kind !== modelData.kind
            width: root.width; spacing: 6
            Label { visible: one.begins; topPadding: one.index ? 8 : 0; text: one.modelData.kind; color: Theme.accent; font.weight: Font.Bold }
            Item {
                width: parent.width; height: Math.max(what.height, root.cards ? card.height : 0)
                Column {
                    id: what
                    width: parent.width - (root.cards ? card.width + 14 : 0); spacing: 4
                    Label { width: parent.width; wrapMode: Text.Wrap; text: one.modelData.text }
                    Label { visible: one.modelData.example; width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; text: "\"" + one.modelData.example + "\"" }
                    Flow {
                        visible: one.modelData.same.length > 0; width: parent.width; spacing: 14
                        Repeater {
                            model: one.modelData.same
                            Label {
                                required property string modelData
                                text: modelData; color: link.pressed ? Theme.text : Theme.accent; font.underline: true; height: 34
                                TapHandler { id: link; margin: 6; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.wanted(parent.modelData) }
                                Accessible.role: Accessible.Link
                                Accessible.name: modelData
                            }
                        }
                    }
                }
                PushButton {
                    id: card
                    visible: root.cards; anchors.right: parent.right; glyph: root.kept === one.index ? "check-list" : "cards"
                    onClicked: { const error = Meanings.keep(root.entry.word, one.modelData.text); root.kept = error ? -1 : one.index; root.told(error || qsTr("In the note Words, as a study card."), !error); }
                    Accessible.name: qsTr("Keep as a study card")
                }
            }
        }
    }
    Label { topPadding: 10; width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; size: Theme.small; text: "WordNet 3.1, © 2011 Princeton University" }
}
