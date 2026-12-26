// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
// What is coming: appointments of today, then of tomorrow, and the next alarm. Three lines at most; not there without any.
Rectangle {
    id: root
    signal launch(string id)
    readonly property int most: 3
    readonly property var lines: {
        if (!Config.homeToday) return [];
        Calendar.serial; // follow changes
        const now = Clock.now, clock = Qt.formatTime(now, "HH:mm"), out = [];
        const shown = time => Config.clock24h ? time : Qt.formatTime(new Date("2000-01-01T" + time), "h:mm ap");
        const alarm = !isNaN(Alarms.next) && Alarms.next - now < 24 * 3600 * 1000;
        const room = most - (alarm ? 1 : 0);
        for (const e of Calendar.on(Qt.formatDate(now, "yyyy-MM-dd")))
            if (e.allDay || e.days > 1 || (e.end || e.start) >= clock)
                out.push({order: e.allDay || e.days > 1 ? "" : "0" + e.start, when: e.allDay || e.days > 1 ? qsTr("today") : shown(e.start), what: e.title, app: "elios-calendar"});
        const tomorrow = new Date(now.getFullYear(), now.getMonth(), now.getDate() + 1);
        if (out.length < room)
            for (const e of Calendar.on(Qt.formatDate(tomorrow, "yyyy-MM-dd")))
                if (e.date === Qt.formatDate(tomorrow, "yyyy-MM-dd"))
                    out.push({order: "1" + (e.allDay ? "" : e.start), when: qsTr("tomorrow"), what: e.allDay ? e.title : shown(e.start) + " " + e.title, app: "elios-calendar"});
        out.splice(room);
        if (alarm) out.push({order: (Alarms.next < tomorrow ? "0" : "1") + Qt.formatTime(Alarms.next, "HH:mm"), when: shown(Qt.formatTime(Alarms.next, "HH:mm")), what: qsTr("Alarm"), app: "elios-clock"});
        return out.sort((a, b) => a.order < b.order ? -1 : a.order > b.order ? 1 : 0);
    }
    visible: lines.length > 0
    height: 16 + 20 * lines.length
    color: tap.pressed ? Theme.pressed : Theme.surface
    Frame { title: qsTr("Next"); color: Theme.line }
    Column {
        x: 16; y: 10; width: parent.width - 32
        Repeater {
            model: root.lines
            Row {
                required property var modelData
                height: 20; spacing: 10
                Label { width: 76; height: 20; text: modelData.when; size: Theme.small; color: Theme.accent; font.weight: Font.Bold }
                Label { width: root.width - 32 - 86; height: 20; text: modelData.what; size: Theme.small; textFormat: Text.PlainText; elide: Text.ElideRight }
            }
        }
    }
    TapHandler { id: tap; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.launch(root.lines[0].app) }
    Accessible.role: Accessible.Button
    Accessible.name: lines.map(l => l.when + " " + l.what).join(", ")
    // Calendar.ics may have been changed by the Calendar app: look when the home screen is back, and each minute.
    Connections { target: Clock; function onNowChanged() { if (Config.homeToday) Calendar.refresh(); } }
    Connections { target: Compositor; function onWindowsChanged() { if (Config.homeToday && !Compositor.active) Calendar.refresh(); } }
}
