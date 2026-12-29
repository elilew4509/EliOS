// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// The character for shade, all over: what is behind a question.
Image {
    property string pattern: "shade"
    property color color: Theme.raised
    fillMode: Image.Tile; horizontalAlignment: Image.AlignLeft; verticalAlignment: Image.AlignTop
    source: pattern === "blank" ? "" : "image://glyph/tile-" + pattern + "/" + Theme.hex(color)
}
