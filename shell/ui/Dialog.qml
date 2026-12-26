// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// A question on top of an app or panel. Put the content in it; it covers its parent.
Rectangle {
    id: root
    property string title
    default property alias content: column.data
    signal dismissed()
    function open() { visible = true; }
    function close() { visible = false; }
    // The keyboard belongs to the question while it is there: Esc takes it back, Tab goes round among its buttons.
    property Item before: null
    onVisibleChanged: {
        if (visible) {
            before = Window.activeFocusItem;
            Qt.callLater(() => { if (visible && !scope.activeFocus) scope.forceActiveFocus(); });
        } else if (before) {
            if (scope.activeFocus || !Window.activeFocusItem)
                before.forceActiveFocus();
            before = null;
        }
    }
    visible: false
    anchors.fill: parent
    z: 10
    color: Theme.background // opaque: cheaper than dimming what is behind
    Shade { anchors.fill: parent }
    MouseArea { anchors.fill: parent; onClicked: { root.close(); root.dismissed(); } }
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        // High up, so that the keyboard doesn't cover it.
        y: Math.max(16, (parent.height - height) * 0.3)
        width: Math.min(parent.width - 24, 440); height: column.implicitHeight + 44
        color: Theme.surface
        Frame { twice: true; color: Theme.muted }
        MouseArea { anchors.fill: parent }
        FocusScope {
            id: scope
            anchors.fill: parent
            onActiveFocusChanged: if (!activeFocus && root.visible) Qt.callLater(() => { if (root.visible && !activeFocus && Window.active) forceActiveFocus(); })
            Keys.onEscapePressed: { root.close(); root.dismissed(); }
            Keys.onBackPressed: { root.close(); root.dismissed(); }
        Column {
            id: column
            x: 22; y: 22; width: parent.width - 44
            spacing: 16
            Label { width: parent.width; text: root.title; size: Theme.title; font.weight: Font.Bold; wrapMode: Text.Wrap }
        }
        }
    }
}
