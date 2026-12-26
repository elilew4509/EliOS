// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
// PDFs and EPUBs: those in Documents and Downloads, and one at a time, its pages below each other. Only the
// pages on the screen are in memory. Started with a file, it shows that one.
AppWindow {
    id: root
    readonly property bool reading: Document.state !== ""
    readonly property bool opened: Document.state === "open"
    readonly property string name: Document.book && Document.title ? Document.title : Document.file.split("/").pop().replace(/\.(pdf|epub|docx|pptx|xlsx)$/i, "")
    property var library: Arguments[0] ? [] : Document.library()
    property bool looking: false     // for a text
    property bool writing: false     // on the pages: marks.h
    property bool settling: false    // the pictures of the writing are not there yet
    onWritingChanged: { if (writing) stopLooking(); else { settling = true; settle.restart(); Marks.keep(); } }
    Timer { id: settle; interval: 700; onTriggered: root.settling = false }
    property bool night: false // in the screen's own colours
    readonly property string phosphor: Theme.hex(Theme.background) + "-" + Theme.hex(Theme.text)
    readonly property string colours: night ? phosphor : "0"
    property int match: -1
    readonly property var sizes: [70, 85, 100, 120, 145, 175, 210]
    function resize(by) {
        const at = sizes.reduce((best, s, i) => Math.abs(s - Config.bookSize) < Math.abs(sizes[best] - Config.bookSize) ? i : best, 0);
        const size = sizes[Math.max(0, Math.min(sizes.length - 1, at + by))];
        if (size === Config.bookSize) return;
        Config.bookSize = size; match = -1;
        Document.resize(size, view.page);
    }
    title: !reading ? qsTr("Reader") : looking ? "" : writing && Marks.problem ? Marks.problem : name
    canGoBack: looking || writing || (reading && !Arguments[0])
    onBack: () => {
        if (side.visible) { side.visible = false; return true; }
        if (air.visible) { air.close(); return true; }
        if (letters.visible) { letters.close(); return true; }
        if (handed.visible) { handed.close(); return true; }
        if (meaning.visible) { meaning.close(); return true; }
        if (looking) { stopLooking(); return true; }
        if (writing) { writing = false; return true; }
        if (!canGoBack) return false;
        leave(); return true;
    }
    onActiveChanged: if (!active) keep(); else if (!reading) library = Document.library()
    onClosing: keep()
    Component.onCompleted: if (Arguments[0]) Document.open(Arguments[0])
    scrolls: reading ? view : shelf
    onKey: event => {
        if (!opened || !view.count) return false;
        if (event.key === Qt.Key_Left) view.show(Math.max(0, view.page - 1), 0);
        else if (event.key === Qt.Key_Right) view.show(Math.min(view.count - 1, view.page + 1), 0);
        else return false;
        return true;
    }
    Shortcut { sequences: [StandardKey.Find]; enabled: root.opened && !root.writing; onActivated: { root.looking = true; words.input.forceActiveFocus(); } }
    actions: [
        Field {
            id: words
            visible: root.looking; width: Math.min(420, root.width - 330); placeholder: qsTr("Search in this document"); color: Theme.surface
            onAccepted: { input.focus = false; root.match = -1; Document.search(text); }
        },
        Label { visible: root.looking; height: Theme.touch; color: Theme.muted; text: Document.found.length ? (root.match + 1) + " / " + Document.found.length + (Document.searching ? "+" : "") : Document.searching ? qsTr("Searching") : words.text && !words.input.activeFocus ? qsTr("None") : "" },
        PushButton { visible: root.looking; enabled: Document.found.length > 0; glyph: "back"; onClicked: root.go(root.match - 1) },
        PushButton { visible: root.looking; enabled: Document.found.length > 0; glyph: "chevron-right"; onClicked: root.go(root.match + 1) },
        Label { visible: root.opened && !root.looking && !(root.writing && root.width < 480); height: Theme.touch; color: Theme.muted; text: qsTr("%1 of %2").arg(view.page + 1).arg(view.count) },
        PushButton { visible: root.writing; glyph: "undo"; enabled: Marks.canUndo; onClicked: Marks.undo() },
        PushButton { visible: root.writing; glyph: "redo"; enabled: Marks.canRedo; onClicked: Marks.redo() },
        PushButton { visible: root.writing; text: Marks.busy ? qsTr("Saving") : root.width < 480 ? qsTr("Save") : qsTr("Save as PDF"); enabled: !Marks.busy && Marks.pages.length > 0; onClicked: Marks.make(Document.shapes) },
        PushButton { visible: root.opened && !root.looking && !root.writing && Document.writable; glyph: "pen"; onClicked: { side.visible = false; root.writing = true; } Accessible.name: qsTr("Write on it") },
        PushButton { visible: root.opened && !root.looking && Document.book; text: "A-"; enabled: Config.bookSize > root.sizes[0]; onClicked: root.resize(-1); Accessible.name: qsTr("Smaller text") },
        PushButton { visible: root.opened && !root.looking && Document.book; text: "A+"; enabled: Config.bookSize < root.sizes[root.sizes.length - 1]; onClicked: root.resize(1); Accessible.name: qsTr("Larger text") },
        PushButton { visible: root.opened && !root.looking && !root.writing; glyph: "search"; onClicked: { root.looking = true; words.input.forceActiveFocus(); } },
        PushButton { visible: root.opened && !root.looking && !root.writing; glyph: root.night ? "sun" : "moon"; onClicked: root.night = !root.night },
        PushButton { visible: root.opened && !root.looking && !root.writing; glyph: "contents"; onClicked: side.visible = !side.visible }
    ]
    function keep() { if (opened) Document.remember(view.page); Marks.keep(); }
    function leave() { keep(); side.visible = false; writing = false; Marks.close(); Document.close(); library = Document.library(); }
    function stopLooking() { looking = false; words.text = ""; match = -1; Document.search(""); }
    function go(index) {
        const n = Document.found.length;
        match = (index % n + n) % n;
        const f = Document.found[match];
        view.show(f.page, f.y - 0.1);
    }
    Connections {
        target: Document
        function onChanged() { if (Document.writable) Marks.open(Document.file); if (root.opened && !view.count) view.arrange(); else if (!root.reading) view.clear(); }
        function onResized(page) { view.clear(); view.arrange(); view.show(page, 0); root.keep(); }
        function onSearched() { // to the first one from here on
            if (root.match < 0 && Document.found.length) {
                const at = Document.found.findIndex(f => f.page >= view.page);
                if (at >= 0 || !Document.searching) root.go(Math.max(0, at));
            }
        }
        function onWord(terms) { if (root.opened && !root.writing) meaning.ask(terms); }
        function onLinks(page, links) {
            const l = links.find(l => view.touched.x >= l.x - 0.01 && view.touched.x <= l.x + l.w + 0.01 && view.touched.y >= l.y - 0.005 && view.touched.y <= l.y + l.h + 0.005);
            if (l && page === view.touchedPage) view.show(l.page, 0);
        }
    }

    // The shelf.
    GridView {
        highlightFollowsCurrentItem: false
        id: shelf
        readonly property int columns: Math.max(3, Math.round(width / 170))
        anchors { fill: parent; leftMargin: 16; rightMargin: 4 }
        visible: !root.reading
        clip: true; cacheBuffer: 0; cellWidth: Math.floor(width / columns); cellHeight: Math.floor((cellWidth - 14) * 1.35) + 58
        model: root.library
        delegate: Item {
            id: book
            required property var modelData
            width: shelf.cellWidth; height: shelf.cellHeight
            Rectangle {
                id: front
                width: parent.width - 14; height: Math.floor(width * 1.35); color: Theme.surface
                Glyph { anchors.centerIn: parent; visible: !picture.shown; name: "book"; size: 40; color: Theme.muted }
                Image {
                    id: picture
                    readonly property bool shown: status === Image.Ready && implicitWidth > 1 // a dot stands for none
                    anchors.fill: parent; clip: true; cache: false; asynchronous: true; fillMode: Image.PreserveAspectCrop; verticalAlignment: Image.AlignTop
                    sourceSize.width: Math.round(front.width * Screen.devicePixelRatio)
                    source: "image://page/cover/" + root.phosphor + "/" + encodeURIComponent(book.modelData.path)
                }
                Rectangle { anchors.fill: parent; color: "transparent"; border { width: 1; color: Theme.line } }
                Rectangle { visible: book.modelData.pages > 1; y: parent.height - 5; height: 5; width: Math.round(parent.width * (book.modelData.page + 1) / book.modelData.pages); color: Theme.accent }
                Rectangle { anchors.fill: parent; visible: press.pressed; color: "transparent"; border { width: 4; color: Theme.accent } }
            }
            Label { y: front.height + 7; width: front.width; height: 40; verticalAlignment: Text.AlignTop; text: book.modelData.name; size: 14; wrapMode: Text.Wrap; maximumLineCount: 2 }
            TapHandler { id: press; gesturePolicy: TapHandler.DragThreshold; onTapped: Document.open(book.modelData.path) }
            Accessible.role: Accessible.Button
            Accessible.name: modelData.name
        }
    }
    Empty { visible: !root.reading && !root.library.length; glyph: "book"; title: qsTr("Nothing to read yet"); detail: qsTr("PDFs and EPUB books in Documents and Downloads show up here.") }
    Empty { visible: Document.state === "broken"; glyph: "book"; title: qsTr("This document can't be opened"); detail: qsTr("It is damaged, or neither a PDF nor an EPUB.") }
    Empty { visible: Document.state === "protected"; glyph: "lock"; title: qsTr("This book is copy-protected"); detail: qsTr("Only the shop's own app can open it. Many shops also sell books without protection.") }
    Column {
        visible: Document.state === "locked"
        anchors.horizontalCenter: parent.horizontalCenter; y: 60; width: 340; spacing: 14
        Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: qsTr("This document has a password"); size: Theme.title; font.weight: Font.Bold }
        Field { id: password; width: parent.width; secret: true; color: Theme.surface; placeholder: qsTr("Password"); onAccepted: { Document.unlock(text); text = ""; } }
        Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: Document.wrong ? qsTr("That is not the password.") : " "; color: Theme.danger }
        PushButton { width: parent.width; primary: true; text: qsTr("Open"); onClicked: { Document.unlock(password.text); password.text = ""; } }
    }

    // The pages. Their places are known from the start, so any page can be jumped to at once.
    Flickable {
        id: view
        readonly property int count: tops.length ? tops.length - 1 : 0
        property var tops: []            // of each page, at zoom 1 and without the gaps
        property real zoom: 1
        property real pinched: 1         // while two fingers are on it, the picture is only stretched
        readonly property real paper: Math.min(width, 900)
        readonly property real sheet: Math.round(paper * zoom)
        readonly property int gap: 10
        readonly property int page: count ? at(contentY + height * 0.4) : 0
        property point touched
        property int touchedPage: -1
        anchors { fill: parent; bottomMargin: root.writing ? tools.height : 0 }
        visible: root.opened
        clip: true; boundsBehavior: Flickable.StopAtBounds; interactive: !pinch.active && !root.writing
        contentWidth: Math.max(width, sheet); contentHeight: count ? tops[count] * sheet + count * gap : 0
        function topOf(p) { return tops[p] * sheet + p * gap; }
        function at(y) { // the page there
            let a = 0, b = count - 1;
            while (a < b) { const m = (a + b + 1) >> 1; if (topOf(m) <= y) a = m; else b = m - 1; }
            return a;
        }
        function arrange() {
            const t = [0];
            for (const s of Document.shapes) t.push(t[t.length - 1] + s);
            zoom = 1; tops = t; contentX = 0;
            show(Math.min(Document.remembered(Document.file), t.length - 2), 0);
        }
        function clear() { tops = []; contentY = 0; }
        function show(p, part) { contentY = Math.max(0, Math.min(contentHeight - height, topOf(p) + Math.max(0, part) * (tops[p + 1] - tops[p]) * sheet)); }
        function zoomTo(z, x, y) { // what is at x, y in the window stays there
            z = Math.max(1, Math.min(4, z));
            const p = at(contentY + y), inside = (contentY + y - topOf(p)) / sheet, across = (contentX + x - Math.max(0, (width - sheet) / 2)) / sheet;
            zoom = z;
            contentX = Math.max(0, Math.min(contentWidth - width, across * sheet + Math.max(0, (width - sheet) / 2) - x));
            contentY = Math.max(0, Math.min(contentHeight - height, topOf(p) + inside * sheet - y));
        }
        onWidthChanged: if (count) { const p = page; Qt.callLater(() => view.show(p, 0)); }
        onContentYChanged: settled.restart()
        onContentXChanged: settled.restart()
        onZoomChanged: settled.restart()
        Timer { id: settled; interval: 250; onTriggered: { view.keepPatch(); keeper.restart(); } }
        Timer { id: keeper; interval: 3000; onTriggered: root.keep() }
        // Zoomed in, what is on the screen is drawn again, sharp, once it stands still.
        property var patch: null
        function keepPatch() {
            if (zoom === 1) { patch = null; return; }
            const list = [];
            const d = Screen.devicePixelRatio, full = Math.round(sheet * d), left = Math.max(0, (width - sheet) / 2);
            for (let p = at(contentY); p < count && topOf(p) < contentY + height; p++) {
                const x = Math.max(0, Math.floor((contentX - left) * d)), y = Math.max(0, Math.floor((contentY - topOf(p)) * d));
                const w = Math.min(full, Math.ceil((contentX - left + width) * d)) - x, h = Math.min(Math.ceil((tops[p + 1] - tops[p]) * full), Math.ceil((contentY + height - topOf(p)) * d)) - y;
                if (w > 0 && h > 0) list.push({ page: p, full: full, x: x, y: y, w: w, h: h });
            }
            patch = list;
        }

        Repeater {
            model: 5 // as many as are ever on the screen; each takes every fifth page
            Rectangle {
                id: leaf
                required property int index
                readonly property int first: view.count ? view.at(view.contentY) : 0
                readonly property int page: first + ((index - first) % 5 + 5) % 5
                readonly property bool there: page < view.count
                readonly property bool near: there && y < view.contentY + view.height + 200 && y + height > view.contentY - 200
                readonly property var sharp: view.patch ? view.patch.find(p => p.page === page && p.full === Math.round(view.sheet * Screen.devicePixelRatio)) : undefined
                visible: near
                x: Math.max(0, Math.round((view.width - view.sheet) / 2)); y: there ? Math.round(view.topOf(page)) : 0
                width: view.sheet; height: there ? Math.round((view.tops[page + 1] - view.tops[page]) * view.sheet) : 0
                color: root.night ? Theme.background : "#ffffff"
                Image {
                    id: whole
                    anchors.fill: parent; cache: false; asynchronous: true; fillMode: Image.Stretch; retainWhileLoading: false
                    source: leaf.near ? "image://page/" + leaf.page + "/" + Math.round(view.paper * Screen.devicePixelRatio) + "/" + root.colours : ""
                }
                Image {
                    readonly property var part: leaf.sharp
                    visible: part !== undefined && status === Image.Ready
                    x: part ? part.x / Screen.devicePixelRatio : 0; y: part ? part.y / Screen.devicePixelRatio : 0
                    width: part ? part.w / Screen.devicePixelRatio : 0; height: part ? part.h / Screen.devicePixelRatio : 0
                    cache: false; asynchronous: true
                    source: part ? ["image://page", leaf.page, part.full, root.colours, part.x, part.y, part.w, part.h].join("/") : ""
                }
                // What is written on it: the same again.
                Image {
                    anchors.fill: parent; cache: false; asynchronous: true; visible: !root.writing && !sharpMarks.shown
                    source: leaf.near && !root.writing && Marks.pages.includes(leaf.page) ? ["image://marks", leaf.page, Math.round(view.paper * Screen.devicePixelRatio), Math.round(leaf.height / view.zoom * Screen.devicePixelRatio), root.colours, Marks.version].join("/") : ""
                }
                Image {
                    id: sharpMarks
                    readonly property var part: leaf.sharp
                    readonly property bool shown: part !== undefined && status === Image.Ready
                    visible: shown && !root.writing
                    x: part ? part.x / Screen.devicePixelRatio : 0; y: part ? part.y / Screen.devicePixelRatio : 0
                    width: part ? part.w / Screen.devicePixelRatio : 0; height: part ? part.h / Screen.devicePixelRatio : 0
                    cache: false; asynchronous: true
                    source: part && !root.writing && Marks.pages.includes(leaf.page) ? ["image://marks", leaf.page, part.full, 1, root.colours, Marks.version, part.x, part.y, part.w, part.h].join("/") : ""
                }
                Label { anchors.centerIn: parent; visible: whole.status === Image.Ready && whole.implicitWidth <= 1; text: qsTr("This page can't be shown."); color: "#777777" }
                Repeater {
                    model: root.looking && leaf.near ? Document.found.map((f, i) => ({ f: f, i: i })).filter(o => o.f.page === leaf.page) : []
                    Rectangle {
                        required property var modelData
                        x: modelData.f.x * leaf.width - 2; y: modelData.f.y * leaf.height - 2; width: modelData.f.w * leaf.width + 4; height: modelData.f.h * leaf.height + 4
                        color: "transparent"; border { width: modelData.i === root.match ? 3 : 1; color: Theme.accent }
                    }
                }
            }
        }
        TapHandler {
            id: finger
            function touch(x, y) { // where on which page
                const p = view.at(y);
                view.touchedPage = p;
                view.touched = Qt.point((x - Math.max(0, (view.width - view.sheet) / 2)) / view.sheet, (y - view.topOf(p)) / ((view.tops[p + 1] - view.tops[p]) * view.sheet));
            }
            onSingleTapped: point => { touch(point.position.x, point.position.y); Document.askLinks(view.touchedPage); }
            onLongPressed: if (view.count) { touch(finger.point.position.x, finger.point.position.y); Document.askWord(view.touchedPage, view.touched.x, view.touched.y); }
            onDoubleTapped: point => view.zoomTo(view.zoom > 1 ? 1 : 2, point.position.x - view.contentX, point.position.y - view.contentY)
        }
    }
    PinchHandler {
        id: pinch
        parent: view.parent; enabled: root.opened && !root.writing; target: null
        property real from: 1
        onActiveChanged: if (active) from = view.zoom
        onActiveScaleChanged: if (active) view.zoomTo(from * activeScale, centroid.position.x, centroid.position.y)
    }

    // Writing. The pages stand still under one finger; two move them.
    MarkPad {
        id: pad
        anchors.fill: view
        visible: root.opened && (root.writing || root.settling); enabled: root.writing
        tool: tools.tool; colour: tools.ink; thickness: tools.thickness
        ink: root.night ? Theme.text : "transparent"
        tops: view.tops; sheet: view.sheet; gap: view.gap
        origin: Qt.point(Math.max(0, Math.round((view.width - view.sheet) / 2)) - view.contentX, -view.contentY)
        onDragged: (dx, dy, factor, x, y) => {
            if (Math.abs(factor - 1) > 0.002) view.zoomTo(view.zoom * factor, x, y);
            view.contentX = Math.max(0, Math.min(view.contentWidth - view.width, view.contentX - dx));
            view.contentY = Math.max(0, Math.min(view.contentHeight - view.height, view.contentY - dy));
        }
        onTouched: (page, x, y) => letters.start(page, x, y)
    }
    InkBar {
        id: tools
        visible: root.writing
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        tools: ["pen", "marker", "text", "eraser"]
        colours: ["#1c2026", "#1f4fa8", "#c8412f", "#3f8f5b", "#e0b52c"]
        sizes: [1.8, 3, 5.5]
        Rectangle { width: parent.width; height: 1; color: Theme.line }
    }
    Dialog {
        id: letters
        property int page: 0
        property point place
        property var old: ({})
        function start(p, x, y) { old = Marks.textAt(p, x, y); page = p; place = old.text ? Qt.point(old.x, old.y) : Qt.point(x, y + 7); line.text = old.text || ""; open(); line.input.forceActiveFocus(); }
        function done() {
            Marks.write(page, place.x, place.y, line.text, old.text ? old.size : [18, 22, 30][tools.sizes.indexOf(tools.thickness)], old.text ? old.colour : tools.ink, old.text ? old.at : -1);
            close();
        }
        title: old.text ? qsTr("Change this text") : qsTr("Text for this place")
        Field { id: line; width: parent.width; placeholder: qsTr("Text"); onAccepted: letters.done() }
        PushButton { width: parent.width; primary: true; text: letters.old.text && !line.text ? qsTr("Remove") : qsTr("Done"); onClicked: letters.done() }
        PushButton { width: parent.width; text: qsTr("Cancel"); onClicked: letters.close() }
    }
    LookUp { id: meaning }
    Dialog {
        id: handed
        property string path: ""
        property string error: ""
        title: error ? qsTr("This did not work") : qsTr("Saved as a new PDF")
        Label { width: parent.width; wrapMode: Text.Wrap; text: handed.error || qsTr("%1, in %2. The original is unchanged.").arg(handed.path.split("/").pop()).arg(handed.path.split("/").slice(-2)[0]) }
        PushButton { visible: !handed.error; width: parent.width; glyph: "exchange"; text: air.title; onClicked: { handed.close(); air.begin([handed.path]); } }
        PushButton { width: parent.width; primary: true; text: qsTr("Done"); onClicked: handed.close() }
    }
    Connections { target: Marks; function onMade(path, error) { handed.path = path; handed.error = error; handed.open(); } }

    // Contents, and any page by its number.
    Rectangle {
        id: side
        visible: false
        anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
        width: Math.min(parent.width, 380); color: Theme.surface
        onVisibleChanged: if (!visible) number.input.focus = false
        MouseArea { anchors.fill: parent }
        Field { id: number; x: 16; y: 12; width: parent.width - 110; placeholder: qsTr("Go to page"); input.inputMethodHints: Qt.ImhDigitsOnly; input.validator: IntValidator { bottom: 1; top: Math.max(1, view.count) } onAccepted: side.jump() }
        PushButton { anchors { right: parent.right; rightMargin: 16 } y: 12; text: qsTr("Go"); primary: true; onClicked: side.jump() }
        function jump() { const p = parseInt(number.text); if (p >= 1 && p <= view.count) { view.show(p - 1, 0); number.text = ""; visible = false; } }
        ListView {
            highlightFollowsCurrentItem: false
            id: chapters
            anchors { fill: parent; topMargin: 72; bottomMargin: 72; leftMargin: 8; rightMargin: 8 }
            clip: true; model: side.visible ? Document.outline : []
            delegate: Rectangle {
                id: chapter
                required property var modelData
                width: chapters.width; height: 48; color: tap.pressed ? Theme.pressed : Theme.surface
                Label { x: 14 + 18 * chapter.modelData.level; anchors.verticalCenter: parent.verticalCenter; width: parent.width - x - 56; text: chapter.modelData.title; font.weight: chapter.modelData.level ? Font.Normal : Font.Bold }
                Label { anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } text: chapter.modelData.page >= 0 ? chapter.modelData.page + 1 : ""; color: Theme.muted; size: 14 }
                TapHandler { id: tap; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: if (chapter.modelData.page >= 0) { view.show(chapter.modelData.page, 0); side.visible = false; } }
            }
        }
        Label { visible: !chapters.count; anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: 110 } text: qsTr("This document has no table of contents."); color: Theme.muted }
        PushButton { anchors { bottom: parent.bottom; bottomMargin: 12 } x: 16; width: parent.width - 32; glyph: "exchange"; text: air.title; onClicked: { side.visible = false; air.begin([Document.file]); } }
    }
    OverWifi { id: air }
}
