// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
Text {
    property real size: Theme.body
    color: Theme.text
    font.family: Theme.face(size)
    font.pixelSize: Theme.snap(size)
    elide: Text.ElideRight
    textFormat: Text.PlainText // names and messages come from other programs
    verticalAlignment: Text.AlignVCenter
}
