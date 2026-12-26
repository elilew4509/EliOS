// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Column {
    spacing: 8
    component Heading: Label { topPadding: 14; bottomPadding: 4; font.weight: Font.Bold; color: Theme.accent }
    Heading { topPadding: 2; text: qsTr("On the screen") }
    Row2 { title: qsTr("On-screen keyboard"); detail: qsTr("Opens by itself when you tap a text field."); Toggle { checked: Config.showKeyboard; onToggled: on => Config.showKeyboard = on } }
    Choice {
        title: qsTr("Layout"); detail: qsTr("Hold a key for its other letters, and the top row for digits.")
        options: [["qwerty", "QWERTY"], ["qwertz", "QWERTZ"], ["azerty", "AZERTY"]]; value: Config.keyboardLayout; onChosen: v => Config.keyboardLayout = v
    }
    Choice {
        title: qsTr("Word suggestions"); detail: qsTr("From a list on this iPad. Nothing you type is sent anywhere.")
        options: [["", qsTr("Off")], ["en", "English"], ["de", "Deutsch"], ["fr", "Français"], ["es", "Español"], ["it", "Italiano"], ["pt", "Português"], ["nl", "Nederlands"], ["sv", "Svenska"], ["da", "Dansk"], ["nb", "Norsk"]]
        value: Config.suggestions; onChosen: v => Config.suggestions = v
    }
    Row2 {
        title: qsTr("Learn my words"); detail: qsTr("Suggests words of yours that are not in the list, once you have used them twice. Never from passwords.")
        PushButton { visible: Words.learned > 0; text: qsTr("Forget %1").arg(Words.learned); onClicked: Words.forget() }
        Toggle { anchors.verticalCenter: parent.verticalCenter; checked: Config.learnWords; onToggled: on => Config.learnWords = on }
    }
    Row2 { title: qsTr("Mark misspelled words"); detail: qsTr("In Notes, for English. Hold a marked word for others."); Toggle { checked: Config.spelling; onToggled: on => Config.spelling = on } }
    Row2 { title: qsTr("Capital at the start of a sentence"); Toggle { checked: Config.capitals; onToggled: on => Config.capitals = on } }

    Heading { text: qsTr("Bluetooth and other real keyboards") }
    Row2 {
        readonly property var found: Bluetooth.devices.filter(d => d.connected && d.kind === "input-keyboard")
        glyph: "keyboard"
        title: found.length ? found[0].name : qsTr("No Bluetooth keyboard is connected")
        detail: found.length ? (found[0].battery >= 0 ? qsTr("Connected, %1% battery").arg(found[0].battery) : qsTr("Connected")) : qsTr("Switch it to pairing mode, then open Bluetooth on the left and tap Pair. After that it connects by itself.")
    }
    Choice {
        title: qsTr("Layout"); detail: qsTr("What is printed on the keys.")
        options: [["us -", "US"], ["gb -", "UK"], ["us intl", "US intl."], ["de -", "Deutsch"], ["fr -", "Français"], ["ch -", "Schweiz"], ["es -", "Español"], ["it -", "Italiano"], ["pt -", "Português"], ["br -", "Brasil"],
            ["se -", "Svenska"], ["dk -", "Dansk"], ["no -", "Norsk"], ["fi -", "Suomi"], ["pl -", "Polski"], ["us dvorak", "Dvorak"], ["us colemak", "Colemak"]]
        value: Config.hardwareLayout; onChosen: v => Config.hardwareLayout = v
    }
    Choice {
        title: qsTr("Caps Lock key"); detail: qsTr("Keyboards made for iPads have no Esc key.")
        options: [["", "Caps Lock"], ["caps:escape", "Esc"], ["ctrl:nocaps", "Ctrl"]]; value: Config.capsLock; onChosen: v => Config.capsLock = v
    }
    Row2 { title: qsTr("Keep the on-screen keyboard"); detail: qsTr("Also while a real one is connected."); Toggle { checked: Config.keyboardAlways; onToggled: on => Config.keyboardAlways = on } }
    Rectangle {
        width: parent.width; height: list.height + 58; color: Theme.surface
        Label { x: 18; y: 14; text: qsTr("Shortcuts") }
        Column {
            id: list
            x: 18; y: 44; width: parent.width - 36; spacing: 4
            Repeater {
                model: [[qsTr("Cmd"), qsTr("Home screen; type there to find an app")], ["Cmd Tab", qsTr("Switch apps; again for the one before")], ["Cmd Space", qsTr("Search apps")], ["Cmd W", qsTr("Close the app")],
                    ["Cmd [  Esc", qsTr("Back")], ["Cmd ,", qsTr("Settings")], ["Ctrl Cmd Q", qsTr("Screen off, and locked if there is a PIN")], ["Cmd C  V  X  Z  A  S", qsTr("Copy, paste, cut, undo, select all, save")],
                    [qsTr("Cmd arrows"), qsTr("Start or end of the line or the text")], ["Tab", qsTr("Next button; Space presses it")]]
                Row {
                    required property var modelData
                    height: 26
                    Label { width: 220; height: parent.height; text: parent.modelData[0]; color: Theme.accent }
                    Label { height: parent.height; text: parent.modelData[1]; color: Theme.muted; size: Theme.small }
                }
            }
            Label { width: parent.width; topPadding: 6; wrapMode: Text.Wrap; color: Theme.muted; size: Theme.small; text: qsTr("Cmd is the Windows key on other keyboards. Alt Tab and Alt F4 work too.") }
        }
    }
}
