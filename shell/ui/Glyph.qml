// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
Image {
    property string name
    property color color: Theme.text
    property int size: 24
    width: size; height: size
    sourceSize: Qt.size(size * Screen.devicePixelRatio, size * Screen.devicePixelRatio)
    source: name ? "image://glyph/" + name + "/" + Theme.hex(color) : ""
}
