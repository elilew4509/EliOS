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
    color: Theme.background
    border { width: input.activeFocus ? 2 : 1; color: input.activeFocus ? Theme.accent : Theme.line }
    Label { x: 14; height: parent.height; text: ">"; color: input.activeFocus ? Theme.accent : Theme.muted }
    Label { anchors { fill: parent; leftMargin: 32; rightMargin: 14 } text: root.placeholder; color: Theme.muted; visible: !input.text && !input.preeditText }
    TextInput {
        id: input
        anchors { fill: parent; leftMargin: 32; rightMargin: 14 }
        verticalAlignment: TextInput.AlignVCenter
        color: Theme.text; selectionColor: Theme.accent; selectedTextColor: Theme.inverse
        font { family: Theme.face(Theme.body); pixelSize: Theme.snap(Theme.body) }
        clip: true
        echoMode: root.secret ? TextInput.Password : TextInput.Normal
        inputMethodHints: root.secret ? Qt.ImhSensitiveData | Qt.ImhNoPredictiveText : Qt.ImhNone
        onAccepted: root.accepted()
        TextTools {}
    }
}
