// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
// The window of an EliOS app: a title bar with Back, and room for content. The Back gesture
// arrives as the Back key; onBack returns true if the app used it.
Window {
    id: root
    default property alias content: body.data
    property alias actions: actions.data
    property bool canGoBack: false
    property var onBack: () => false
    visible: true
    width: 1024; height: 740
    color: Theme.background
    Item {
        anchors.fill: parent
        focus: true
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Back || event.key === Qt.Key_Escape)
                event.accepted = root.onBack();
        }
        Item {
            id: bar
            width: parent.width; height: 60
            PushButton {
                x: 10; anchors.verticalCenter: parent.verticalCenter
                visible: root.canGoBack; glyph: "back"; color: Theme.background
                onClicked: root.onBack()
            }
            Label {
                anchors { verticalCenter: parent.verticalCenter; left: parent.left; leftMargin: root.canGoBack ? 66 : 22; right: actions.left; rightMargin: 12 }
                text: root.title; size: Theme.title; font.weight: Font.Bold
            }
            Row { id: actions; spacing: 8; anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } }
        }
        Rectangle { y: 56; width: parent.width; height: 1; color: Theme.line }
        Item { id: body; anchors { top: bar.bottom; left: parent.left; right: parent.right; bottom: parent.bottom } }
    }
}
