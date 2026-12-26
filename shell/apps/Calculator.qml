// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
import "calc.mjs" as Calc
AppWindow {
    id: root
    title: qsTr("Calculator")
    property string expression: ""
    property string answer: ""
    property bool done: false
    property bool degrees: true
    readonly property bool wide: width >= 700 // room for both blocks of keys; else a button changes between them
    property bool more: false
    readonly property var functions: ["sin(", "cos(", "tan(", "sin⁻¹(", "cos⁻¹(", "tan⁻¹(", "√", "^", "²", "ln(", "log(", "!", "π", "e", "unit"]
    readonly property var letters: ({ "*": "×", "/": "÷", "-": "−", ",": ".", "s": "sin(", "c": "cos(", "t": "tan(", "l": "ln(", "r": "√", "p": "π" })
    actions: PushButton { visible: !root.wide; text: root.more ? "123" : "f(x)"; onClicked: root.more = !root.more }
    function press(k) {
        if (k === "C") { expression = ""; answer = ""; done = false; return; }
        if (k === "unit") degrees = !degrees;
        else if (k === "⌫") { expression = done ? "" : Calc.shorten(expression); done = false; }
        else if (k === "=") {
            const v = Calc.evaluate(expression, degrees);
            if (v !== null) {
                if (!done) tape.insert(0, { sum: expression, value: Calc.format(v) });
                answer = ""; expression = Calc.format(v); done = true;
            } else if (expression) answer = qsTr("That doesn't work out");
            return;
        } else { expression = Calc.append(expression, k, done); done = false; }
        if (done) return;
        const v = Calc.evaluate(expression, degrees);
        answer = v !== null && !/^−?[\d.]*$/.test(expression) ? Calc.format(v) : "";
    }
    onKey: event => {
        const k = event.key === Qt.Key_Return || event.key === Qt.Key_Enter ? "=" : event.key === Qt.Key_Backspace ? "⌫" : event.key === Qt.Key_Delete ? "C" : letters[event.text] || event.text;
        if (!k || !(functions.includes(k) || "0123456789.+−×÷%()=⌫C".includes(k))) return false;
        press(k);
        return true;
    }
    Asked { onCame: what => { root.expression = what; root.done = false; root.press("="); } } // from the search
    ListModel { id: tape }
    component Key: PushButton {
        required property string modelData
        readonly property string name: modelData.replace(/(.)\($/, "$1")
        textSize: 26; glyph: modelData === "⌫" ? "back" : ""
        text: glyph ? "" : modelData === "unit" ? root.degrees ? "deg" : "rad" : modelData === "^" ? "xʸ" : modelData === "²" ? "x²" : modelData === "!" ? "x!" : name
        onClicked: root.press(modelData)
    }
    Item {
        anchors.fill: parent
        // What was calculated before: a tap takes the result.
        ListView {
            id: past
            x: 20; width: parent.width - 40; height: line.y; clip: true
            highlightFollowsCurrentItem: false; verticalLayoutDirection: ListView.BottomToTop
            model: tape
            delegate: Label {
                id: before
                required property string sum
                required property string value
                width: ListView.view.width; height: 40; horizontalAlignment: Text.AlignRight; elide: Text.ElideLeft; color: Theme.muted
                text: sum + " = " + value
                TapHandler { onTapped: { root.expression = root.done || !root.expression ? before.value : Calc.append(root.expression, before.value, false); root.done = false; root.press(""); } }
            }
        }
        Label { id: line; x: 20; anchors { bottom: result.top } width: parent.width - 40; height: 76; horizontalAlignment: Text.AlignRight; elide: Text.ElideLeft; text: root.expression || "0"; size: 52 }
        Label { id: result; x: 20; anchors { bottom: keys.top; bottomMargin: 10 } width: parent.width - 40; height: 34; horizontalAlignment: Text.AlignRight; text: root.answer; color: Theme.muted; size: 24 }
        Row {
            id: keys
            readonly property real cell: (width - 60) / 7
            readonly property real row: (height - 40) / 5
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 20 }
            height: Math.min(parent.height - 200, root.wide ? 470 : 640); spacing: 10
            Grid {
                visible: root.wide || root.more
                columns: 3; spacing: 10
                Repeater { model: root.functions; Key { width: root.wide ? keys.cell : (keys.width - 20) / 3; height: keys.row; textSize: 22 } }
            }
            Grid {
                visible: root.wide || !root.more
                columns: 4; spacing: 10
                Repeater {
                    model: ["C", "(", ")", "÷", "7", "8", "9", "×", "4", "5", "6", "−", "1", "2", "3", "+", "0", ".", "⌫", "="]
                    Key { width: root.wide ? keys.cell : (keys.width - 30) / 4; height: keys.row; primary: modelData === "=" }
                }
            }
        }
    }
}
