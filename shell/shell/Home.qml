// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import org.kde.layershell as LayerShell
import EliOS.Ui
import EliOS.System
import "qrc:/qt/qml/EliOS/Ui/pages.mjs" as Pages
import "qrc:/qt/qml/EliOS/Apps/calc.mjs" as Calc
import "units.mjs" as Units
import "qrc:/qt/qml/EliOS/Shell/finding.mjs" as Finding
Window {
    id: root
    property bool searching: false
    property var menuApp: null
    property string opening: "" // the app that was tapped, until its window is there
    signal launch(string id)
    signal find(var row) // open what the search found
    readonly property color ink: Theme.text
    readonly property var dockApps: Config.dock.map(id => Applications.find(id)).filter(a => a.id !== undefined)
    readonly property var gridApps: {
        const shown = Applications.list.filter(a => !Config.homeHidden.includes(a.id));
        const placed = Config.homeOrder.map(id => shown.find(a => a.id === id)).filter(a => a);
        return placed.concat(shown.filter(a => !Config.homeOrder.includes(a.id)));
    }

    // Arranging. An app that is held is picked up: let go where it was, it shows its menu; carried elsewhere, it stays there.
    property var lifted: null
    property bool fromDock: false
    property bool moved: false
    property point start
    property point at
    property var place: null // where it would go: {dock, index, x, y, width, height}
    function lift(app, docked, point) {
        lifted = app; fromDock = docked; moved = false; start = at = point; place = null;
    }
    function carry(point) {
        if (!lifted) return;
        at = point;
        if (!moved && Math.hypot(point.x - start.x, point.y - start.y) < 24) return;
        moved = true; place = placeAt(point);
        const edge = point.x < 28 ? -1 : point.x > width - 28 ? 1 : 0;
        if (edge !== turning.step) { turning.step = edge; turning.running = edge !== 0; }
    }
    function placeAt(point) {
        if (point.y > dock.y - 10) {
            const others = dockApps.filter(a => a.id !== lifted.id);
            if (others.length >= 7) return null;
            // While it is carried the dock keeps its size, so the places are those of the apps that are there now.
            const n = Math.max(0, Math.min(others.length, Math.floor((point.x - dock.x - 14) / 84)));
            return {dock: true, index: n, x: dock.x + 14 + Math.min(n, Math.max(0, dockApps.length - 1)) * 84, y: dock.y + 4, width: 84, height: 84};
        }
        if (point.y < pages.y) return null;
        const w = (pages.width - 80) / pages.columns;
        const column = Math.max(0, Math.min(pages.columns - 1, Math.floor((point.x - 40) / w)));
        const row = Math.max(0, Math.min(pages.rows - 1, Math.floor((point.y - pages.y) / pages.rowHeight)));
        const n = Math.min(gridApps.length - 1, pages.currentIndex * pages.perPage + row * pages.columns + column);
        const here = n - pages.currentIndex * pages.perPage;
        if (here < 0) return null;
        return {dock: false, index: n, x: 40 + here % pages.columns * w, y: pages.y + Math.floor(here / pages.columns) * pages.rowHeight, width: w, height: pages.rowHeight - 6};
    }
    function drop() {
        const app = lifted, target = place, from = fromDock, was = moved;
        lifted = null; place = null; turning.running = false; turning.step = 0;
        if (!app) return;
        if (!was) { menuApp = app; return; }
        if (!target) return;
        const ids = Config.dock.filter(id => id !== app.id);
        if (target.dock) {
            // The dock may name apps that are not there now. They keep their places.
            const others = dockApps.filter(a => a.id !== app.id);
            const next = others[target.index];
            ids.splice(next ? ids.indexOf(next.id) : ids.length, 0, app.id);
            Config.dock = ids;
        } else if (from) {
            Config.dock = ids; // out of the dock; its place among the apps stays
        } else {
            const order = gridApps.map(a => a.id).filter(id => id !== app.id);
            order.splice(target.index, 0, app.id);
            Config.homeOrder = order;
        }
    }
    Timer { // at the edge of the screen: the next page
        id: turning
        property int step: 0
        interval: 700; repeat: true
        onTriggered: {
            const to = pages.currentIndex + step;
            if (to >= 0 && to < pages.count) { pages.currentIndex = to; root.place = root.placeAt(root.at); }
        }
    }
    function closeSearch() { searching = false; search.text = ""; menuApp = null; }
    function openSearch(text) { menuApp = null; searching = true; search.forceActiveFocus(); if (text) search.insert(search.length, text); }
    // Keys that came before the search had the keyboard. Without a search only a letter begins one.
    function typed(key) {
        if (key > " ") openSearch(key);
        else if (!searching) return;
        else if (key === "\r") search.accepted();
        else if (key === "\b") search.remove(search.length - 1, search.length);
        else if (key === " ") search.insert(search.length, key);
        else closeSearch();
    }
    function inDock(id) { return Config.dock.indexOf(id) >= 0; }

    visible: true
    color: Theme.background
    LayerShell.Window.scope: "elios-home"
    LayerShell.Window.layer: LayerShell.Window.LayerBottom
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: -1
    LayerShell.Window.keyboardInteractivity: searching ? LayerShell.Window.KeyboardInteractivityExclusive : LayerShell.Window.KeyboardInteractivityNone

    Shade { anchors.fill: parent; visible: Config.wallpaper !== "blank"; pattern: Theme.wallpapers.includes(Config.wallpaper) ? Config.wallpaper : "scan"; color: pattern === "dots" ? Theme.raised : Theme.surface }

    Item {
        id: header
        anchors { top: parent.top; topMargin: 28 + (root.searching ? 16 : 44); left: parent.left; right: parent.right; leftMargin: 56; rightMargin: 56 }
        height: root.searching ? 56 : 132
        Column {
            visible: !root.searching
            BigText { text: Clock.bigTime; block: 13; height: 106 }
            Label { text: Clock.longDate; size: Theme.title }
        }
        Today {
            opacity: root.searching ? 0 : 1; enabled: !root.searching
            anchors.right: parent.right; y: 76 - height
            width: Math.min(400, parent.width - 270)
            onLaunch: id => root.launch(id)
        }
        Rectangle {
            id: searchBox
            anchors.right: parent.right
            y: parent.height - height
            width: root.searching ? parent.width : 220; height: 48
            color: Theme.background; border { width: 1; color: root.searching ? Theme.accent : Theme.line }
            Label { x: 16; height: parent.height; text: ">"; color: Theme.accent; font.weight: Font.Bold }
            Label { x: 34; height: parent.height; text: qsTr("Search"); color: Theme.muted; visible: !search.text }
            TextInput {
                id: search
                enabled: root.searching
                anchors { fill: parent; leftMargin: 34; rightMargin: 56 }
                verticalAlignment: TextInput.AlignVCenter; clip: true
                color: Theme.text; font { family: Theme.face(Theme.body); pixelSize: Theme.snap(Theme.body) }
                // Return may come before the disk has answered. Then it waits for the answer.
                property bool waits: false
                onAccepted: { const row = Finding.chosen(results.model, results.currentIndex, results.picked); waits = (!row || row.kind === "word") && Finder.busy; if (row && !waits) root.find(row); }
                Connections { target: Finder; function onBusyChanged() { if (!Finder.busy && search.waits && root.searching) search.accepted(); } }
                onTextChanged: { results.currentIndex = 0; results.picked = waits = false; Finder.text = text; }
                Keys.onUpPressed: { results.picked = true; results.decrementCurrentIndex(); }
                Keys.onDownPressed: { results.picked = true; results.incrementCurrentIndex(); }
                Keys.onEscapePressed: root.closeSearch()
                TextTools {}
            }
            TapHandler { enabled: !root.searching; onTapped: root.openSearch("") }
            PushButton { visible: root.searching; anchors.right: parent.right; glyph: "close"; color: "transparent"; onClicked: root.closeSearch() }
        }
    }

    // Pages of apps, side by side.
    ListView {
        highlightResizeDuration: 0
        id: pages
        visible: !root.searching
        anchors { top: header.bottom; topMargin: 28; left: parent.left; right: parent.right; bottom: dots.top }
        orientation: ListView.Horizontal
        snapMode: ListView.SnapOneItem
        highlightRangeMode: ListView.StrictlyEnforceRange
        highlightMoveDuration: 180
        boundsBehavior: Flickable.StopAtBounds
        cacheBuffer: root.lifted ? width * 20 : 0 // the tile that is carried must live on when its page is turned
        interactive: !root.lifted
        readonly property int columns: Math.max(3, Math.floor((width - 80) / 150))
        readonly property int rows: Math.max(1, Math.floor(height / 126))
        readonly property int rowHeight: Math.min(136, Math.floor(height / rows))
        readonly property int perPage: columns * rows
        model: Math.max(1, Math.ceil(root.gridApps.length / perPage))
        delegate: Item {
            id: page
            required property int index
            width: pages.width; height: pages.height
            Grid {
                x: 40; columns: pages.columns
                Repeater {
                    model: root.gridApps.slice(page.index * pages.perPage, (page.index + 1) * pages.perPage)
                    AppTile {
                        required property var modelData
                        app: modelData; ink: root.ink; opening: root.opening === app.id
                        width: (pages.width - 80) / pages.columns; height: pages.rowHeight
                        faint: root.moved && root.lifted !== null && !root.fromDock && root.lifted.id === app.id
                        onOpened: root.launch(app.id)
                        onHeld: at => root.lift(app, false, at)
                        onCarried: at => root.carry(at)
                        onDropped: root.drop()
                    }
                }
            }
        }
    }
    Row {
        id: dots
        visible: !root.searching && pages.count > 1
        anchors { horizontalCenter: parent.horizontalCenter; bottom: dock.top; bottomMargin: 14 }
        height: 8; spacing: 8
        Repeater {
            model: pages.count
            Rectangle { required property int index; width: index === pages.currentIndex ? 20 : 8; height: 8; color: index === pages.currentIndex ? Theme.accent : Theme.line }
        }
    }

    Rectangle {
        id: dock
        visible: !root.searching && root.dockApps.length > 0
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 20 }
        width: dockRow.width + 28; height: 92
        color: Theme.surface
        Frame { title: qsTr("Dock"); color: Theme.muted }
        Row {
            id: dockRow
            anchors.centerIn: parent
            Repeater {
                model: root.dockApps
                AppTile {
                    required property var modelData
                    app: modelData; labelled: false; opening: root.opening === app.id; iconSize: 60; width: 84; height: 84
                    faint: root.moved && root.lifted !== null && root.fromDock && root.lifted.id === app.id
                    onOpened: root.launch(app.id)
                    onHeld: at => root.lift(app, true, at)
                    onCarried: at => root.carry(at)
                    onDropped: root.drop()
                }
            }
        }
    }

    ListView {
        highlightResizeDuration: 0
        id: results
        visible: root.searching
        anchors { top: header.bottom; topMargin: 8; left: header.left; right: header.right; bottom: parent.bottom }
        clip: true; spacing: 4
        property bool picked: false // with the arrows
        readonly property string sum: { const v = Calc.evaluate(Finding.written(search.text)); return v === null ? "" : Calc.format(v); }
        readonly property var measure: { const m = Units.convert(search.text); return m ? { text: Calc.format(m.value) + " " + m.unit, number: Calc.format(m.value) } : null; }
        readonly property var meaning: { // of one word, or of what "define ..." asks for
            const t = search.text.trim(), word = Meanings.asked(t) || (t.length > 2 && !/[\s\d]/.test(t) ? t : "");
            return root.searching && word ? Meanings.look(word) : null;
        }
        readonly property var events: { // read again when the calendar changes
            const today = new Date();
            return !root.searching || search.length < 2 || Calendar.serial < 0 ? [] : Calendar.find(search.text.trim(), Qt.formatDate(today, "yyyy-MM-dd"))
                .map(e => Object.assign({ when: new Date(e.day + "T12:00").toLocaleDateString(Qt.locale(), "ddd d MMM yyyy") + (e.time ? ", " + Theme.time(e.time) : "") }, e));
        }
        model: Finding.rows(search.text, Applications.search(search.text), Pages.settings, sum, events, Finder.found, measure, meaning)
        delegate: Row2 {
            required property var modelData
            required property int index
            chosen: Compositor.keyboard && search.text && ListView.isCurrentItem // what Return opens
            width: ListView.view.width
            title: modelData.name; detail: modelData.detail; glyph: modelData.glyph; pressable: true
            onClicked: root.find(modelData)
            AppIcon { readonly property var row: parent.parent; visible: row.modelData.kind === "app"; icon: visible ? row.modelData.icon : ""; name: row.modelData.name; size: 40; color: row.chosen ? Theme.inverse : Theme.accent }
        }
    }

    // Where the carried app would go, and the app under the finger. Only these move; nothing else is drawn again.
    Rectangle {
        visible: root.moved && root.place !== null
        x: root.place ? root.place.x : 0; y: root.place ? root.place.y : 0
        width: root.place ? root.place.width : 0; height: root.place ? root.place.height : 0
        color: "transparent"; border { width: 2; color: Theme.accent }
    }
    Rectangle {
        visible: root.moved && root.lifted !== null
        width: 88; height: 88
        x: Math.round(root.at.x - width / 2); y: Math.round(root.at.y - height - 6) // above the finger, to be seen
        color: Theme.accent
        AppIcon { anchors.centerIn: parent; icon: root.lifted ? root.lifted.icon : ""; name: root.lifted ? root.lifted.name : ""; size: 72; color: Theme.inverse }
    }

    Dialog {
        title: root.menuApp ? root.menuApp.name : ""
        visible: root.menuApp !== null
        onDismissed: root.menuApp = null
        PushButton {
            width: parent.width; text: qsTr("Open"); primary: true
            onClicked: { const id = root.menuApp.id; root.menuApp = null; root.launch(id); }
        }
        PushButton {
            readonly property bool docked: root.menuApp !== null && root.inDock(root.menuApp.id)
            width: parent.width
            enabled: docked || Config.dock.length < 7
            text: docked ? qsTr("Remove from dock") : enabled ? qsTr("Add to dock") : qsTr("The dock is full")
            onClicked: {
                const id = root.menuApp.id;
                Config.dock = docked ? Config.dock.filter(d => d !== id) : Config.dock.concat([id]);
                root.menuApp = null;
            }
        }
        PushButton {
            readonly property bool gone: root.menuApp !== null && Config.homeHidden.includes(root.menuApp.id)
            width: parent.width; text: gone ? qsTr("Show on the home screen") : qsTr("Hide from the home screen")
            onClicked: {
                const id = root.menuApp.id;
                Config.homeHidden = gone ? Config.homeHidden.filter(h => h !== id) : Config.homeHidden.concat([id]);
                root.menuApp = null;
            }
        }
        Label { width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; size: Theme.small; text: qsTr("Hold an app and move it to put it somewhere else, also into the dock. Hidden apps are still found by the search.") }
    }

    // Once, when EliOS starts: a tube warming up, a line that opens to the picture. It takes no touches and nothing waits
    // for it, and each step draws only what it uncovers.
    onFrameSwapped: if (tube.status === Loader.Ready) tube.item.running = true
    Loader {
        id: tube
        anchors.fill: parent; z: 10
        sourceComponent: Item {
            id: dark
            property real open: 0
            property alias running: warm.running
            Rectangle { width: parent.width; height: Math.round(parent.height * (1 - dark.open) / 2); color: "#000000" }
            Rectangle { width: parent.width; height: Math.round(parent.height * (1 - dark.open) / 2); anchors.bottom: parent.bottom; color: "#000000" }
            Repeater {
                model: 2
                Rectangle { required property int index; width: dark.width; height: 2; y: Math.round(dark.height * (index ? 1 + dark.open : 1 - dark.open) / 2) - 1; color: Theme.glow }
            }
            SequentialAnimation {
                id: warm
                PauseAnimation { duration: 120 }
                NumberAnimation { target: dark; property: "open"; to: 1; duration: 420; easing.type: Easing.InOutQuad }
                ScriptAction { script: tube.active = false }
            }
        }
    }
}
