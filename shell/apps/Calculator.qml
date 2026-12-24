// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import "calc.mjs" as Calc
AppWindow {
    id: root
    title: qsTr("Calculator")
    property string expression: ""
    property string answer: ""
    property bool done: false
    function press(k) {
        if (k === "C") { expression = ""; answer = ""; done = false; return; }
        if (k === "⌫") { expression = done ? "" : expression.slice(0, -1); done = false; }
        else if (k === "=") {
            const v = Calc.evaluate(expression);
            if (v !== null) { answer = ""; expression = Calc.format(v); done = true; }
            else if (expression) answer = qsTr("That doesn't work out");
            return;
        } else {
            if (done && /[0-9.(]/.test(k)) expression = "";
            done = false;
            expression += k;
        }
        const v = Calc.evaluate(expression);
        answer = v !== null && /[-+×÷%(]/.test(expression.slice(1)) ? Calc.format(v) : "";
    }
    Item {
        anchors.fill: parent; focus: true
        Keys.onPressed: event => {
            const k = { "*": "×", "/": "÷", "\r": "=", "\b": "⌫", "-": "−" }[event.text] || event.text;
            if (k && "0123456789.+−×÷%()=⌫".includes(k)) { root.press(k); event.accepted = true; }
        }
        Column {
            anchors { fill: parent; margins: 20; topMargin: 0 }
            spacing: 12
            Label { id: line; width: parent.width; height: 76; horizontalAlignment: Text.AlignRight; elide: Text.ElideLeft; text: root.expression || "0"; font { pixelSize: 52; weight: Font.Light } }
            Label { id: result; width: parent.width; height: 34; horizontalAlignment: Text.AlignRight; text: root.answer; color: Theme.muted; font.pixelSize: 24 }
            Grid {
                id: keys
                width: parent.width; height: parent.height - line.height - result.height - 24
                columns: 4; spacing: 10
                Repeater {
                    model: ["C", "(", ")", "÷", "7", "8", "9", "×", "4", "5", "6", "−", "1", "2", "3", "+", "0", ".", "⌫", "="]
                    PushButton {
                        required property string modelData
                        width: (keys.width - 30) / 4; height: (keys.height - 40) / 5
                        primary: modelData === "="; textSize: 26
                        text: modelData === "⌫" ? "" : modelData; glyph: modelData === "⌫" ? "back" : ""
                        onClicked: root.press(modelData)
                    }
                }
            }
        }
    }
}
