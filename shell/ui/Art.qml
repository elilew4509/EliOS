// SPDX-License-Identifier: GPL-2.0-or-later
pragma Singleton
import QtQuick
// The icons of EliOS's apps, by icon name: a symbol for small places, and a picture of 10 by 5 characters.
QtObject {
    readonly property var icons: ({
        "elios-calculator": ["calculator", [
            "┌────────┐",
            "│  1337. │",
            "├──┬──┬──┤",
            "│7 │8 │+ │",
            "└──┴──┴──┘"].join("\n")],
        "elios-calendar": ["calendar", [
            "┌─╥────╥─┐",
            "╞═╩════╩═╡",
            "│ · · · ·│",
            "│ · █ · ·│",
            "└────────┘"].join("\n")],
        "elios-clock": ["clock", [
            "  .────.  ",
            " /  │   \\ ",
            "│   └──  │",
            " \\      / ",
            "  '────'  "].join("\n")],
        "elios-dictionary": ["dictionary", [
            "╔═══════╗ ",
            "║ A - Z ║ ",
            "║ ───── ║ ",
            "╠═══════╣ ",
            "╚═══════╝ "].join("\n")],
        "elios-files": ["folder", [
            "┌───┐     ",
            "│   └────┐",
            "│ ░░░░░░ │",
            "│ ░░░░░░ │",
            "└────────┘"].join("\n")],
        "web": ["globe", [
            " .──┬──.  ",
            "/ / │ \\ \\ ",
            "├─┼─┼─┼─┤ ",
            "\\ \\ │ / / ",
            " '──┴──'  "].join("\n")],
        "web-site": ["globe", [
            "┌────────┐",
            "│● ● ●   │",
            "├────────┤",
            "│  www   │",
            "└────────┘"].join("\n")],
        "web-youtube": ["play", [
            "╭────────╮",
            "│  █▄    │",
            "│  ████▄ │",
            "│  █▀    │",
            "╰────────╯"].join("\n")],
        "video": ["play", [
            "▪▪▪▪▪▪▪▪▪▪",
            "┌────────┐",
            "│  ►     │",
            "└────────┘",
            "▪▪▪▪▪▪▪▪▪▪"].join("\n")],
        "web-canvas": ["check-list", [
            "    ▄▄    ",
            "  ┌─▀▀─┐  ",
            "██│ ▪▪ │██",
            "  └─▄▄─┘  ",
            "    ▀▀    "].join("\n")],
        "elios-store": ["plus", [
            "    ██    ",
            "    ██    ",
            "  ▀████▀  ",
            "│   ▀▀   │",
            "└────────┘"].join("\n")],
        "elios-music": ["music", [
            "   ┌─────┐",
            "   ├─────┤",
            "   │     │",
            " ▄▄│   ▄▄│",
            " ▀▀    ▀▀ "].join("\n")],
        "elios-notes": ["edit", [
            "┌────────┐",
            "│ [x] ── │",
            "│ [ ] ── │",
            "│ [ ] ── │",
            "└────────┘"].join("\n")],
        "elios-viewer": ["image", [
            "┌────────┐",
            "│ ()  /\\ │",
            "│    /  \\│",
            "│▄▄▄▄▄▄▄▄│",
            "└────────┘"].join("\n")],
        "elios-reader": ["book", [
            "┌───┐┌───┐",
            "│ ══││══ │",
            "│ ══││══ │",
            "│ ══││═  │",
            "└───┴┴───┘"].join("\n")],
        "elios-settings": ["settings", [
            "──██──────",
            "          ",
            "──────██──",
            "          ",
            "───██─────"].join("\n")],
        "elios-sketch": ["pen", [
            "       ▄█ ",
            "     ▄█▀  ",
            "   ▄█▀    ",
            "  █▀      ",
            " ~~~~~~~~ "].join("\n")],
        "elios-monitor": ["monitor", [
            "│    ▄    ",
            "│  ▄ █    ",
            "│  █ █ ▄  ",
            "│▄ █▄█▄█▄ ",
            "└─────────"].join("\n")],
        "elios-text": ["text", [
            "┌──────┐  ",
            "│ ──── └┐ ",
            "│ ────  │ ",
            "│ ───   │ ",
            "└───────┘ "].join("\n")],
        "foot": ["terminal", [
            "┌────────┐",
            "│>_      │",
            "│        │",
            "│        │",
            "└────────┘"].join("\n")]
    })
}
