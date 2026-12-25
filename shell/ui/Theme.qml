// SPDX-License-Identifier: GPL-2.0-or-later
pragma Singleton
import QtQuick
import EliOS.System

// Colours, sizes and type for the shell and the apps: a phosphor terminal, worked with fingers. Everything is opaque on purpose: the
// screen is drawn by the CPU, and blending costs about twice what copying does.
QtObject {
    // One glow on black, as on a phosphor tube; or, in daylight, the same turned round: ink on a lit screen.
    // Everything between the two is a mixture of them.
    readonly property bool dark: Config.darkTheme
    readonly property var phosphors: ({ green: "#4dff88", amber: "#ffb02e", white: "#e9efe6", ice: "#7cd8ff", violet: "#b9a0ff", rose: "#ff8cc6", lime: "#d8ff3e" })
    // One of these, or the user's own as "#rrggbb"; the same in src/look.h.
    readonly property color glow: phosphors[Config.phosphor] || (/^#[0-9a-f]{6}$/.test(Config.phosphor) ? Config.phosphor : phosphors.green)
    // A colour of the user's own, by hue and strength: as light as it takes to read it on black. Pure blue would be too dark.
    function tube(hue, strength) {
        const linear = v => v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4);
        let c, light = 0.62;
        do { c = Qt.hsla(Math.min(hue, 0.9999), strength, light, 1); light += 0.01; }
        while (light < 0.95 && 0.2126 * linear(c.r) + 0.7152 * linear(c.g) + 0.0722 * linear(c.b) < 0.4);
        return c;
    }
    readonly property color background: dark ? mix("#000000", glow, 0.035) : mix("#ffffff", glow, 0.3)
    readonly property color accent: dark ? glow : mix(glow, "#000000", 0.86)
    readonly property color inverse: background
    readonly property color surface: mix(background, accent, 0.05)
    readonly property color raised: mix(background, accent, 0.11)
    readonly property color pressed: mix(background, accent, 0.28)
    readonly property color line: mix(background, accent, 0.4)
    readonly property color muted: mix(background, accent, 0.66)
    readonly property color text: mix(background, accent, 0.9)
    // The one colour that isn't the tube's: what can't be undone has to stand out.
    readonly property color danger: dark ? "#ff7059" : "#a3200f"
    readonly property color good: accent

    readonly property int gap: 12
    readonly property int radius: 0
    readonly property int touch: 48        // smallest side of anything to press
    readonly property int small: 14
    readonly property int body: 16
    readonly property int title: 20
    readonly property int heading: 28
    // The font is drawn in dots, once for each height (tools/font). Other heights are multiples, or the nearest below.
    readonly property var drawn: [12, 14, 16, 18, 20, 22, 24, 28, 32, 36, 40, 44, 48, 56, 64, 72, 80, 88, 96, 112, 128]
    function snap(size) { let best = drawn[0]; for (const s of drawn) if (s <= size + 0.5) best = s; return best; }
    function face(size) { const s = snap(size); return "EliOS Phosphor " + (s > 64 ? s / 4 : s > 32 ? s / 2 : s); }

    readonly property var accents: ["#ff9d5c", "#e8d44d", "#5fe08a", "#5cc8f0", "#a59bff", "#ff7fb8"] // of the user's events
    readonly property var wallpapers: ["scan", "grid", "dots", "blank"]

    function mix(a, b, part) {
        a = Qt.color(a); b = Qt.color(b);
        return Qt.rgba(a.r + (b.r - a.r) * part, a.g + (b.g - a.g) * part, a.b + (b.b - a.b) * part, 1);
    }
    function fileUrl(path) { return "file://" + path.split("/").map(encodeURIComponent).join("/"); }
    function hex(c) { return c.toString().slice(-6); }
    function time(text) { // "07:30" as the user reads it
        if (Config.clock24h)
            return text;
        const h = parseInt(text);
        return (h % 12 || 12) + text.slice(2) + (h < 12 ? " am" : " pm");
    }
    function bytes(n) {
        const units = ["B", "KB", "MB", "GB", "TB"];
        let i = 0;
        while (n >= 1000 && i < 4) { n /= 1000; i++; }
        return (i && n < 10 ? n.toFixed(1) : Math.round(n)) + " " + units[i];
    }
}
