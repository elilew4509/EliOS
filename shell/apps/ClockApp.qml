// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
AppWindow {
    id: root
    property string page: Arguments[0] === "timer" ? "timer" : "alarms"
    property var editing: null // an alarm
    property real now: Date.now()
    readonly property var dayNames: [1, 2, 3, 4, 5, 6, 7].map(d => Qt.locale().dayName(d % 7, Locale.ShortFormat))
    title: editing ? (editing.id ? qsTr("Edit alarm") : qsTr("New alarm")) : qsTr("Clock")
    canGoBack: editing !== null
    onBack: () => { if (!editing) return false; editing = null; return true; }
    Shown { id: shown; window: root; onChanged: root.now = Date.now() }
    onPageChanged: now = Date.now()
    actions: [
        Segments {
            visible: root.editing === null; value: root.page; onChosen: v => root.page = v
            options: [["alarms", qsTr("Alarms")], ["timer", qsTr("Timer")], ["stopwatch", qsTr("Stopwatch")]]
        },
        PushButton { visible: root.editing === null && root.page === "alarms"; glyph: "plus"; onClicked: root.edit({ id: 0, time: "07:00", days: "", on: true, label: "" }) },
        PushButton { visible: root.editing !== null && root.editing.id > 0; glyph: "trash"; danger: true; onClicked: { Alarms.remove(root.editing.id); root.editing = null; } },
        PushButton { visible: root.editing !== null; text: qsTr("Save"); primary: true; onClicked: root.keep() }
    ]
    function edit(alarm) { editing = alarm; editor.item.show(alarm); }
    function keep() {
        Alarms.save(Object.assign({}, editing, editor.item.entered(), { on: true }));
        editing = null;
    }
    function daysText(days) {
        return days === "" ? qsTr("Once") : days === "1234567" ? qsTr("Every day") : days === "12345" ? qsTr("Weekdays") : days === "67" ? qsTr("Weekends") : days.split("").map(d => dayNames[d - 1]).join(", ");
    }
    function until(time) {
        const m = Math.max(1, Math.ceil((time.getTime() - now) / 60000)), d = Math.floor(m / 1440), h = Math.floor(m / 60) % 24;
        return d ? qsTr("%1 d %2 h").arg(d).arg(h) : h ? qsTr("%1 h %2 min").arg(h).arg(m % 60) : qsTr("%1 min").arg(m);
    }
    function span(ms, tenths) {
        const s = Math.floor(ms / 1000), h = Math.floor(s / 3600), two = n => String(n).padStart(2, "0");
        return (h ? h + ":" : "") + two(Math.floor(s / 60) % 60) + ":" + two(s % 60) + (tenths ? "." + Math.floor(ms / 100) % 10 : "");
    }
    // In the background nothing here ticks; the shell rings.
    Timer { running: shown.on && root.page === "alarms"; interval: 15000; repeat: true; onTriggered: root.now = Date.now() }
    Timer { running: shown.on && root.page === "timer" && Config.timerEnd > 0; interval: 200; repeat: true; onTriggered: root.now = Date.now() }
    Timer { running: shown.on && root.page === "stopwatch" && Config.stopwatchStart > 0; interval: 100; repeat: true; onTriggered: root.now = Date.now() }

    // ---- alarms
    Item {
        anchors.fill: parent
        visible: root.page === "alarms" && root.editing === null
        Label {
            id: nextLine
            x: 22; height: 34; width: parent.width - 44; color: Theme.muted
            readonly property date next: Alarms.next
            text: !Alarms.list.some(a => a.on) || isNaN(next) ? "" : qsTr("Next in %1").arg(root.until(next))
        }
        GridView {
            highlightFollowsCurrentItem: false
            id: alarms
            anchors { top: nextLine.bottom; left: parent.left; right: parent.right; bottom: zone.top; leftMargin: 16; rightMargin: 4 }
            readonly property int columns: Math.max(1, Math.floor(width / 320))
            clip: true; cellWidth: width / columns; cellHeight: 132
            model: Alarms.list
            delegate: Item {
                id: cell
                required property var modelData
                width: alarms.cellWidth; height: alarms.cellHeight
                Rectangle {
                    anchors { fill: parent; rightMargin: 12; bottomMargin: 12 }
                    color: tap.pressed ? Theme.pressed : Theme.surface
                    TapHandler { id: tap; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.edit(cell.modelData) }
                    Label { x: 18; y: 14; height: 52; text: Theme.time(cell.modelData.time); color: cell.modelData.on ? Theme.text : Theme.muted; size: 46 }
                    Label { x: 18; y: 76; width: parent.width - 36; color: Theme.muted; text: (cell.modelData.label ? cell.modelData.label + "  ·  " : "") + root.daysText(cell.modelData.days) }
                    Toggle { anchors { right: parent.right; rightMargin: 18 } y: 24; checked: cell.modelData.on; onToggled: on => Alarms.save(Object.assign({}, cell.modelData, { on: on })) }
                }
            }
        }
        Empty { visible: !alarms.count; glyph: "alarm"; title: qsTr("No alarms"); detail: qsTr("Tap + to add one. It rings through the speakers, even while the screen is off.") }
        Label {
            id: zone
            anchors { bottom: parent.bottom; bottomMargin: 10 }
            x: 22; width: parent.width - 44; height: 40; color: Theme.muted; size: Theme.small; wrapMode: Text.Wrap; maximumLineCount: 2
            readonly property string where: { Config.timeZone; return Config.currentZone(); }
            text: (where ? qsTr("Time zone: %1.").arg(where.replace(/_/g, " ")) : qsTr("No time zone is set, so times are UTC. Choose yours in Settings, Date and time.")) + " " + qsTr("Alarms can't ring while the iPad sleeps or is off.")
        }
    }
    // Each of the following is made when it is first shown: with all of them the app took half as long again to appear.
    Loader {
        id: editor
        anchors.fill: parent; active: root.editing !== null
        sourceComponent: Flickable {
            function show(alarm) { label.text = alarm.label; hour.value = parseInt(alarm.time); minute.value = parseInt(alarm.time.slice(3)); }
            function entered() { const two = n => String(n).padStart(2, "0"); return { time: two(hour.value) + ":" + two(minute.value), label: label.text }; }
            contentHeight: form.height + 24; clip: true; boundsBehavior: Flickable.StopAtBounds
            Column {
                id: form
                width: Math.min(parent.width - 32, 560); anchors.horizontalCenter: parent.horizontalCenter
                spacing: 20
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter; spacing: 10
                    Wheel { id: hour; width: 130; height: 156; count: 24; textSize: 44; format: h => Config.clock24h ? String(h).padStart(2, "0") : (h % 12 || 12) + (h < 12 ? " am" : " pm") }
                    Label { height: 156; text: ":"; size: 44 }
                    Wheel { id: minute; width: 130; height: 156; textSize: 44 }
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter; spacing: 8
                    Repeater {
                        model: 7
                        PushButton {
                            required property int index
                            readonly property string day: String(index + 1)
                            width: (form.width - 48) / 7; text: root.dayNames[index]; textSize: 15
                            primary: root.editing !== null && root.editing.days.includes(day)
                            onClicked: {
                                const days = primary ? root.editing.days.replace(day, "") : (root.editing.days + day).split("").sort().join("");
                                root.editing = Object.assign({}, root.editing, { days: days });
                            }
                        }
                    }
                }
                Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; color: Theme.muted; text: !root.editing ? "" : root.editing.days ? root.daysText(root.editing.days) : qsTr("Rings once. Choose days to repeat it.") }
                Field { id: label; width: parent.width; placeholder: qsTr("Name"); color: Theme.surface; onAccepted: input.focus = false }
            }
        }
    }

    component Page: Loader {
        property string name
        readonly property bool here: root.page === name && root.editing === null
        anchors.fill: parent; visible: here; active: false
        onHereChanged: if (here) active = true
        Component.onCompleted: if (here) active = true
    }

    // ---- timer
    Page {
        name: "timer"
        sourceComponent: Item {
            id: timer
            readonly property bool set: Config.timerEnd > 0 || Config.timerLeft > 0
            readonly property real remaining: Config.timerEnd > 0 ? Math.max(0, Config.timerEnd - root.now) : Config.timerLeft
            function start(seconds) { Config.timerLength = seconds; Config.timerLeft = 0; root.now = Date.now(); Config.timerEnd = Date.now() + seconds * 1000; }
            Column {
                anchors.centerIn: parent; spacing: 26
                visible: !timer.set
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter; spacing: 8
                    Component.onCompleted: { hours.value = Config.timerLength / 3600; minutes.value = Config.timerLength / 60 % 60; seconds.value = Config.timerLength % 60; }
                    Wheel { id: hours; width: 100; height: 156; count: 24; textSize: 38; format: v => v }
                    Label { height: 156; text: qsTr("h"); color: Theme.muted }
                    Wheel { id: minutes; width: 100; height: 156; textSize: 38; format: v => v }
                    Label { height: 156; text: qsTr("min"); color: Theme.muted }
                    Wheel { id: seconds; width: 100; height: 156; textSize: 38; format: v => v }
                    Label { height: 156; text: qsTr("s"); color: Theme.muted }
                }
                PushButton {
                    readonly property int total: hours.value * 3600 + minutes.value * 60 + seconds.value
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 220; height: 60; textSize: Theme.title; primary: true; enabled: total > 0; text: qsTr("Start"); onClicked: timer.start(total)
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter; spacing: 8
                    Repeater { model: [1, 3, 5, 10, 15, 30]; PushButton { required property int modelData; text: qsTr("%1 min").arg(modelData); onClicked: timer.start(modelData * 60) } }
                }
            }
            Column {
                anchors.centerIn: parent; spacing: 28
                visible: timer.set
                DotRing {
                    id: ring
                    anchors.horizontalCenter: parent.horizontalCenter
                    size: Math.min(400, timer.height - 130, timer.width - 60)
                    lit: Math.ceil(60 * timer.remaining / (Config.timerLength * 1000))
                    Column {
                        anchors.centerIn: parent; spacing: 4
                        Label { anchors.horizontalCenter: parent.horizontalCenter; text: root.span(Math.ceil(timer.remaining / 1000) * 1000, false); size: timer.remaining >= 3600000 ? 56 : 72; font.features: { "tnum": 1 } }
                        Label { anchors.horizontalCenter: parent.horizontalCenter; color: Theme.muted; text: Config.timerEnd > 0 ? qsTr("until %1").arg(Theme.time(Qt.formatTime(new Date(Config.timerEnd), "HH:mm"))) : qsTr("Paused") }
                    }
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter; spacing: 10
                    PushButton { width: 130; height: 56; text: qsTr("Cancel"); onClicked: { Config.timerEnd = 0; Config.timerLeft = 0; } }
                    PushButton {
                        width: 130; height: 56; primary: true; text: Config.timerEnd > 0 ? qsTr("Pause") : qsTr("Resume")
                        onClicked: {
                            if (Config.timerEnd > 0) { Config.timerLeft = Math.max(1, Config.timerEnd - Date.now()); Config.timerEnd = 0; }
                            else { root.now = Date.now(); Config.timerEnd = Date.now() + Config.timerLeft; Config.timerLeft = 0; }
                        }
                    }
                    PushButton {
                        width: 130; height: 56; text: qsTr("+1 min")
                        onClicked: { Config.timerLength = Config.timerLength + 60; if (Config.timerEnd > 0) Config.timerEnd = Config.timerEnd + 60000; else Config.timerLeft = Config.timerLeft + 60000; }
                    }
                }
            }
        }
    }

    // ---- stopwatch
    Page {
        name: "stopwatch"
        sourceComponent: Item {
            id: watch
            readonly property bool wide: width > height
            readonly property bool running: Config.stopwatchStart > 0
            readonly property real elapsed: Config.stopwatchBefore + (running ? Math.max(0, root.now - Config.stopwatchStart) : 0)
            readonly property var laps: Config.stopwatchLaps.map(Number)
            Column {
                id: face
                x: watch.wide && watch.laps.length ? parent.width * 0.3 - width / 2 : (parent.width - width) / 2
                y: watch.wide ? (parent.height - height) / 2 : 10
                spacing: 28
                DotRing {
                    anchors.horizontalCenter: parent.horizontalCenter
                    size: Math.min(400, watch.height - 130, watch.width - 60)
                    lit: Math.floor(watch.elapsed / 1000) % 60 + (watch.elapsed > 0 ? 1 : 0)
                    Label { anchors.centerIn: parent; text: root.span(watch.elapsed, true); size: watch.elapsed >= 3600000 ? 52 : 66; font.features: { "tnum": 1 } }
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter; spacing: 10
                    PushButton {
                        width: 150; height: 56; enabled: watch.elapsed > 0; text: watch.running || !watch.elapsed ? qsTr("Lap") : qsTr("Reset")
                        onClicked: {
                            root.now = Date.now();
                            if (watch.running) Config.stopwatchLaps = Config.stopwatchLaps.concat([String(Math.round(watch.elapsed))]);
                            else { Config.stopwatchBefore = 0; Config.stopwatchLaps = []; }
                        }
                    }
                    PushButton {
                        width: 150; height: 56; primary: true; text: watch.running ? qsTr("Stop") : watch.elapsed ? qsTr("Go on") : qsTr("Start")
                        onClicked: {
                            root.now = Date.now();
                            if (watch.running) { Config.stopwatchBefore = watch.elapsed; Config.stopwatchStart = 0; } else Config.stopwatchStart = root.now;
                        }
                    }
                }
            }
            ListView {
                highlightFollowsCurrentItem: false
                visible: watch.laps.length > 0
                x: watch.wide ? parent.width * 0.6 : 24; width: parent.width - x - 24
                y: watch.wide ? 16 : face.height + 30; height: parent.height - y - 12
                clip: true; model: watch.laps.length
                delegate: Item {
                    required property int index
                    readonly property int n: watch.laps.length - 1 - index
                    width: ListView.view.width; height: 50
                    Label { height: 50; text: qsTr("Lap %1").arg(parent.n + 1); color: Theme.muted }
                    Label { height: 50; x: parent.width * 0.35; text: root.span(watch.laps[parent.n] - (parent.n ? watch.laps[parent.n - 1] : 0), true); font.features: { "tnum": 1 } }
                    Label { height: 50; anchors.right: parent.right; text: root.span(watch.laps[parent.n], true); color: Theme.muted; font.features: { "tnum": 1 } }
                    Rectangle { width: parent.width; height: 1; anchors.bottom: parent.bottom; color: Theme.line }
                }
            }
        }
    }
}
