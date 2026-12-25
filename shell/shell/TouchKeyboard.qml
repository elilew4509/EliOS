// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import org.kde.layershell as LayerShell
import EliOS.Ui
import EliOS.System
// The on-screen keyboard. One touch area for all keys, so that there are no dead gaps between them, and so that
// fast typing works: a second finger that lands before the first has left finishes the first one's key.
Window {
    id: root
    property bool terminal: false
    property int page: 0            // letters, digits, more signs
    property int shift: 0           // 1: for one letter, 2: until switched off
    property int modifiers: 0       // Ctrl and Alt, for the next key
    property real shiftTime: 0
    property var held: ({})         // key index by touch point
    property var choice: null       // { point, options, x, y, at }: other letters of a key that is held
    // Words that may be meant, above the keys. Only in fields that say what is in them, so never for passwords.
    property var field: ({ open: false })
    property string begun: ""       // the word before the cursor
    property var words: []
    property int picked: -1         // the word under the finger
    property int pickedBy
    property int sliding: -1        // the finger that moves the cursor
    property real slideX
    property bool spaced: false     // a word was put in, and a space after it
    property bool capital: false    // shift was set by us, for a new sentence
    readonly property bool secret: (field.hint & 0xC0) !== 0 || field.purpose === 8 || field.purpose === 9 // hidden or sensitive; password, PIN
    readonly property bool strip: Config.suggestions !== "" && field.hint !== undefined && !secret && !terminal
    readonly property int stripHeight: strip ? 46 : 0
    readonly property real rowHeight: (height - stripHeight) / rows.length
    readonly property real unit: width / 11

    readonly property var alternates: ({ a: "àáâäãåæ", c: "ç", e: "èéêëę", i: "ìíîï", l: "ł", n: "ñń", o: "òóôöõøœ", s: "ßśš", u: "ùúûü", y: "ýÿ", z: "žźż",
        "'": "’‘\"“”„«»", "!": "¡", "?": "¿", "-": "–—_", ".": "…·•", "$": "€£¥", "0": "°", "*": "×", "/": "÷\\" })
    readonly property var letters: ({ qwerty: ["qwertyuiop", "asdfghjkl", "zxcvbnm"], qwertz: ["qwertzuiop", "asdfghjkl", "yxcvbnm"],
        azerty: ["azertyuiop", "qsdfghjklm", "wxcvbn'"] })[Config.keyboardLayout] || ["qwertyuiop", "asdfghjkl", "zxcvbnm"]
    readonly property var rows: {
        const keys = s => Array.from(s).map(c => ({ text: c }));
        const back = { key: "BackSpace", glyph: "backspace" }, enter = w => ({ key: "Return", glyph: "enter", w: w });
        const last = [{ page: page ? 0 : 1, label: page ? "ABC" : "123", w: 1.5 }, { text: page || letters[2].includes("'") ? "-" : "'" }, { text: " ", w: 5.5 }, { text: "!" }, { text: "?" }, { hide: true, glyph: "keyboard-down" }];
        let r;
        if (page === 0) {
            // The digits are a long press on the first row.
            const top = Array.from(letters[0]).map((c, i) => ({ text: c, more: "1234567890"[i] + (alternates[c] || "") }));
            const shiftKey = { shift: true, glyph: "shift" };
            r = [[...top, back], [...keys(letters[1]), enter(11 - letters[1].length)], [shiftKey, ...keys(letters[2]), { text: "," }, { text: "." }, shiftKey], last];
        } else if (page === 1) {
            r = [[...keys("1234567890"), back], [...keys("@#$&*()'\""), enter(2)], [{ page: 2, label: "#+=" }, ...keys("%-+=/;:,."), { page: 2, label: "#+=" }], last];
        } else {
            r = [[...keys("1234567890"), back], [...keys("€£¥_^[]{}"), enter(2)], [{ page: 1, label: "123" }, ...keys("§|~\\<>…«»"), { page: 1, label: "123" }], last];
        }
        if (terminal)
            r.unshift([{ key: "Escape", label: "Esc" }, { key: "Tab", label: "Tab" }, { modifier: Keyboard.Control, label: "Ctrl" }, { modifier: Keyboard.Alt, label: "Alt" }, { key: "XF86Paste", label: "Paste" },
                { text: "|" }, { text: "~" }, { text: "/" }, { key: "Left", label: "←" }, { key: "Down", label: "↓" }, { key: "Up", label: "↑" }, { key: "Right", label: "→" }].map(k => Object.assign({ w: 11 / 12 }, k)));
        return r;
    }
    // Every key with its place.
    readonly property var keys: {
        const all = [];
        rows.forEach((row, r) => {
            let x = 0;
            for (const k of row) {
                const w = k.w || 1;
                all.push(Object.assign({ x: x, y: r, w: w, more: k.text ? alternates[k.text] || "" : "" }, k));
                x += w;
            }
        });
        return all;
    }

    visible: Keyboard.shown && !Compositor.locked
    onVisibleChanged: { page = 0; shift = 0; modifiers = 0; held = {}; choice = null; picked = -1; sliding = -1; spaced = false; suit(); }
    width: Screen.width; height: (terminal ? 5 : 4) * (Screen.width > Screen.height ? 70 : 64) + stripHeight
    color: Theme.background
    flags: Qt.WindowDoesNotAcceptFocus
    LayerShell.Window.scope: "elios-keyboard"
    LayerShell.Window.layer: LayerShell.Window.LayerTop
    LayerShell.Window.anchors: LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: height
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityNone

    Connections {
        target: Compositor
        function onWords(field) {
            if (!field.open || !root.field.open)
                Words.left();
            root.field = field;
            if (field.open)
                Words.typed(field.before);
            root.begun = field.open && !field.inside ? Words.start(field.before) : "";
            root.words = root.begun ? Words.suggest(root.begun) : [];
            root.suit();
        }
    }
    // A capital where a sentence starts, in fields for more than one line. 0x4: the field wants that; 0x200: many lines.
    function suit() {
        const wants = Config.capitals && !terminal && field.open && (field.hint & 0x204) === 0x204 && (!field.cut || field.before.trim() !== "") && Words.startsSentence(field.before);
        if (wants && shift === 0) { shift = 1; capital = true; }
        else if (!wants && capital && shift === 1) shift = 0;
        if (!wants) capital = false;
    }
    function take(word) {
        Compositor.send("complete " + begun + " " + word);
        spaced = true;
        if (shift === 1) shift = 0;
    }
    function keyAt(x, y) {
        const row = Math.max(0, Math.min(rows.length - 1, Math.floor((y - stripHeight) / rowHeight)));
        let best = -1;
        for (let i = 0; i < keys.length; i++)
            if (keys[i].y === row && keys[i].x * unit <= Math.max(0, x))
                best = i;
        return best;
    }
    function shown(text) { return shift && page === 0 && text !== "ß" ? text.toUpperCase() : text; }
    function hold(point, index) {
        const h = Object.assign({}, held);
        if (index < 0) delete h[point]; else h[point] = index;
        held = h;
    }
    function type(text) {
        if (spaced && ".,!?;:)".includes(text)) { // it belongs to the word
            Keyboard.press("BackSpace");
            Keyboard.release();
        }
        spaced = false;
        Keyboard.type(text, modifiers);
        modifiers = 0;
        if (shift === 1)
            shift = 0;
    }
    function down(point, x, y) {
        for (const other in held) // the first finger's letter, before the second one's
            finish(Number(other));
        if (y < stripHeight) {
            picked = Math.floor(x * 3 / width);
            pickedBy = point;
            return;
        }
        const index = keyAt(x, y), k = keys[index];
        if (!k)
            return;
        hold(point, index);
        slideX = x;
        if (k.key) {
            spaced = false;
            Keyboard.press(k.key, modifiers);
            modifiers = 0;
        } else if (k.shift) {
            const now = Date.now();
            shift = shift === 0 ? 1 : shift === 1 && now - shiftTime < 400 ? 2 : 0;
            capital = false;
            shiftTime = now;
        } else if (k.modifier) {
            modifiers ^= k.modifier;
        } else if (k.page !== undefined) {
            page = k.page;
            held = {};
        } else if (k.more) {
            longPress.point = point;
            longPress.restart();
        }
    }
    function move(point, x, y) {
        if (picked >= 0 && point === pickedBy) {
            picked = y < stripHeight ? Math.floor(x * 3 / width) : -1;
            return;
        }
        if (choice && choice.point === point) {
            const at = Math.max(0, Math.min(choice.options.length - 1, Math.floor((x - choice.x) / unit)));
            if (at !== choice.at)
                choice = Object.assign({}, choice, { at: at });
            return;
        }
        if (sliding === point || (sliding < 0 && held[point] !== undefined && keys[held[point]].text === " " && Math.abs(x - slideX) > 24)) {
            // Along the space bar: the cursor goes with the finger.
            sliding = point;
            for (; Math.abs(x - slideX) >= 12; slideX += x > slideX ? 12 : -12)
                Keyboard.press(x > slideX ? "Right" : "Left");
            Keyboard.release();
            return;
        }
        const index = keyAt(x, y);
        if (held[point] !== undefined && keys[held[point]].text && keys[index].text && index !== held[point]) {
            hold(point, index); // slid to the right key before letting go
            longPress.stop();
        }
    }
    function finish(point) {
        if (picked >= 0 && point === pickedBy) {
            if (words[picked])
                take(words[picked]);
            picked = -1;
            return;
        }
        const k = keys[held[point]];
        if (!k)
            return;
        longPress.stop();
        hold(point, -1);
        if (sliding === point) {
            sliding = -1;
            return;
        }
        if (choice && choice.point === point) {
            type(choice.options[choice.at]);
            choice = null;
        } else if (k.key) {
            Keyboard.release();
        } else if (k.text) {
            type(shown(k.text));
        } else if (k.hide) {
            Keyboard.setShown(false);
        }
    }
    Timer {
        id: longPress
        property int point
        interval: 400
        onTriggered: {
            const k = root.keys[root.held[point]];
            if (!k || !k.more)
                return;
            const options = Array.from(k.more).map(c => root.shown(c));
            const x = Math.max(0, Math.min(root.width - options.length * root.unit, k.x * root.unit));
            root.choice = { point: point, options: options, x: x, y: Math.max(0, root.stripHeight + (k.y - 1) * root.rowHeight), at: Math.min(options.length - 1, Math.round((k.x * root.unit - x) / root.unit)) };
        }
    }

    Row {
        visible: root.strip
        Repeater {
            model: root.strip ? 3 : 0
            Rectangle {
                id: slot
                required property int index
                readonly property string word: root.words[index] || ""
                readonly property bool on: root.picked === index && word !== ""
                width: root.width / 3; height: root.stripHeight
                color: on ? Theme.accent : Theme.background
                Rectangle { visible: slot.index > 0; y: 12; width: 1; height: parent.height - 24; color: Theme.line }
                Label { anchors.centerIn: parent; text: slot.word; size: 20; color: slot.on ? Theme.inverse : slot.index === 0 ? Theme.accent : Theme.text }
            }
        }
    }
    Repeater {
        model: root.keys.length
        Rectangle {
            id: cap
            required property int index
            readonly property var key: root.keys[index] || ({ x: 0, y: 0, w: 0 })
            readonly property bool on: Object.values(root.held).includes(index) || (key.shift && root.shift > 0) || (key.modifier & root.modifiers) !== 0
            x: key.x * root.unit + 3; y: root.stripHeight + key.y * root.rowHeight + 3
            width: key.w * root.unit - 6; height: root.rowHeight - 6
            color: on ? Theme.accent : key.text ? Theme.surface : Theme.background
            border { width: 1; color: on ? Theme.accent : Theme.line }
            Label {
                anchors.centerIn: parent
                visible: !cap.key.glyph
                text: cap.key.label || root.shown(cap.key.text || "")
                color: cap.on ? Theme.inverse : Theme.text
                size: cap.key.label ? 16 : 24
            }
            Label { // the digit of a long press
                anchors { top: parent.top; right: parent.right; topMargin: 3; rightMargin: 7 }
                visible: root.page === 0 && !cap.on && /^[0-9]/.test(cap.key.more || "")
                text: visible ? cap.key.more[0] : ""
                color: Theme.muted; size: 12
            }
            Glyph { anchors.centerIn: parent; visible: !!cap.key.glyph; name: cap.key.glyph || ""; color: cap.on ? Theme.inverse : Theme.text }
            Rectangle { // capitals stay on
                visible: !!cap.key.shift && root.shift === 2
                anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 8 }
                width: 18; height: 3; color: Theme.inverse
            }
        }
    }
    Rectangle {
        visible: root.choice !== null
        x: root.choice ? root.choice.x : 0; y: root.choice ? root.choice.y : 0
        width: root.choice ? root.choice.options.length * root.unit : 0; height: root.rowHeight
        color: Theme.surface
        border { width: 2; color: Theme.accent }
        Row {
            Repeater {
                model: root.choice ? root.choice.options : []
                Rectangle {
                    required property string modelData
                    required property int index
                    readonly property bool on: root.choice !== null && root.choice.at === index
                    width: root.unit; height: root.rowHeight
                    color: on ? Theme.accent : "transparent"
                    Label { anchors.centerIn: parent; text: parent.modelData; size: 24; color: parent.on ? Theme.inverse : Theme.text }
                }
            }
        }
    }
    MultiPointTouchArea {
        anchors.fill: parent
        maximumTouchPoints: 5
        onPressed: points => { for (const p of points) root.down(p.pointId, p.x, p.y); }
        onUpdated: points => { for (const p of points) root.move(p.pointId, p.x, p.y); }
        onReleased: points => { for (const p of points) root.finish(p.pointId); }
        onCanceled: { root.picked = -1; root.sliding = -1; Keyboard.release(); longPress.stop(); root.held = {}; root.choice = null; }
    }
}
