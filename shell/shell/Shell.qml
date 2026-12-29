// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQml
import QtQuick.Window
import org.kde.layershell as LayerShell
import EliOS.Ui
import EliOS.System
// Ties the surfaces to the compositor's events. At most one panel is open at a time.
Scope {
    id: shell
    property string panel: ""   // "", control-center, notifications, overview, power
    property var banner: null
    property bool volumeHint: false
    onPanelChanged: if (panel) banner = null
    property bool screenOn: true
    property string launching: ""
    property var ringing: null  // { kind, label, time }

    // An alarm needs the speakers for itself; the music goes on after it.
    property bool interrupted: false
    function interrupt() { if (NowPlaying.playing) { interrupted = true; NowPlaying.send("Pause"); } }
    function goOn() { if (interrupted) NowPlaying.send("Play"); interrupted = false; }
    Timer { id: afterReminder; interval: 4000; onTriggered: if (!shell.ringing) shell.goOn() }

    function ring(what) {
        interrupt();
        ringing = what;
        panel = "";
        setScreen(true);
        Audio.alarm(true);
        Alarms.ring(true);
        patience.restart();
    }
    function hush() {
        Alarms.silence();
        if (ringing)
            Audio.alarm(false);
        ringing = null;
        patience.stop();
        goOn();
    }
    function snooze() { Alarms.snooze(10, ringing.label); hush(); }
    function timeOf(date) { return Theme.time(Qt.formatTime(date, "HH:mm")); }
    function missed(what) {
        Notifications.Notify("Clock", 0, "", what.kind === "timer" ? qsTr("The timer ended at %1").arg(timeOf(what.time)) : qsTr("Missed alarm at %1").arg(timeOf(what.time)),
            what.label, [], { "desktop-entry": "elios-clock" }, 0);
    }

    function openApp(id, args) {
        panel = "";
        home.closeSearch();
        const app = Applications.find(id);
        if (app.id === undefined)
            return;
        const running = Compositor.windows.find(w => Applications.find(w.app_id).id === app.id);
        if (running) {
            Compositor.send("show " + running.id);
        } else if (launching !== app.id) { // a second tap while it starts must not start it twice
            launching = app.id;
            launchTimer.restart();
            Applications.launch(app.id);
        }
    }
    // What the search found.
    function openFound(row) {
        const app = { sum: "elios-calculator", page: "elios-settings", event: "elios-calendar", note: "elios-notes", word: "elios-dictionary" }[row.kind];
        if (app) { Finder.ask(app, row.open); openApp(app); return; }
        if (row.kind === "app") { openApp(row.open); return; }
        home.closeSearch();
        if (row.kind === "web") {
            const running = Compositor.windows.find(w => Applications.find(w.app_id).id === "web");
            Applications.launch("web", row.open); // one that runs takes the address from the new one
            if (running) Compositor.send("show " + running.id);
        } else {
            const reader = Applications.openers(row.open)[0];
            if (reader) Applications.launch(reader.id, row.open); else Applications.launch("elios-files", FileSystem.parentOf(row.open));
        }
    }
    // What a message is about, where that is a file: a screenshot, a download.
    property var files: ({}) // the message's number: { app, file }
    function openNote(note) {
        const about = files[note.id];
        if (about) { panel = ""; Applications.launch(about.app, about.file); }
        else openApp(note.desktop || note.app);
    }
    function openBanner() { // not in the banner's own handler: that ends with the banner
        const note = banner;
        banner = null;
        if (note.hasDefault) Notifications.invoke(note.id); else Notifications.dismiss(note.id);
        openNote(note);
    }
    // Without what EliOS itself has just put over the screen.
    function screenshot() {
        if (volumeHint && hintKind === "volume" && Audio.available) Audio.volume = volumeBefore; // the button was meant for this
        panel = ""; banner = null; volumeHint = false;
        shotTimer.restart();
    }
    property real volumeBefore: 0
    Timer { id: shotTimer; interval: 350; onTriggered: if (!Compositor.locked && shell.screenOn) Screenshot.take() }
    Connections {
        target: Screenshot
        function onTaken(path) {
            const id = Notifications.Notify("Screenshot", 0, "", path ? qsTr("Screenshot saved") : qsTr("The screenshot could not be saved"), path ? qsTr("In Pictures, Screenshots. Tap to see it.") : qsTr("Is there room left?"),
                [], { "desktop-entry": path ? "elios-viewer" : "elios-settings" }, 0);
            if (path) shell.files[id] = { app: "elios-viewer", file: path };
        }
    }
    readonly property bool browsing: Compositor.windows.some(w => /^web(-|$)/.test(w.app_id))
    onBrowsingChanged: Arrivals.watching = browsing
    Connections {
        target: Arrivals
        function onArrived(path, more) {
            const shown = Compositor.windows.filter(w => w.id === Compositor.active || w.id === Compositor.beside);
            if (shown.length && !shown.some(w => /^web(-|$)/.test(w.app_id))) return; // Files or Notes made it
            const app = more ? null : Applications.openers(path)[0], folder = path.slice(0, path.lastIndexOf("/"));
            const id = Notifications.Notify("Downloads", 0, "", path.split("/").pop(), more ? qsTr("And %n more, in Downloads. Tap to see them.", "", more) : app ? qsTr("In Downloads. Tap to open it with %1.").arg(app.name) : qsTr("In Downloads. Tap to see it there."),
                [], { "desktop-entry": app ? app.id : "elios-files" }, 0);
            shell.files[id] = app ? { app: app.id, file: path } : { app: "elios-files", file: folder };
        }
    }
    function lock() {
        if (Pin.isSet || Config.lockWithoutPin)
            Compositor.send(Config.lockWithoutPin ? "cover" : "lock"); // with a PIN, both are the same
    }
    function setScreen(on) {
        if (screenOn === on)
            return;
        screenOn = on;
        if (on) {
            sentToSleep = false;
            Device.setScreen(true);
            Device.setBrightness(Config.brightness);
            Clock.refresh();
        } else {
            panel = "";
            lock();
            Device.setScreen(false);
        }
        Compositor.send(on ? "blank off" : "blank on");
    }
    // Dark first: the button that wakes the iPad then lights the screen, as always.
    property bool sentToSleep: false
    function sleep() { setScreen(false); sentToSleep = true; Device.power("suspend"); }
    // The on-screen keyboard: while a text field is open, and no real keyboard is there.
    property bool typing: false
    readonly property bool wantsKeyboard: Config.showKeyboard && (!Compositor.keyboard || Config.keyboardAlways)
    readonly property bool wantsWords: wantsKeyboard && (Config.suggestions !== "" || Config.capitals)
    onWantsKeyboardChanged: Keyboard.setShown(typing && wantsKeyboard)
    onWantsWordsChanged: Compositor.send(wantsWords ? "words on" : "words off")
    function applyLayout() { Compositor.send("layout " + Config.hardwareLayout + (Config.capsLock ? " " + Config.capsLock : "")); }
    function hint(what) { hintKind = what; volumeHint = true; volumeTimer.restart(); }
    property string hintKind: "volume"
    function applyRotation() { Compositor.send("rotate " + Config.rotation); }
    function applyGestures() {
        const map = { "bottom": "gestureBottom", "bottom-hold": "gestureBottomHold", "left": "gestureLeft", "right": "gestureRight", "top-left": "gestureTopLeft", "top-right": "gestureTopRight" };
        for (const k in map)
            Compositor.send("gesture " + k + " " + Config[map[k]]);
    }

    readonly property string dividerColors: "divider " + Theme.hex(Theme.background) + " " + Theme.hex(Theme.muted)
    onDividerColorsChanged: Compositor.send(dividerColors)
    Component.onCompleted: {
        Compositor.send(dividerColors);
        // A shell that crashed with the screen off must bring it back.
        Device.setScreen(true);
        Device.setBrightness(Config.brightness);
        applyRotation();
        applyGestures();
        applyLayout();
        if (wantsWords) Compositor.send("words on");
        Compositor.send("idle " + Config.screenOffSeconds);
        Audio.restore();
        Bluetooth.keepsAudio = true;
        Alarms.watching = true;
    }
    Binding { target: Headphones; property: "wanted"; value: Bluetooth.powered && Bluetooth.audioPaired }
    Binding { target: Headphones; property: "settled"; value: Bluetooth.volumeSettled }
    Binding { target: Headphones; property: "connected"; value: Bluetooth.audioConnected }
    Connections { target: Headphones; function onNoSound() { Bluetooth.connectAudio(); } }

    Connections {
        target: Applications
        function onEnded(id, outOfMemory) {
            const starting = shell.launching === id && !Compositor.windows.some(w => Applications.find(w.app_id).id === id);
            if (shell.launching === id)
                shell.launching = ""; // it may be tapped again at once
            const name = Applications.find(id).name;
            if (name && (outOfMemory || starting))
                Notifications.Notify("EliOS", 0, "", outOfMemory ? qsTr("%1 was closed").arg(name) : qsTr("%1 did not open").arg(name),
                    outOfMemory ? qsTr("It needed more memory than one app may use.") : qsTr("It ended before it showed anything."), [], {}, 0);
        }
    }
    Timer { id: launchTimer; interval: 8000; onTriggered: shell.launching = "" }
    Timer { id: volumeTimer; interval: 1500; onTriggered: shell.volumeHint = false }
    // Nobody came for five minutes.
    Timer { id: patience; interval: 300000; onTriggered: { shell.missed(shell.ringing); shell.hush(); } }
    Connections {
        target: Alarms
        function onClockSet() { Clock.refresh(); }
        function onRinging(kind, label, time) { shell.ring({ kind: kind, label: label, time: time }); }
        function onMissed(kind, label, time) { shell.missed({ kind: kind, label: label, time: time }); }
        function onReminder(title, start, allDay) {
            Notifications.Notify("Calendar", 0, "", title, allDay ? start.toLocaleDateString(Qt.locale(), "dddd, d MMMM") : shell.timeOf(start) + ", " + start.toLocaleDateString(Qt.locale(), "dddd"),
                [], { "desktop-entry": "elios-calendar" }, 0);
            if (!Config.doNotDisturb && !shell.ringing) {
                shell.setScreen(true);
                shell.interrupt();
                Alarms.ring(false);
                afterReminder.restart();
            }
        }
    }
    // The calendars that are followed, every three hours while somebody is there.
    Connections { target: Clock; function onNowChanged() { if (shell.screenOn) Calendar.update(180); } }
    // An alarm can't wake a sleeping iPad, so while one is set it doesn't fall asleep by itself.
    // Again and again: the cable wakes it, too, when it comes or goes, and nobody lights the screen then.
    Timer {
        running: !shell.screenOn && (shell.sentToSleep || Config.sleepSeconds > 0) && isNaN(Alarms.next) && !NowPlaying.playing
        repeat: true; interval: shell.sentToSleep ? 30000 : Math.max(5, Config.sleepSeconds) * 1000
        onTriggered: Device.power("suspend")
    }

    Connections {
        target: Compositor
        function onWindowsChanged() { NowPlaying.browsers = Compositor.windows.map(w => w.app_id).filter((id, i, all) => /^web(-|$)/.test(id) && all.indexOf(id) === i); shell.launching = ""; if (Compositor.active) home.closeSearch(); }
        function onAction(name) {
            if (name === "control-center" || name === "notifications" || name === "overview") {
                shell.panel = shell.panel === name ? "" : name;
            } else if (name === "home" || name === "back" || name === "dismiss") {
                const hadPanel = shell.panel !== "";
                shell.panel = "";
                if (!hadPanel || name === "home")
                    home.closeSearch();
            }
        }
        function onKey(name) {
            if (shell.ringing) { // any button is enough in the dark
                if (shell.ringing.kind === "alarm") shell.snooze(); else shell.hush();
            } else if (name === "play-pause" || name === "next" || name === "previous") {
                NowPlaying.send({ "play-pause": "PlayPause", "next": "Next", "previous": "Previous" }[name]);
            } else if (name === "power") {
                shell.setScreen(!shell.screenOn);
            } else if (name === "screenshot") {
                shell.screenshot();
            } else if (name === "search") {
                shell.panel = "";
                Compositor.send("home");
                home.openSearch("");
            } else if (name === "settings") {
                shell.openApp("elios-settings");
            } else if (name.startsWith("brightness")) {
                Config.brightness = Math.max(0, Math.min(1, Config.brightness + (name === "brightness-up" ? 0.0625 : -0.0625)));
                shell.hint("brightness");
            } else if (Audio.available) {
                if (name === "mute") {
                    Audio.muted = !Audio.muted;
                } else {
                    if (!shell.volumeHint) shell.volumeBefore = Audio.volume;
                    Audio.muted = false;
                    Audio.volume = Audio.volume + (name === "volume-up" ? 0.05 : -0.05);
                }
                shell.hint("volume");
            }
        }
        function onIdle() { shell.setScreen(false); }
        function onWake() { shell.setScreen(true); }
        function onTyping(on) { shell.typing = on; Keyboard.setShown(on && shell.wantsKeyboard); }
        function onText(text) { home.typed(text); }
    }
    Connections {
        target: Config
        function onUpdated(key) {
            if (key === "brightness") Device.setBrightness(Config.brightness);
            else if (key === "rotation") shell.applyRotation();
            else if (key === "timeZone") { Date.timeZoneUpdated(); Clock.refresh(); }
            else if (key === "hardwareLayout" || key === "capsLock") shell.applyLayout();
            else if (key.startsWith("gesture")) shell.applyGestures();
            else if (key === "screenOffSeconds") Compositor.send("idle " + Config.screenOffSeconds);
        }
    }
    Binding { target: Meters; property: "running"; value: shell.screenOn && !Compositor.locked && (Config.showMeters || shell.panel === "control-center") }
    Binding { target: Device; property: "watchRotation"; value: Config.autoRotate && shell.screenOn }
    Connections {
        target: Device
        function onNoRestart(why) { Notifications.Notify("EliOS", 0, "", qsTr("No restart"), why, [], {}, 0); }
        function onOrientationChanged() { if (Config.autoRotate) Config.rotation = Device.orientation; }
        function onBatteryChanged() {
            if (Device.battery <= 10 && !Device.charging && !shell.lowWarned) {
                shell.lowWarned = true;
                Notifications.Notify("EliOS", 0, "", qsTr("Battery low"), qsTr("%1% left. Connect the charger.").arg(Device.battery), [], { "urgency": 2 }, 0);
            } else if (Device.battery > 15) {
                shell.lowWarned = false;
            }
        }
    }
    property bool lowWarned: false
    property var weak: [] // devices whose empty battery was mentioned
    Connections {
        target: Bluetooth
        function onChanged() {
            for (const d of Bluetooth.devices) {
                const low = d.connected && d.battery >= 0 && d.battery <= 10, told = shell.weak.includes(d.path);
                if (low && !told)
                    Notifications.Notify("EliOS", 0, "", qsTr("%1: battery low").arg(d.name), qsTr("%1% left.").arg(d.battery), [], {}, 0);
                if (low !== told && (low || d.battery > 15))
                    shell.weak = low ? shell.weak.concat([d.path]) : shell.weak.filter(p => p !== d.path);
            }
        }
    }
    Connections {
        target: Notifications
        function onArrived(note) {
            if (shell.panel !== "notifications" && shell.screenOn && !Compositor.locked && (!Config.doNotDisturb || note.urgency > 1))
                shell.banner = note;
        }
        function onClosed(id) { if (shell.banner && shell.banner.id === id) shell.banner = null; }
    }

    Binding { target: Words; property: "language"; value: shell.wantsWords ? Config.suggestions : "" }
    Binding { target: Words; property: "learns"; value: Config.learnWords }
    TouchKeyboard { terminal: { const w = Compositor.windows.find(w => w.id === Compositor.active); return !!w && w.app_id === "foot"; } }
    Home { id: home; opening: shell.launching; onLaunch: id => shell.openApp(id); onFind: row => shell.openFound(row) }
    StatusBar { unread: Notifications.list.length }
    Instantiator {
        active: shell.panel === "control-center"
        delegate: ControlCenter {
            onOpenSettings: page => { shell.openApp("elios-settings"); }
            onPowerMenu: shell.panel = "power"
            onScreenshot: shell.screenshot()
            onOpenMonitor: shell.openApp("elios-monitor")
            onOpenPlayer: shell.openApp(NowPlaying.app || "elios-music")
        }
    }
    Instantiator { active: shell.panel === "notifications"; delegate: NotificationCenter { onOpenNote: note => shell.openNote(note) } }
    Instantiator { active: shell.panel === "overview"; delegate: Overview { onClosed: shell.panel = "" } }
    Instantiator { active: shell.panel === "power"; delegate: PowerMenu { onClosed: shell.panel = ""; onSleep: shell.sleep() } }
    Instantiator {
        active: shell.banner !== null
        delegate: Banner {
            note: shell.banner || ({ id: 0, app: "", summary: "", body: "", actions: [], urgency: 1, time: new Date() })
            onClosed: shell.banner = null
            onOpened: shell.openBanner()
        }
    }
    Instantiator { active: Compositor.locked; delegate: Lock { lit: shell.screenOn; unread: Notifications.list.length; ringing: shell.ringing; onStopped: shell.hush(); onSnoozed: shell.snooze() } }
    Instantiator {
        active: shell.ringing !== null && !Compositor.locked
        delegate: Window {
            visible: true
            LayerShell.Window.scope: "elios-ringing"
            LayerShell.Window.layer: LayerShell.Window.LayerOverlay
            LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
            LayerShell.Window.exclusionZone: -1
            LayerShell.Window.keyboardInteractivity: LayerShell.Window.KeyboardInteractivityExclusive
            Ringing { anchors.fill: parent; what: shell.ringing || ({ kind: "", label: "", time: new Date() }); onStopped: shell.hush(); onSnoozed: shell.snooze() }
        }
    }
    Connections {
        target: Compositor
        function onLockedChanged() { shell.panel = ""; shell.banner = null; home.closeSearch(); }
    }
    Instantiator { active: shell.volumeHint && shell.panel === ""; delegate: VolumeHint { kind: shell.hintKind } }
}
