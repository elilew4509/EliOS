// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
Rectangle {
    id: root
    property alias text: input.text
    property alias input: input
    property string placeholder
    property bool secret: false
    signal accepted()
    onVisibleChanged: if (!visible) input.focus = false  // or the keyboard stays
    implicitHeight: Theme.touch; implicitWidth: 280
    radius: Theme.radius
    color: Theme.background
    border { width: input.activeFocus ? 2 : 1; color: input.activeFocus ? Theme.accent : Theme.line }
    Label { anchors { fill: parent; leftMargin: 14; rightMargin: 14 } text: root.placeholder; color: Theme.muted; visible: !input.text && !input.preeditText }
    TextInput {
        id: input
        anchors { fill: parent; leftMargin: 14; rightMargin: 14 }
        verticalAlignment: TextInput.AlignVCenter
        color: Theme.text; selectionColor: Theme.accent; selectedTextColor: Theme.onAccent
        font { family: Theme.font; pixelSize: Theme.body }
        clip: true
        echoMode: root.secret ? TextInput.Password : TextInput.Normal
        inputMethodHints: root.secret ? Qt.ImhSensitiveData | Qt.ImhNoPredictiveText : Qt.ImhNone
        onAccepted: root.accepted()
    }
}
