// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
// The month on one side, the chosen day on the other. While an event is edited the month stays:
// tapping a day in it moves the event there.
AppWindow {
    id: root
    readonly property bool wide: width > height * 1.1 || width >= 900
    readonly property string today: iso(clock.now)
    property string day: iso(new Date())
    property int year: new Date().getFullYear()
    property int month: new Date().getMonth()
    property var editing: null
    property string message: ""
    readonly property int offset: (new Date(year, month, 1).getDay() - Qt.locale().firstDayOfWeek + 7) % 7
    readonly property var marks: { Calendar.serial; return Calendar.month(iso(new Date(year, month, 1 - offset))); }
    readonly property var events: { Calendar.serial; return Calendar.on(day); }
    title: new Date(year, month, 1).toLocaleDateString(Qt.locale(), "MMMM yyyy")
    canGoBack: editing !== null
    onBack: () => { if (!editing) return false; editing = null; return true; }
    onActiveChanged: if (active) { Calendar.refresh(); clock.now = new Date(); }
    actions: [
        PushButton { glyph: "back"; onClicked: root.turn(-1) },
        PushButton { text: qsTr("Today"); onClicked: root.go(root.today) },
        PushButton { glyph: "chevron-right"; onClicked: root.turn(1) },
        PushButton { visible: root.editing === null; glyph: "plus"; primary: true; onClicked: root.create() },
        PushButton { visible: root.editing !== null; text: qsTr("Save"); primary: true; onClicked: root.keep() }
    ]
    QtObject { id: clock; property date now: new Date() }
    Timer { running: root.active; interval: 60000; repeat: true; onTriggered: clock.now = new Date() }

    function iso(d) { return d.getFullYear() + "-" + String(d.getMonth() + 1).padStart(2, "0") + "-" + String(d.getDate()).padStart(2, "0"); }
    function date(text) { const p = text.split("-").map(Number); return new Date(p[0], p[1] - 1, p[2]); }
    function go(text) {
        const d = date(text);
        year = d.getFullYear(); month = d.getMonth(); day = text;
        if (editing) editing = Object.assign({}, editing, { date: text });
    }
    function turn(by) { const d = new Date(year, month + by, 1); year = d.getFullYear(); month = d.getMonth(); }
    function create() {
        const h = day === today ? Math.min(22, new Date().getHours() + 1) : 9, two = n => String(n).padStart(2, "0");
        edit({ uid: "", title: "", notes: "", repeat: "", date: day, allDay: false, start: two(h) + ":00", end: two(h + 1) + ":00", days: 1, colour: 0, remind: -1 });
        name.input.forceActiveFocus();
    }
    function edit(e) {
        message = "";
        if (e.allDay) { e.start = "09:00"; e.end = "10:00"; }
        name.text = e.title; notes.text = e.notes;
        startHour.value = parseInt(e.start); startMinute.value = parseInt(e.start.slice(3)); endHour.value = parseInt(e.end); endMinute.value = parseInt(e.end.slice(3));
        form.contentY = 0;
        editing = e;
        if (e.uid) day = e.date;
    }
    function set(change) { editing = Object.assign({}, editing, change); }
    function keep() {
        const two = n => String(n).padStart(2, "0");
        message = Calendar.save(Object.assign({}, editing, { title: name.text, notes: notes.text, start: two(startHour.value) + ":" + two(startMinute.value), end: two(endHour.value) + ":" + two(endMinute.value) }));
        if (!message) { const d = editing.date; editing = null; go(d); }
    }

    Item {
        id: monthView
        x: 14; width: root.wide ? Math.round((parent.width - 28) * 0.56) : parent.width - 28
        height: root.wide ? parent.height - 12 : Math.round(parent.height * (root.editing ? 0.42 : 0.52))
        clip: true
        Row {
            Repeater {
                model: 7
                Label {
                    required property int index
                    width: monthView.width / 7; height: 30; horizontalAlignment: Text.AlignHCenter; color: Theme.muted; font.pixelSize: Theme.small
                    text: Qt.locale().dayName((index + Qt.locale().firstDayOfWeek) % 7, Locale.ShortFormat)
                }
            }
        }
        Grid {
            y: 32; columns: 7
            Repeater {
                model: 42
                Item {
                    id: cell
                    required property int index
                    readonly property date date: new Date(root.year, root.month, 1 - root.offset + index)
                    readonly property string name: root.iso(date)
                    readonly property bool chosen: name === root.day
                    readonly property bool inMonth: date.getMonth() === root.month
                    width: monthView.width / 7; height: Math.floor((monthView.height - 32) / 6)
                    Rectangle {
                        anchors { fill: parent; margins: 2 }
                        radius: 12; color: cell.chosen ? Theme.raised : tap.pressed ? Theme.pressed : cell.inMonth ? Theme.surface : Theme.background
                        border { width: cell.chosen ? 2 : 0; color: Theme.accent }
                    }
                    Rectangle {
                        id: badge
                        readonly property bool now: cell.name === root.today
                        x: 8; y: cell.height < 58 ? (cell.height - 30) / 2 : 8; width: 30; height: 30; radius: 15; color: now ? Theme.accent : "transparent"
                        Label { anchors.centerIn: parent; text: cell.date.getDate(); font { pixelSize: 17; weight: badge.now ? Font.Bold : Font.Normal } color: badge.now ? Theme.onAccent : cell.inMonth ? Theme.text : Theme.muted }
                    }
                    Row { // a low cell has room only beside the number
                        visible: cell.height < 58; x: 44; anchors.verticalCenter: badge.verticalCenter; spacing: 4
                        Repeater { model: parent.visible ? (root.marks[cell.index] || []).slice(0, 4) : []; Rectangle { required property int modelData; width: 8; height: 8; radius: 4; color: Theme.accents[modelData] } }
                    }
                    Column {
                        visible: cell.height >= 58
                        x: 12; anchors { bottom: parent.bottom; bottomMargin: 10 } spacing: 3; width: parent.width - 24
                        Repeater { model: (root.marks[cell.index] || []).slice(0, cell.height > 80 ? 4 : cell.height > 62 ? 2 : 1); Rectangle { required property int modelData; width: parent.width; height: 5; radius: 2.5; color: Theme.accents[modelData] } }
                    }
                    TapHandler { id: tap; gesturePolicy: TapHandler.DragThreshold; onTapped: root.editing ? root.set({ date: cell.name }) || (root.day = cell.name) : cell.inMonth ? root.day = cell.name : root.go(cell.name) }
                    Accessible.role: Accessible.Button
                    Accessible.name: date.toLocaleDateString(Qt.locale(), "d MMMM")
                }
            }
        }
        // A swipe turns the page.
        DragHandler {
            target: null; yAxis.enabled: false
            property real far: 0
            onTranslationChanged: if (active) far = translation.x
            onActiveChanged: if (active) far = 0; else if (Math.abs(far) > 80) root.turn(far < 0 ? 1 : -1)
        }
    }

    Rectangle {
        id: pane
        x: root.wide ? monthView.x + monthView.width + 14 : 14; y: root.wide ? 0 : monthView.height + 10
        width: parent.width - x - 14; height: parent.height - y - 14
        radius: Theme.radius + 4; color: Theme.surface; clip: true
        // The day.
        Item {
            anchors.fill: parent
            visible: root.editing === null
            Label { id: dayTitle; x: 20; y: 12; height: 40; width: parent.width - 40; text: root.date(root.day).toLocaleDateString(Qt.locale(), "dddd, d MMMM"); font { pixelSize: Theme.title; weight: Font.DemiBold } }
            Label { id: trouble; x: 20; anchors.top: dayTitle.bottom; width: parent.width - 40; visible: text; height: visible ? implicitHeight + 10 : 0; wrapMode: Text.Wrap; text: Calendar.problem; color: Theme.danger }
            ListView {
                id: list
                anchors { fill: parent; topMargin: 60 + trouble.height; leftMargin: 12; rightMargin: 12; bottomMargin: 8 }
                clip: true; spacing: 6; model: root.events
                delegate: Rectangle {
                    id: event
                    required property var modelData
                    width: list.width; height: texts.height + 24; radius: Theme.radius; color: press.pressed ? Theme.pressed : Theme.surface
                    TapHandler { id: press; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.edit(event.modelData) }
                    Rectangle { x: 8; y: 10; width: 5; height: parent.height - 20; radius: 2.5; color: Theme.accents[event.modelData.colour] }
                    Column {
                        id: texts
                        x: 26; y: 12; width: parent.width - 40; spacing: 3
                        Label { width: parent.width; text: event.modelData.title; font.weight: Font.DemiBold; wrapMode: Text.Wrap; maximumLineCount: 3 }
                        Row {
                            spacing: 6
                            Label { color: Theme.muted; font.pixelSize: 14; text: event.modelData.allDay ? (event.modelData.days > 1 ? qsTr("%1 days").arg(event.modelData.days) : qsTr("All day")) : Theme.time(event.modelData.start) + (event.modelData.end !== event.modelData.start ? " – " + Theme.time(event.modelData.end) : "") }
                            Glyph { visible: event.modelData.repeat !== ""; name: "repeat"; size: 15; color: Theme.muted; anchors.verticalCenter: parent.verticalCenter }
                            Glyph { visible: event.modelData.remind >= 0; name: "bell"; size: 15; color: Theme.muted; anchors.verticalCenter: parent.verticalCenter }
                        }
                        Label { width: parent.width; visible: text; text: event.modelData.notes; color: Theme.muted; font.pixelSize: 14; wrapMode: Text.Wrap; maximumLineCount: 3 }
                    }
                }
            }
            Empty { visible: !list.count && !trouble.visible; glyph: "calendar"; title: qsTr("Nothing planned"); detail: qsTr("Tap + to add something.") }
        }
        // One event.
        Flickable {
            id: form
            anchors.fill: parent
            visible: root.editing !== null
            readonly property var e: root.editing || ({ allDay: false, days: 1, repeat: "", remind: -1, colour: 0, date: root.day, uid: "" })
            contentHeight: fields.height + 40; clip: true; boundsBehavior: Flickable.StopAtBounds
            Column {
                id: fields
                x: 18; y: 18; width: parent.width - 36; spacing: 16
                Field { id: name; width: parent.width; placeholder: qsTr("What is it?"); onAccepted: input.focus = false }
                Label { visible: text; width: parent.width; text: root.message; color: Theme.danger; wrapMode: Text.Wrap }
                Row {
                    spacing: 10
                    Repeater {
                        model: Theme.accents
                        Rectangle {
                            id: swatch
                            required property int index
                            required property string modelData
                            width: 40; height: 40; radius: 20; color: modelData; border { width: form.e.colour === index ? 4 : 0; color: Theme.text }
                            TapHandler { margin: 5; onTapped: root.set({ colour: swatch.index }) }
                        }
                    }
                }
                Item {
                    width: parent.width; height: 44
                    Column {
                        width: parent.width
                        Label { width: parent.width; text: root.date(form.e.date).toLocaleDateString(Qt.locale(), "dddd, d MMMM yyyy") }
                        Label { width: parent.width; text: qsTr("Tap another day in the month to move it."); color: Theme.muted; font.pixelSize: Theme.small }
                    }
                }
                Item {
                    width: parent.width; height: 40
                    Label { height: 40; text: qsTr("All day") }
                    Toggle { anchors { right: parent.right; verticalCenter: parent.verticalCenter } checked: form.e.allDay; onToggled: on => root.set({ allDay: on }) }
                }
                Row {
                    visible: !form.e.allDay; anchors.horizontalCenter: parent.horizontalCenter; spacing: 4
                    readonly property var hourText: h => Config.clock24h ? String(h).padStart(2, "0") : (h % 12 || 12) + (h < 12 ? " am" : " pm")
                    // Moving the start keeps the length.
                    function shift(before) {
                        const at = startHour.value * 60 + startMinute.value, length = Math.max(0, endHour.value * 60 + endMinute.value - before), end = Math.min(1435, at + length);
                        endHour.value = Math.floor(end / 60); endMinute.value = end % 60; last = at;
                    }
                    property int last: 0
                    onVisibleChanged: last = startHour.value * 60 + startMinute.value
                    Wheel { id: startHour; count: 24; textSize: 24; format: parent.hourText; onMoved: parent.shift(parent.last) }
                    Wheel { id: startMinute; count: 12; step: 5; textSize: 24; onMoved: parent.shift(parent.last) }
                    Label { height: 156; width: 30; horizontalAlignment: Text.AlignHCenter; text: "–"; color: Theme.muted }
                    Wheel { id: endHour; count: 24; textSize: 24; format: parent.hourText }
                    Wheel { id: endMinute; count: 12; step: 5; textSize: 24 }
                }
                Item {
                    visible: form.e.allDay; width: parent.width; height: Theme.touch
                    Label { height: parent.height; text: form.e.days > 1 ? qsTr("%1 days").arg(form.e.days) : qsTr("One day") }
                    Row {
                        anchors.right: parent.right; spacing: 8
                        PushButton { text: "−"; textSize: 22; enabled: form.e.days > 1; onClicked: root.set({ days: form.e.days - 1 }) }
                        PushButton { text: "+"; textSize: 22; onClicked: root.set({ days: form.e.days + 1 }) }
                    }
                }
                Choice { x: -18; width: parent.width + 36; title: qsTr("Repeat"); value: form.e.repeat; onChosen: v => root.set({ repeat: v }); options: [["", qsTr("Never")], ["daily", qsTr("Daily")], ["weekly", qsTr("Weekly")], ["monthly", qsTr("Monthly")], ["yearly", qsTr("Yearly")]] }
                Choice {
                    x: -18; width: parent.width + 36; title: qsTr("Remind me"); value: form.e.remind; onChosen: v => root.set({ remind: v })
                    detail: form.e.allDay ? qsTr("Counted from 9 in the morning.") : ""
                    options: [[-1, qsTr("No")], [0, form.e.allDay ? qsTr("That morning") : qsTr("When it starts")], [10, qsTr("10 min before")], [60, qsTr("1 h before")], [1440, qsTr("1 day before")]].filter(o => !form.e.allDay || o[0] !== 10 && o[0] !== 60)
                }
                Field { id: notes; width: parent.width; placeholder: qsTr("Place or notes"); onAccepted: input.focus = false }
                PushButton { visible: form.e.uid !== ""; width: parent.width; danger: true; glyph: "trash"; text: form.e.repeat ? qsTr("Delete, with all repeats") : qsTr("Delete"); onClicked: { root.message = Calendar.remove(form.e.uid); if (!root.message) root.editing = null; } }
            }
        }
    }
}
