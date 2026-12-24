// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
Rectangle {
    id: root
    property string title
    property string detail
    property var options: [] // [value, label]
    property var value
    signal chosen(var value)
    width: parent ? parent.width : 0; height: column.implicitHeight + 28
    radius: Theme.radius; color: Theme.surface
    Column {
        id: column
        x: 18; y: 14; width: parent.width - 36; spacing: 10
        Label { text: root.title; width: parent.width }
        Label { visible: text; text: root.detail; width: parent.width; color: Theme.muted; font.pixelSize: Theme.small; wrapMode: Text.Wrap }
        Flow {
            width: parent.width; spacing: 8
            Repeater {
                model: root.options
                PushButton { required property var modelData; text: modelData[1]; primary: modelData[0] === root.value; onClicked: root.chosen(modelData[0]) }
            }
        }
    }
}
