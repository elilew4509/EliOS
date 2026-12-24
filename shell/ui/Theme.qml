// SPDX-License-Identifier: GPL-2.0-or-later
pragma Singleton
import QtQuick
import EliOS.System

// Colours, sizes and type for the shell and the apps. Everything is opaque on purpose: the
// screen is drawn by the CPU, and blending costs about twice what copying does.
QtObject {
    readonly property bool dark: Config.darkTheme
    readonly property color background: dark ? "#14171c" : "#f3f1ec"
    readonly property color surface: dark ? "#1e232b" : "#ffffff"
    readonly property color raised: dark ? "#2b323d" : "#e7e3db"
    readonly property color pressed: dark ? "#3a4351" : "#d8d3c8"
    readonly property color line: dark ? "#2f3743" : "#ddd9d0"
    readonly property color text: dark ? "#eef0f3" : "#1c2026"
    readonly property color muted: dark ? "#9aa3b0" : "#636a75"
    readonly property color danger: dark ? "#ef7a6d" : "#b93a2c"
    readonly property color good: dark ? "#7cc48a" : "#2f7d43"
    readonly property color accent: Config.accent
    readonly property color onAccent: luminance(accent) > 0.3 ? "#1c1510" : "#ffffff"

    readonly property int gap: 12
    readonly property int radius: 14
    readonly property int touch: 48        // smallest side of anything to press
    readonly property int small: 13
    readonly property int body: 16
    readonly property int title: 20
    readonly property int heading: 28
    readonly property string font: "Inter"

    readonly property var accents: ["#e08a4f", "#d4a72c", "#5fa777", "#4f9db5", "#7d8be0", "#c76b98"]
    readonly property var wallpapers: ({
        dusk: ["#2b2440", "#b5614a"], sea: ["#0f2c3f", "#3f8a92"], moss: ["#1a2b22", "#6f8f5a"],
        ink: ["#15181e", "#2a303b"], sand: ["#c98f5e", "#efd9b4"]
    })

    function luminance(c) {
        const f = v => v <= 0.03928 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4);
        return 0.2126 * f(c.r) + 0.7152 * f(c.g) + 0.0722 * f(c.b);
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
