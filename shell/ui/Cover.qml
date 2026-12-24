// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// An album's picture out of one of its songs, or a plain tile in a colour of its own.
Rectangle {
    id: root
    property string path   // of a song
    property string name
    readonly property color tint: { let h = 0; for (const c of name) h = (h * 31 + c.charCodeAt(0)) % 9973; return Theme.accents[h % Theme.accents.length]; }
    readonly property bool shown: image.status === Image.Ready && image.implicitWidth > 1
    color: shown ? Theme.surface : Qt.darker(tint, Theme.dark ? 1.9 : 1.15)
    Glyph { anchors.centerIn: parent; visible: !root.shown; name: "music"; size: Math.round(root.width * 0.36); color: Theme.dark ? Qt.lighter(root.tint, 1.2) : "#ffffff" }
    Image {
        id: image
        anchors.fill: parent
        asynchronous: true; cache: false; fillMode: Image.PreserveAspectCrop; clip: true
        sourceSize.width: Math.round(root.width * Screen.devicePixelRatio)
        source: root.path && root.width > 0 ? "image://cover/" + encodeURIComponent(root.path) : ""
    }
}
