// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Column {
    id: root
    property string step: ""     // "", old, new, again
    property bool removing: false
    property string old: ""
    property string fresh: ""
    readonly property var titles: ({ old: qsTr("Present PIN"), new: qsTr("New PIN, 4 to 12 digits"), again: qsTr("The new PIN once more") })
    spacing: 8
    function begin(remove) {
        removing = remove; old = ""; fresh = ""; pad.digits = "";
        go(Pin.isSet ? "old" : "new");
    }
    function go(next, message) { step = next; pad.message = message || titles[next] || ""; if (next) pad.forceActiveFocus(); }
    function end() { step = ""; old = ""; fresh = ""; }
    Connections {
        target: Pin
        function onFinished(answer) {
            pad.busy = false;
            if (answer === "ok") {
                note.text = root.removing ? qsTr("The PIN is removed.") : qsTr("The PIN is set.");
                root.end();
            } else if (answer.startsWith("wait ")) {
                note.text = qsTr("Too many wrong tries. Try again in %1 seconds.").arg(answer.slice(5));
                root.end();
            } else if (answer === "wrong") {
                root.go("old", qsTr("That is not the present PIN."));
            } else {
                note.text = qsTr("The PIN could not be changed.");
                root.end();
            }
        }
    }
    Row2 {
        visible: !root.step
        title: qsTr("PIN"); glyph: "lock"
        detail: Pin.isSet ? qsTr("Asked for after a start and whenever the screen was off.") : qsTr("Without a PIN, anyone who holds this iPad can use it.")
        PushButton { visible: Pin.isSet; text: qsTr("Remove"); onClicked: { note.text = ""; root.begin(true); } }
        PushButton { text: Pin.isSet ? qsTr("Change") : qsTr("Set a PIN"); primary: !Pin.isSet; onClicked: { note.text = ""; root.begin(false); } }
    }
    Row2 {
        visible: !root.step && !Pin.isSet
        title: qsTr("Lock screen without a PIN"); detail: qsTr("Appears when the screen was off. Swipe up to open it.")
        Toggle { checked: Config.lockWithoutPin; onToggled: on => Config.lockWithoutPin = on }
    }
    Row2 {
        visible: !root.step
        title: qsTr("Fish pond"); detail: qsTr("Fish swim behind the clock while the lock screen is lit. They shy away from fingers.")
        Toggle { checked: Config.lockPond; onToggled: on => Config.lockPond = on }
    }
    Label { id: note; visible: text && !root.step; width: parent.width; padding: 6; wrapMode: Text.Wrap }
    PinPad {
        id: pad
        visible: root.step !== ""
        anchors.horizontalCenter: parent.horizontalCenter
        onEntered: pin => {
            if (root.step === "old") {
                root.old = pin;
                if (!root.removing)
                    return root.go("new");
                busy = true;
                Pin.clear(pin);
            } else if (root.step === "new") {
                root.fresh = pin;
                root.go("again");
            } else if (pin !== root.fresh) {
                root.go("new", qsTr("The two were not the same. New PIN:"));
            } else {
                busy = true;
                Pin.set(root.old, pin);
            }
        }
    }
    PushButton { visible: root.step !== ""; anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("Cancel"); enabled: !pad.busy; onClicked: root.end() }
    Label {
        visible: !root.step
        width: parent.width; padding: 6; wrapMode: Text.Wrap; color: Theme.muted; size: Theme.small
        text: qsTr("The PIN keeps people out of the running system. The storage is not encrypted: someone with a computer, a cable and time can still read it. If you forget the PIN, only a computer that may sign in over USB can remove it.")
    }
}
