// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import org.kde.layershell as LayerShell
import EliOS.Ui
import EliOS.System
// The lock screen. It only asks: the compositor has the PIN checked and decides (compositor/lock.c).
// Without a PIN it is opened by a swipe up, a key or the home button.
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
    readonly property bool pin: Compositor.pinNeeded
    property int lift: 0 // how far a finger has pushed it up; the compositor moves it
    onLiftChanged: if (!leaving) Compositor.send("lift " + lift)
    property bool leaving: false
    onPinChanged: { leaving = false; lift = 0; pin ? pad.forceActiveFocus() : keys.forceActiveFocus(); }
    visible: true
    color: Theme.background
    Shade { anchors.fill: parent; pattern: "scan"; color: Theme.surface; smooth: false } // sharp, as the pond draws them
    Loader {
        id: water
        anchors.fill: parent; active: Config.lockPond
        sourceComponent: Pond {
            ink: Theme.accent; ground: Theme.background
            colors: Config.fishColors; types: Config.fishTypes; size: Config.fishSize; speed: Config.fishSpeed; count: Config.fishCount
            shy: Config.fishShy; ripples: Config.fishRipples; leaves: Config.fishLeaves
            running: root.lit && root.ringing === null && root.lift === 0 // all the time is for the slide
            deep: [Qt.rect(clock.x - 10, clock.rest - 8, Math.max(clock.width, root.pin ? 380 : 0) + 20, clock.height + 16)].concat(root.pin
                ? [Qt.rect(pad.x - 12, pad.y - 6, pad.width + 24, pad.height + 18)] : [Qt.rect(hint.x - 10, hint.y - 4, hint.width + 20, hint.height + 8)])
        }
    }
    Item { // below the keys, which take their touches for themselves
        anchors.fill: parent
        PointHandler {
            enabled: root.ringing === null
            onActiveChanged: {
                if (active) {
                    if (water.item)
                        water.item.touch(point.position);
                } else {
                    if (!root.pin && (root.lift > 100 || root.lift > 50 && point.velocity.y < -500)) {
                        root.leaving = true;
                        Compositor.send("open");
                    } else {
                        root.lift = 0;
                    }
                }
            }
            onPointChanged: if (active && !root.pin) root.lift = Math.max(0, point.pressPosition.y - point.position.y - 12) // the first bit may be a tap
        }
    }
    Item {
        id: keys
        focus: !root.pin
        Keys.onPressed: event => { if (event.text || event.key === Qt.Key_Escape) { event.accepted = true; Compositor.send("open"); } }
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
        readonly property real rest: !root.pin ? root.height * 0.24 : root.wide ? (root.height - height) / 2 : root.height * 0.12
        x: root.wide && root.pin ? 72 : (root.width - width) / 2
        y: rest
        spacing: 6
        BigText { x: root.pin ? 0 : (parent.width - width) / 2; text: Clock.bigTime; block: root.pin ? 19 : 25; height: root.pin ? 158 : 205 }
        Label { x: root.pin ? 0 : (parent.width - width) / 2; text: Clock.longDate; size: Theme.title }
        Label { x: root.pin ? 0 : (parent.width - width) / 2; text: root.unread ? qsTr("%n notification(s)", "", root.unread) : " "; color: Theme.muted }
        Item { width: 1; height: 10 }
        NowBar { width: 360; visible: NowPlaying.available }
    }
    PinPad {
        id: pad
        visible: root.pin; focus: root.pin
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
    Column {
        id: hint
        visible: !root.pin
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 26 }
        Label { anchors.horizontalCenter: parent.horizontalCenter; text: "^"; size: Theme.title; height: 18; color: root.lift > 100 ? Theme.accent : Theme.muted }
        Label { text: qsTr("Swipe up to open"); color: root.lift > 100 ? Theme.accent : Theme.muted }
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
        PushButton { visible: root.powerOpen; text: qsTr("Restart"); danger: true; onClicked: Device.power("restart") }
    }
    Rectangle { visible: root.lift > 0 || pad.busy; width: parent.width; height: 2; anchors.bottom: parent.bottom; color: Theme.accent } // its edge
    Loader {
        anchors.fill: parent; active: root.ringing !== null
        sourceComponent: Ringing { what: root.ringing; onStopped: root.stopped(); onSnoozed: root.snoozed() }
    }
}
