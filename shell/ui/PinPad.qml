// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// Digits for a PIN: large keys, dots instead of the digits, also usable from a keyboard.
Column {
    id: root
    property string message
    property bool busy: false
    property string acceptText: qsTr("OK")
    property string digits: ""
    readonly property int least: 4
    readonly property int most: 12
    signal entered(string pin)
    function press(key) {
        if (busy)
            return;
        if (key === "ok") {
            if (digits.length >= least) {
                const pin = digits;
                digits = "";
                entered(pin);
            }
        } else if (key === "delete") {
            digits = digits.slice(0, -1);
        } else if (digits.length < most) {
            digits += key;
        }
    }
    spacing: 14
    width: 3 * 84 + 2 * 14
    focus: true
    Keys.onPressed: event => {
        const digit = event.key >= Qt.Key_0 && event.key <= Qt.Key_9;
        const key = digit ? String(event.key - Qt.Key_0) : event.key === Qt.Key_Backspace ? "delete"
            : event.key === Qt.Key_Return || event.key === Qt.Key_Enter ? "ok" : "";
        event.accepted = key !== "";
        if (key)
            press(key);
    }
    Label { width: parent.width; height: 40; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; maximumLineCount: 2; text: root.message; font.pixelSize: Theme.small + 1 }
    Row {
        anchors.horizontalCenter: parent.horizontalCenter
        height: 14; spacing: 10
        Repeater {
            model: Math.max(root.least, root.digits.length)
            Rectangle {
                required property int index
                width: 14; height: 14; radius: 7
                color: index < root.digits.length ? Theme.accent : Theme.pressed
            }
        }
    }
    Grid {
        columns: 3; spacing: 14
        Repeater {
            model: ["1", "2", "3", "4", "5", "6", "7", "8", "9", "delete", "0", "ok"]
            PushButton {
                required property string modelData
                width: 84; height: 64; textSize: 24
                enabled: modelData !== "ok" || root.digits.length >= root.least
                primary: modelData === "ok"
                glyph: modelData === "delete" ? "backspace" : ""
                text: modelData === "delete" ? "" : modelData === "ok" ? root.acceptText : modelData
                onClicked: root.press(modelData)
            }
        }
    }
}
