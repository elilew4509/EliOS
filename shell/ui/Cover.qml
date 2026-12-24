// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// An album's picture out of one of its songs, in dots like the icons, or a pattern of its own.
Rectangle {
    id: root
    property string path   // of a song
    property string name
    readonly property string pattern: { let h = 0; for (const c of name) h = (h * 31 + c.charCodeAt(0)) % 9973; return ["shade", "scan", "dots"][h % 3]; }
    readonly property bool shown: image.status === Image.Ready && image.implicitWidth > 1
    color: Theme.background
    Shade { anchors.fill: parent; visible: !root.shown; pattern: root.pattern; color: Theme.pressed }
    Rectangle { anchors { fill: note; margins: -8 } visible: note.visible; color: Theme.background }
    Glyph { id: note; anchors.centerIn: parent; visible: !root.shown; name: "music"; size: Math.round(root.width * 0.36); color: Theme.accent }
    Image {
        id: image
        anchors.fill: parent
        asynchronous: true; cache: false; fillMode: Image.PreserveAspectCrop; clip: true
        sourceSize.width: Math.round(root.width * Screen.devicePixelRatio)
        source: root.path && root.width > 0 ? "image://cover/" + Theme.hex(Theme.accent) + "/" + encodeURIComponent(root.path) : ""
    }
    Rectangle { anchors.fill: parent; color: "transparent"; border { width: 1; color: Theme.line } }
}
