// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Column {
    id: root
    spacing: 8
    readonly property var actions: [["home", qsTr("Home")], ["overview", qsTr("Open apps")], ["back", qsTr("Back")], ["notifications", qsTr("Notifications")], ["control-center", qsTr("Controls")], ["none", qsTr("Nothing")]]
    // Without a way home there would be no way back here either.
    readonly property bool stranded: ["gestureBottom", "gestureBottomHold", "gestureLeft", "gestureRight", "gestureTopLeft", "gestureTopRight"].every(k => Config[k] !== "home")
    Row2 { visible: root.stranded; title: qsTr("No gesture goes home"); titleColor: Theme.danger; detail: qsTr("Only the Home button does now.") }
    Repeater {
        model: [["gestureBottom", qsTr("Swipe up from the bottom")], ["gestureBottomHold", qsTr("Swipe up and hold")], ["gestureLeft", qsTr("Swipe in from the left")],
                ["gestureRight", qsTr("Swipe in from the right")], ["gestureTopLeft", qsTr("Swipe down, left half")], ["gestureTopRight", qsTr("Swipe down, right half")]]
        Choice { required property var modelData; title: modelData[1]; options: root.actions; value: Config[modelData[0]]; onChosen: v => Config[modelData[0]] = v }
    }
}
