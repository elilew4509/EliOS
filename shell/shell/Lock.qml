// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import org.kde.layershell as LayerShell
import EliOS.Ui
import EliOS.System
// The lock screen. It only asks: the compositor has the PIN checked and decides (compositor/lock.c).
Window {
    id: root
    property int unread
    property var ringing: null
    signal stopped()
    signal snoozed()
    property int wait: 0
    property string note: qsTr("Enter the PIN")
    property bool powerOpen: false
    property bool lit: true // the screen is on
    readonly property bool wide: width > height
    visible: true
    color: Theme.background
    Shade { anchors.fill: parent; pattern: "scan"; color: Theme.surface; smooth: false } // sharp, as the pond draws them
    Loader {
        anchors.fill: parent; active: Config.lockPond
        sourceComponent: Pond {
            ink: Theme.accent; ground: Theme.background
            running: root.lit && root.ringing === null
            deep: [Qt.rect(clock.x - 10, clock.y - 8, Math.max(clock.width, 380) + 20, clock.height + 16), Qt.rect(pad.x - 12, pad.y - 6, pad.width + 24, pad.height + 18)]
        }
    }
    LayerShell.Window.scope: "elios-lock"
    LayerShell.Window.layer: LayerShell.Window.LayerOverlay
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: -1
    LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityExclusive

    function waitText(seconds) {
        return seconds >= 60 ? qsTr("Too many tries. Wait %1 min.").arg(Math.ceil(seconds / 60)) : qsTr("Too many tries. Wait %1 s.").arg(seconds);
    }
    Connections {
        target: Compositor
        function onUnlockFailed(answer) {
            pad.busy = false;
            root.wait = answer.startsWith("wait ") ? parseInt(answer.slice(5)) || 0 : 0;
            root.note = answer === "wrong" ? qsTr("That is not the PIN.") : root.wait ? qsTr("Enter the PIN") : qsTr("The PIN could not be checked. Try again.");
        }
    }
    Timer { running: root.wait > 0; interval: 1000; repeat: true; onTriggered: root.wait-- }

    // What is opaque is cut out of the changed part of the picture. The digits and keys above the fish would cut that into so many
    // pieces that the compositor (wlroots: more than 20) draws the whole screen instead.
    readonly property real solid: Config.lockPond ? 0.996 : 1
    Column {
        id: clock
        opacity: root.solid
        x: root.wide ? 72 : (root.width - width) / 2
        y: root.wide ? (root.height - height) / 2 : root.height * 0.12
        spacing: 6
        BigText { text: Clock.bigTime; block: 19; height: 158 }
        Label { text: Clock.longDate; size: Theme.title }
        Label { text: root.unread ? qsTr("%n notification(s)", "", root.unread) : " "; color: Theme.muted }
        Item { width: 1; height: 10 }
        NowBar { width: 360; visible: NowPlaying.available }
    }
    PinPad {
        id: pad
        opacity: root.solid
        x: root.wide ? root.width - width - 110 : (root.width - width) / 2
        y: root.wide ? (root.height - height) / 2 : root.height * 0.42
        message: root.wait > 0 ? root.waitText(root.wait) : root.note
        onEntered: pin => {
            if (root.wait > 0)
                return;
            busy = true;
            Compositor.send("unlock " + pin);
        }
    }
    Row {
        anchors { right: parent.right; top: parent.top; margins: 16 }
        spacing: 10
        Label { height: 20; text: Device.battery + "%"; visible: Device.hasBattery; size: 14; color: Theme.muted }
        Battery { visible: Device.hasBattery; y: 3 }
    }
    Row {
        anchors { left: parent.left; bottom: parent.bottom; margins: 16 }
        spacing: 10
        PushButton { glyph: "power"; color: Theme.background; onClicked: root.powerOpen = !root.powerOpen }
        PushButton { visible: root.powerOpen; text: qsTr("Turn off"); danger: true; onClicked: Device.power("poweroff") }
        PushButton { visible: root.powerOpen; text: qsTr("Restart"); danger: true; onClicked: Device.power("reboot") }
    }
    Loader {
        anchors.fill: parent; active: root.ringing !== null
        sourceComponent: Ringing { what: root.ringing; onStopped: root.stopped(); onSnoozed: root.snoozed() }
    }
}
