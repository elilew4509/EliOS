// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
AppWindow {
    id: root
    readonly property bool wide: width >= 700
    property var entry: ({})  // what is shown (Meanings.look)
    property var past: []     // the words before it
    property string told: ""
    property int kept: -1     // the meaning that was just made a card
    readonly property bool open: entry.word !== undefined
    readonly property var words: field.text.trim() ? Meanings.begin(field.text) : []
    title: qsTr("Dictionary")
    canGoBack: past.length > 0 || (!wide && open)
    onBack: () => {
        if (past.length) { const p = past.slice(), w = p.pop(); past = p; put(Meanings.look(w)); return true; }
        if (wide || !open) return false;
        entry = {}; return true;
    }
    scrolls: open ? page : list
    function put(found) { entry = found; told = ""; kept = -1; page.contentY = 0; }
    // From a word in the text one can go back; from one that was typed, too.
    function show(word) {
        const found = Meanings.look(word);
        if (found.word === undefined) { told = qsTr("\"%1\" isn't in this dictionary.").arg(word); return; }
        if (open && entry.word !== found.word) past = past.concat([entry.word]).slice(-50);
        put(found);
    }
    Asked { onCame: what => { field.text = what; root.show(what); } } // from the search
    Component.onCompleted: if (Arguments[0]) { field.text = Arguments[0]; show(Arguments[0]); }
    Shortcut { sequences: [StandardKey.Find]; onActivated: { if (!root.wide) root.entry = {}; field.input.forceActiveFocus(); field.input.selectAll(); } }

    Item {
        id: side
        visible: root.wide || !root.open
        width: root.wide ? 330 : parent.width; height: parent.height
        Field {
            id: field
            x: 14; width: parent.width - 28; color: Theme.surface; placeholder: qsTr("English word"); input.inputMethodHints: Qt.ImhNoAutoUppercase
            onAccepted: { if (text.trim()) root.show(text.trim()); if (!root.told) input.focus = false; }
        }
        ListView {
            id: list
            highlightFollowsCurrentItem: false
            anchors { fill: parent; topMargin: 60; leftMargin: 14; rightMargin: 14 }
            clip: true; spacing: 2; model: root.words
            delegate: Row2 {
                required property string modelData
                width: ListView.view.width; implicitHeight: 48; title: modelData; pressable: true; chosen: root.entry.word === modelData
                onClicked: { field.input.focus = false; root.show(modelData); }
            }
        }
    }
    Rectangle {
        visible: root.wide || root.open
        x: root.wide ? 330 : 0; width: parent.width - x; height: parent.height; color: Theme.surface
        Flickable {
            id: page
            visible: root.open
            anchors { fill: parent; leftMargin: 28; rightMargin: 28 }
            contentHeight: texts.height + 40; clip: true; boundsBehavior: Flickable.StopAtBounds
            Column {
                id: texts
                y: 18; width: parent.width; spacing: 14
                Label { width: parent.width; wrapMode: Text.Wrap; size: 28; font.weight: Font.Bold; text: root.entry.word || "" }
                Repeater {
                    model: root.entry.meanings || []
                    Column {
                        id: one
                        required property var modelData
                        required property int index
                        readonly property bool begins: index === 0 || root.entry.meanings[index - 1].kind !== modelData.kind
                        width: texts.width; spacing: 6
                        Label { visible: one.begins; topPadding: one.index ? 8 : 0; text: one.modelData.kind; color: Theme.accent; font.weight: Font.Bold }
                        Item {
                            width: parent.width; height: Math.max(what.height, card.height)
                            Column {
                                id: what
                                width: parent.width - card.width - 14; spacing: 4
                                Label { width: parent.width; wrapMode: Text.Wrap; text: one.modelData.text }
                                Label { visible: one.modelData.example; width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; text: "\"" + one.modelData.example + "\"" }
                                Flow {
                                    visible: one.modelData.same.length > 0; width: parent.width; spacing: 14
                                    Repeater {
                                        model: one.modelData.same
                                        Label {
                                            required property string modelData
                                            text: modelData; color: link.pressed ? Theme.text : Theme.accent; font.underline: true; height: 34
                                            TapHandler { id: link; margin: 6; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.show(parent.modelData) }
                                            Accessible.role: Accessible.Link
                                            Accessible.name: modelData
                                        }
                                    }
                                }
                            }
                            PushButton {
                                id: card
                                anchors.right: parent.right; glyph: root.kept === one.index ? "check-list" : "cards"
                                onClicked: { const error = Meanings.keep(root.entry.word, one.modelData.text); root.kept = error ? -1 : one.index; root.told = error || qsTr("In the note Words, as a study card."); }
                                Accessible.name: qsTr("Keep as a study card")
                            }
                        }
                    }
                }
                Label { topPadding: 10; width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; size: Theme.small; text: "WordNet 3.1, © 2011 Princeton University" }
            }
        }
        Empty { visible: !root.open; glyph: "book"; title: qsTr("What does it mean?"); detail: qsTr("150,000 English words, without the internet.") }
    }
    Rectangle {
        visible: root.told; anchors { bottom: parent.bottom; left: parent.left; right: parent.right } height: 44; color: Theme.background
        Rectangle { width: parent.width; height: 1; color: Theme.line }
        Label { x: 22; width: parent.width - 44; height: parent.height; elide: Text.ElideRight; text: root.told; color: root.kept < 0 ? Theme.danger : Theme.accent }
    }
}
