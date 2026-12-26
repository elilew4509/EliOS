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
    property string view: ""       // "": the day; "read": one event of a followed calendar; "calendars"; "feed": one of those
    property var event: null       // that is read
    property var feed: null        // that is edited
    readonly property var feeds: Calendar.feeds
    readonly property int offset: (new Date(year, month, 1).getDay() - Qt.locale().firstDayOfWeek + 7) % 7
    readonly property var marks: { Calendar.serial; return Calendar.month(iso(new Date(year, month, 1 - offset))); }
    readonly property var events: { Calendar.serial; return Calendar.on(day); }
    title: new Date(year, month, 1).toLocaleDateString(Qt.locale(), "MMMM yyyy")
    canGoBack: editing !== null || view !== ""
    onBack: () => {
        message = "";
        if (removing.visible) removing.close();
        else if (editing) editing = null;
        else if (view) view = view === "feed" ? "calendars" : "";
        else return false;
        return true;
    }
    onActiveChanged: if (active) { Calendar.refresh(); Calendar.update(15); clock.now = new Date(); }
    // A file of events, from Files or a download.
    readonly property string file: Arguments[0] || ""
    readonly property int inFile: file ? Calendar.count(file) : 0
    Component.onCompleted: if (file) taking.open()
    Asked { onCame: what => { if (!root.editing && /^\d{4}-\d\d-\d\d$/.test(what)) { root.view = ""; root.go(what); } } } // from the search
    actions: [
        PushButton { visible: root.width >= 480; glyph: "back"; onClicked: root.turn(-1) },
        PushButton { text: qsTr("Today"); onClicked: root.go(root.today) },
        PushButton { visible: root.width >= 480; glyph: "chevron-right"; onClicked: root.turn(1) },
        PushButton { visible: root.editing === null; glyph: "check-list"; onClicked: { root.message = ""; root.view = root.view === "calendars" ? "" : "calendars"; } Accessible.name: qsTr("Calendars") },
        PushButton { visible: root.editing === null && root.view !== "feed"; glyph: "plus"; primary: true; onClicked: root.create() },
        PushButton { visible: root.editing !== null || root.view === "feed"; text: qsTr("Save"); primary: true; onClicked: root.editing ? root.keep() : root.follow() }
    ]
    QtObject { id: clock; property date now: new Date() }
    Shown { id: shown; window: root }
    Timer { running: shown.on; interval: 60000; repeat: true; onTriggered: clock.now = new Date() }

    function iso(d) { return d.getFullYear() + "-" + String(d.getMonth() + 1).padStart(2, "0") + "-" + String(d.getDate()).padStart(2, "0"); }
    function date(text) { const p = text.split("-").map(Number); return new Date(p[0], p[1] - 1, p[2]); }
    function go(text) {
        const d = date(text);
        year = d.getFullYear(); month = d.getMonth(); day = text;
        if (editing) editing = Object.assign({}, editing, { date: text });
    }
    function turn(by) { const d = new Date(year, month + by, 1); year = d.getFullYear(); month = d.getMonth(); }
    function choose(text) { day = text; if (view === "read") view = ""; }
    function open(e) { if (e.feed) { event = e; reader.contentY = 0; view = "read"; } else edit(e); }
    function editFeed(f) {
        message = "";
        feed = f; view = "feed";
        feedLoader.item.show(f);
    }
    function follow() {
        message = Calendar.follow(Object.assign({}, feed, feedLoader.item.entered()));
        if (!message) { view = "calendars"; Calendar.update(feed.id ? 15 : 0); }
    }
    function school(f) { return /\/feeds\/calendars\//.test(f.address); } // as Canvas makes them
    // A link in a school's calendar opens in the Canvas app, where the user is logged in, and there the assignment itself.
    function visit(e) {
        const canvas = feeds.some(f => f.id === e.feed && school(f)), parts = /^(https:\/\/[^\/]+)\/calendar\?.*include_contexts=(course)_(\d+).*#assignment_(\d+)$/.exec(e.link);
        Applications.visit(canvas && parts ? parts[1] + "/courses/" + parts[3] + "/assignments/" + parts[4] : e.link, canvas ? "web-canvas" : "web");
    }
    function ago(ms) {
        const minutes = Math.floor((clock.now - ms) / 60000);
        return minutes < 2 ? qsTr("just now") : minutes < 120 ? qsTr("%1 min ago").arg(minutes) : minutes < 2880 ? qsTr("%1 h ago").arg(Math.floor(minutes / 60)) : qsTr("%1 days ago").arg(Math.floor(minutes / 1440));
    }
    function create() {
        view = "";
        const h = day === today ? Math.min(22, new Date().getHours() + 1) : 9, two = n => String(n).padStart(2, "0");
        edit({ uid: "", title: "", notes: "", repeat: "", date: day, allDay: false, start: two(h) + ":00", end: two(h + 1) + ":00", days: 1, colour: 0, remind: -1 });
        formLoader.item.begin();
    }
    function edit(e) {
        message = "";
        if (e.allDay) { e.start = "09:00"; e.end = "10:00"; }
        editing = e;
        formLoader.item.show(e);
        if (e.uid) day = e.date;
    }
    function set(change) { editing = Object.assign({}, editing, change); }
    function keep() {
        message = Calendar.save(Object.assign({}, editing, formLoader.item.entered()));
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
                    width: monthView.width / 7; height: 30; horizontalAlignment: Text.AlignHCenter; color: Theme.muted; size: Theme.small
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
                        color: cell.chosen ? Theme.raised : tap.pressed ? Theme.pressed : cell.inMonth ? Theme.surface : Theme.background
                        border { width: cell.chosen ? 2 : 0; color: Theme.accent }
                    }
                    Rectangle {
                        id: badge
                        readonly property bool now: cell.name === root.today
                        x: 8; y: cell.height < 58 ? (cell.height - height) / 2 : 8; width: 30; height: Math.min(30, cell.height); color: now ? Theme.accent : "transparent"
                        Label { anchors.centerIn: parent; text: cell.date.getDate(); size: 17; font.weight: badge.now ? Font.Bold : Font.Normal; color: badge.now ? Theme.inverse : cell.inMonth ? Theme.text : Theme.muted }
                    }
                    Row { // a low cell has room only beside the number
                        visible: cell.height < 58; x: 44; anchors.verticalCenter: badge.verticalCenter; spacing: 4
                        Repeater { model: parent.visible ? (root.marks[cell.index] || []).slice(0, 4) : []; Rectangle { required property int modelData; width: 8; height: 8; color: Theme.accents[modelData] } }
                    }
                    Column {
                        visible: cell.height >= 58
                        x: 12; anchors { bottom: parent.bottom; bottomMargin: 10 } spacing: 3; width: parent.width - 24
                        Repeater { model: (root.marks[cell.index] || []).slice(0, cell.height > 80 ? 4 : cell.height > 62 ? 2 : 1); Rectangle { required property int modelData; width: parent.width; height: 5; color: Theme.accents[modelData] } }
                    }
                    TapHandler { id: tap; gesturePolicy: TapHandler.DragThreshold; onTapped: root.editing ? root.set({ date: cell.name }) || (root.day = cell.name) : (cell.inMonth ? root.choose(cell.name) : root.go(cell.name)) }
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
        color: Theme.surface; clip: true
        // The day.
        Item {
            anchors.fill: parent
            visible: root.editing === null && root.view === ""
            Label { id: dayTitle; x: 20; y: 12; height: 40; width: parent.width - 40; text: root.date(root.day).toLocaleDateString(Qt.locale(), "dddd, d MMMM"); size: Theme.title; font.weight: Font.Bold }
            Label { id: trouble; x: 20; anchors.top: dayTitle.bottom; width: parent.width - 40; visible: text; height: visible ? implicitHeight + 10 : 0; wrapMode: Text.Wrap; text: Calendar.problem; color: Theme.danger }
            ListView {
                highlightFollowsCurrentItem: false
                id: list
                anchors { fill: parent; topMargin: 60 + trouble.height; leftMargin: 12; rightMargin: 12; bottomMargin: 8 }
                clip: true; spacing: 6; model: root.events
                delegate: Rectangle {
                    id: event
                    required property var modelData
                    width: list.width; height: texts.height + 24; color: press.pressed ? Theme.pressed : Theme.surface
                    TapHandler { id: press; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.open(event.modelData) }
                    Rectangle { x: 8; y: 10; width: 5; height: parent.height - 20; color: Theme.accents[event.modelData.colour] }
                    Column {
                        id: texts
                        x: 26; y: 12; width: parent.width - 40; spacing: 3
                        Label { width: parent.width; text: event.modelData.title; font.weight: Font.Bold; wrapMode: Text.Wrap; maximumLineCount: 3 }
                        Row {
                            spacing: 6
                            Label { color: Theme.muted; size: 14; text: event.modelData.allDay ? (event.modelData.days > 1 ? qsTr("%1 days").arg(event.modelData.days) : qsTr("All day")) : Theme.time(event.modelData.start) + (event.modelData.end !== event.modelData.start ? " – " + Theme.time(event.modelData.end) : "") }
                            Glyph { visible: event.modelData.repeat !== ""; name: "repeat"; size: 15; color: Theme.muted; anchors.verticalCenter: parent.verticalCenter }
                            Label { visible: event.modelData.from !== ""; width: Math.min(implicitWidth, 200); color: Theme.muted; size: 14; text: "| " + event.modelData.from }
                            Glyph { visible: event.modelData.remind >= 0; name: "bell"; size: 15; color: Theme.muted; anchors.verticalCenter: parent.verticalCenter }
                        }
                        Label { width: parent.width; visible: text; text: event.modelData.notes; color: Theme.muted; size: 14; wrapMode: Text.Wrap; maximumLineCount: 3 }
                    }
                }
            }
            Empty { visible: !list.count && !trouble.visible; glyph: "calendar"; title: qsTr("Nothing planned"); detail: qsTr("Tap + to add something.") }
        }
        // One event of a calendar that is followed: to read only.
        Flickable {
            id: reader
            anchors.fill: parent
            visible: root.editing === null && root.view === "read"
            readonly property var e: root.event || ({ title: "", from: "", notes: "", link: "", date: root.day, allDay: true, days: 1, start: "", end: "" })
            contentHeight: words.height + 40; clip: true; boundsBehavior: Flickable.StopAtBounds
            Column {
                id: words
                x: 18; y: 18; width: parent.width - 36; spacing: 14
                Label { width: parent.width; text: reader.e.title; textFormat: Text.PlainText; size: Theme.title; font.weight: Font.Bold; wrapMode: Text.Wrap }
                Label {
                    width: parent.width; wrapMode: Text.Wrap
                    text: root.date(reader.e.date).toLocaleDateString(Qt.locale(), "dddd, d MMMM") + (reader.e.allDay ? reader.e.days > 1 ? ", " + qsTr("%1 days").arg(reader.e.days) : "" : ", " + Theme.time(reader.e.start) + (reader.e.end !== reader.e.start ? " – " + Theme.time(reader.e.end) : ""))
                }
                Label { width: parent.width; text: qsTr("From %1").arg(reader.e.from); textFormat: Text.PlainText; color: Theme.muted; wrapMode: Text.Wrap }
                PushButton { visible: reader.e.link !== ""; width: parent.width; glyph: "globe"; text: qsTr("Open its page"); onClicked: root.visit(reader.e) }
                Label { width: parent.width; visible: text; text: reader.e.notes; textFormat: Text.PlainText; wrapMode: Text.Wrap }
            }
        }
        // The calendars that are followed. This and the forms are made when they are opened, or the app would take longer to appear.
        Loader {
            anchors.fill: parent; active: root.editing === null && root.view === "calendars"
            sourceComponent: Flickable {
                contentHeight: others.height + 24; clip: true; boundsBehavior: Flickable.StopAtBounds
                Column {
                    id: others
                    y: 12; width: parent.width; spacing: 6
                    Label { x: 20; width: parent.width - 40; height: 40; text: qsTr("Calendars you follow"); size: Theme.title; font.weight: Font.Bold }
                    Label { x: 20; width: parent.width - 40; visible: !root.feeds.length; wrapMode: Text.Wrap; color: Theme.muted; text: qsTr("A school, a team or a friend may give out the address of a calendar. What is in it then appears here and on the home screen, and stays up to date.") }
                    Repeater {
                        model: root.feeds
                        Row2 {
                            id: line
                            required property var modelData
                            title: modelData.shown; pressable: true
                            detail: modelData.problem ? modelData.problem + (modelData.got ? " " + qsTr("Last seen %1.").arg(root.ago(modelData.got)) : "") : !modelData.on ? qsTr("Not shown") : !modelData.got ? qsTr("Fetching…") : (modelData.count === 1 ? qsTr("1 event") : qsTr("%1 events").arg(modelData.count)) + ", " + root.ago(modelData.got)
                            onClicked: root.editFeed(modelData)
                            Rectangle { width: 14; height: 14; color: Theme.accents[line.modelData.colour]; anchors.verticalCenter: parent.verticalCenter }
                            Toggle { checked: line.modelData.on; onToggled: on => { root.message = Calendar.follow(Object.assign({}, line.modelData, { on: on })); Calendar.update(15); } }
                        }
                    }
                    Label { x: 20; width: parent.width - 40; visible: text; text: root.message; color: Theme.danger; wrapMode: Text.Wrap }
                    PushButton { x: 18; width: parent.width - 36; glyph: "plus"; text: qsTr("Follow a calendar"); primary: !root.feeds.length; onClicked: root.editFeed({ id: "", address: "", name: "", colour: (root.feeds.length + 1) % 6, remind: 1440, on: true }) }
                    PushButton { x: 18; width: parent.width - 36; visible: root.feeds.length > 0; glyph: "repeat"; text: qsTr("Fetch them now"); onClicked: { clock.now = new Date(); Calendar.update(0); } }
                }
            }
        }
        // One of them.
        Loader {
            id: feedLoader
            anchors.fill: parent; active: root.editing === null && root.view === "feed"
            sourceComponent: Flickable {
                id: feedForm
                function show(f) { address.text = f.address; feedName.text = f.name; if (!f.id) address.input.forceActiveFocus(); }
                function entered() { return { address: address.text, name: feedName.text }; }
                readonly property var f: root.feed || ({ id: "", colour: 0, remind: -1, problem: "" })
                contentHeight: feedFields.height + 40; clip: true; boundsBehavior: Flickable.StopAtBounds
                Column {
                    id: feedFields
                    x: 18; y: 18; width: parent.width - 36; spacing: 16
                    Row {
                        width: parent.width; spacing: 8
                        Field {
                            id: address; width: parent.width - (paste.visible ? paste.width + 8 : 0); placeholder: qsTr("Its address"); onAccepted: feedName.input.forceActiveFocus()
                            input.inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText | Qt.ImhSensitiveData
                        }
                        PushButton { id: paste; visible: address.input.canPaste && !address.text; text: qsTr("Paste"); onClicked: address.input.paste() }
                    }
                    Label { visible: text; width: parent.width; text: root.message; color: Theme.danger; wrapMode: Text.Wrap }
                    Label {
                        width: parent.width; color: Theme.muted; size: Theme.small; wrapMode: Text.Wrap
                        text: qsTr("In Canvas: open its Calendar, then Calendar Feed. Hold the link there, copy its address, and paste it here. Who has the address can read the calendar, so keep it to yourself.")
                    }
                    Field { id: feedName; width: parent.width; placeholder: qsTr("A name, if you like"); onAccepted: input.focus = false }
                    Flow {
                        width: parent.width; spacing: 10
                        Repeater {
                            model: Theme.accents
                            Rectangle {
                                id: dye
                                required property int index
                                required property string modelData
                                width: 40; height: 40; color: modelData; border { width: feedForm.f.colour === index ? 4 : 0; color: Theme.text }
                                TapHandler { margin: 5; onTapped: root.feed = Object.assign({}, root.feed, { colour: dye.index }) }
                            }
                        }
                    }
                    Choice {
                        x: -18; width: parent.width + 36; title: qsTr("Remind me of each"); value: feedForm.f.remind; onChosen: v => root.feed = Object.assign({}, root.feed, { remind: v })
                        options: [[-1, qsTr("No")], [60, qsTr("1 h before")], [180, qsTr("3 h before")], [1440, qsTr("1 day before")], [2880, qsTr("2 days before")]]
                    }
                    PushButton { visible: feedForm.f.id !== ""; width: parent.width; danger: true; glyph: "trash"; text: qsTr("Follow it no longer"); onClicked: removing.open() }
                }
            }
        }
        // One event.
        Loader {
            id: formLoader
            anchors.fill: parent; active: root.editing !== null
            sourceComponent: Flickable {
                id: form
                function show(e) {
                    name.text = e.title; notes.text = e.notes;
                    startHour.value = parseInt(e.start); startMinute.value = parseInt(e.start.slice(3)); endHour.value = parseInt(e.end); endMinute.value = parseInt(e.end.slice(3));
                    hours.last = startHour.value * 60 + startMinute.value; contentY = 0;
                }
                function begin() { name.input.forceActiveFocus(); }
                function entered() {
                    const two = n => String(n).padStart(2, "0");
                    return { title: name.text, notes: notes.text, start: two(startHour.value) + ":" + two(startMinute.value), end: two(endHour.value) + ":" + two(endMinute.value) };
                }
                readonly property var e: root.editing || ({ allDay: false, days: 1, repeat: "", remind: -1, colour: 0, date: root.day, uid: "" })
                contentHeight: fields.height + 40; clip: true; boundsBehavior: Flickable.StopAtBounds
                Column {
                    id: fields
                    x: 18; y: 18; width: parent.width - 36; spacing: 16
                    Field { id: name; width: parent.width; placeholder: qsTr("What is it?"); onAccepted: input.focus = false }
                    Label { visible: text; width: parent.width; text: root.message; color: Theme.danger; wrapMode: Text.Wrap }
                    Flow {
                        width: parent.width; spacing: 10
                        Repeater {
                            model: Theme.accents
                            Rectangle {
                                id: swatch
                                required property int index
                                required property string modelData
                                width: 40; height: 40; color: modelData; border { width: form.e.colour === index ? 4 : 0; color: Theme.text }
                                TapHandler { margin: 5; onTapped: root.set({ colour: swatch.index }) }
                            }
                        }
                    }
                    Item {
                        width: parent.width; height: 44
                        Column {
                            width: parent.width
                            Label { width: parent.width; text: root.date(form.e.date).toLocaleDateString(Qt.locale(), "dddd, d MMMM yyyy") }
                            Label { width: parent.width; text: qsTr("Tap another day in the month to move it."); color: Theme.muted; size: Theme.small }
                        }
                    }
                    Item {
                        width: parent.width; height: 40
                        Label { height: 40; text: qsTr("All day") }
                        Toggle { anchors { right: parent.right; verticalCenter: parent.verticalCenter } checked: form.e.allDay; onToggled: on => root.set({ allDay: on }) }
                    }
                    Row {
                        id: hours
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
    Dialog {
        id: removing
        title: qsTr("Stop following %1?").arg(root.feed ? root.feed.shown || "" : "")
        Label { width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; text: qsTr("Its events go from here. The calendar itself stays as it is.") }
        Row {
            spacing: 10
            PushButton { text: qsTr("Cancel"); onClicked: removing.close() }
            PushButton { text: qsTr("Stop following"); danger: true; onClicked: { removing.close(); root.message = Calendar.unfollow(root.feed.id); root.view = "calendars"; } }
        }
    }
    Dialog {
        id: taking
        title: root.inFile > 0 ? root.inFile === 1 ? qsTr("Add 1 event to your calendar?") : qsTr("Add %1 events to your calendar?").arg(root.inFile) : qsTr("No events in this file")
        Label { width: parent.width; elide: Text.ElideMiddle; color: Theme.muted; text: root.file.split("/").pop() }
        Row {
            spacing: 10
            PushButton { text: root.inFile > 0 ? qsTr("Cancel") : qsTr("OK"); onClicked: taking.close() }
            PushButton { visible: root.inFile > 0; text: qsTr("Add"); primary: true; onClicked: { taking.close(); root.message = Calendar.take(root.file); if (root.message) root.view = "calendars"; } }
        }
    }
}
