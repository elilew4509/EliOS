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
    // A real keyboard, when no field or button has the focus: onKey returns true if the app used the key.
    // Otherwise the arrows and Page keys move what scrolls.
    property var onKey: event => false
    property Flickable scrolls: null
    function scroll(key) {
        const f = scrolls, page = f ? f.height * 0.85 : 0;
        const by = { [Qt.Key_Down]: 80, [Qt.Key_Up]: -80, [Qt.Key_PageDown]: page, [Qt.Key_Space]: page, [Qt.Key_PageUp]: -page, [Qt.Key_Home]: -1e9, [Qt.Key_End]: 1e9 }[key];
        if (!f || !f.visible || by === undefined) return false;
        f.contentY = Math.max(f.originY, Math.min(f.originY + Math.max(0, f.contentHeight + f.bottomMargin - f.height), f.contentY + by));
        return true;
    }
    visible: true
    width: 1024; height: 740
    color: Theme.background
    Item {
        anchors.fill: parent
        focus: true
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Back || event.key === Qt.Key_Escape)
                event.accepted = root.onBack();
            else
                event.accepted = root.onKey(event) || (!(event.modifiers & (Qt.ControlModifier | Qt.AltModifier)) && root.scroll(event.key));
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
                visible: width > 48 // else only its dots would be left, in a narrow window full of buttons
            }
            Row { id: actions; spacing: 8; anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } }
        }
        Rectangle { y: 56; width: parent.width; height: 1; color: Theme.line }
        Item { id: body; anchors { top: bar.bottom; left: parent.left; right: parent.right; bottom: parent.bottom } }
    }
}
