// SPDX-License-Identifier: GPL-2.0-or-later
import QtCore
import QtQuick
import QtQuick.Window
import QtWebEngine
import EliOS.Ui
import EliOS.System
import "sites.mjs" as Sites
// The browser; or one site as an app (StartApp), which has the whole window as long as it stays on its own pages.
Window {
    id: root
    readonly property var site: Sites.apps[StartApp] || (/^https:/.test(StartApp) ? { title: Sites.hostOf(StartApp), home: StartApp, sites: [Sites.hostOf(StartApp).replace(/^www\./, "")] } : null)
    property var pages: []
    property int current: -1
    readonly property Page page: pages[current] || null
    property bool filled: false // a video has the whole screen
    // Away from its own pages, as for logging in, an app shows where it is.
    readonly property bool bar: !filled && (site ? page !== null && page.address !== "" && !Sites.belongs(page.address, homes) || pages.length > 1 : true)
    readonly property var homes: site ? site.sites.concat(store.school ? [Sites.hostOf(store.school)] : []) : []
    readonly property bool finding: StartApp === "canvas" && !store.school
    title: page && page.name ? page.name : site ? site.title : qsTr("Browser")
    visible: true; width: 1024; height: 740; color: Theme.background
    visibility: filled ? Window.FullScreen : Window.AutomaticVisibility

    Settings { id: store; property string school; property string marks: "[]"; property bool dark: false; property bool told: false
        property string visited: "[]"; property string open: "" }
    readonly property var marks: JSON.parse(store.marks || "[]")
    function mark(address, title) {
        const rest = marks.filter(m => m.address !== address);
        store.marks = JSON.stringify(rest.length === marks.length ? marks.concat([{ address: address, title: title || address }]) : rest);
    }

    WebEngineProfilePrototype { id: kept; storageName: "web"; httpCacheMaximumSize: 60 * 1024 * 1024; persistentPermissionsPolicy: WebEngineProfile.PersistentPermissionsPolicy.AskEveryTime }
    property WebEngineProfile profile: null // there once the prototype is complete
    Connections {
        target: root.profile
        function onDownloadRequested(download) {
            download.downloadDirectory = StandardPaths.writableLocation(StandardPaths.HomeLocation).toString().replace("file://", "") + "/Downloads";
            download.accept();
            notice.show(qsTr("Downloading %1").arg(download.downloadFileName), 0);
            download.stateChanged.connect(() => {
                if (download.state === WebEngineDownloadRequest.DownloadCompleted) notice.visible = false; // the shell says it, and can open it
                else if (download.state === WebEngineDownloadRequest.DownloadInterrupted) notice.show(qsTr("%1 did not arrive: %2").arg(download.downloadFileName).arg(download.interruptReasonString), 8000);
            });
        }
    }
    Component.onCompleted: {
        profile = kept.instance();
        // Some sites turn away engines that they don't know by name. This is Chromium, and says so.
        profile.httpUserAgent = profile.httpUserAgent.replace(/QtWebEngine\/\S+ /, "");
        if (site && site.tablet) {
            profile.httpUserAgent = profile.httpUserAgent.replace(/\([^)]*\)/, "(Linux; Android 10; K)"); // as Chrome writes it on all of them
            profile.clientHints.platform = "Android";
        }
        profile.userScripts.collection = ["video.js"].concat(site && site.script ? [site.script] : []).map(name =>
            ({ name: name, sourceUrl: Qt.resolvedUrl(name), injectionPoint: WebEngineScript.DocumentCreation, worldId: WebEngineScript.MainWorld, runsOnSubFrames: true }));
        if (finding && StartAddress)
            store.school = Sites.canvasHome(StartAddress);
        if (!finding)
            begin();
    }
    Connections { target: Doorbell; function onVisited(address) { root.visit(address); } }
    function visit(address) { // from another app, while this one is open
        if (finding) store.school = Sites.canvasHome(address);
        overview.visible = false;
        const old = pages.findIndex(p => p.address === address);
        if (old >= 0) current = old;
        else if (pages.length < 8 || !page) add(address);
        else page.url = address;
    }
    function begin() {
        const was = Sites.open(store.open), again = was.pages.length > 0 && was.tries < 2;
        if (again && !(site && StartAddress)) reopen(was);
        if (StartAddress) add(StartAddress);
        else if (site && !pages.length) add(StartApp === "canvas" ? store.school : site.home);
        remembers = true; soon.restart();
    }
    // Memory is short, so the browser is the first to be ended when it isn't seen. What was open comes back. An app comes back only
    // then, and not when it was closed. Should one of the pages be the reason for the end, there is no third time (tries).
    property bool remembers: false
    property int tries: 0
    Timer { running: root.tries > 0; interval: 20000; onTriggered: root.tries = 0 }
    function reopen(was) {
        tries = was.tries + 1;
        store.open = JSON.stringify({ pages: was.pages, current: was.current, tries: tries }); store.sync();
        for (const p of was.pages) add("", null, p);
        current = Math.min(was.current, pages.length - 1);
    }
    readonly property string isOpen: JSON.stringify({ pages: pages.map(p => ({ address: p.address, title: p.name })), current: current, tries: tries })
    onIsOpenChanged: if (remembers) soon.restart()
    Timer { id: soon; interval: 700; onTriggered: store.open = root.isOpen }
    onClosing: if (site) { soon.stop(); remembers = false; store.open = ""; store.sync(); }
    readonly property var seen: JSON.parse(store.visited || "[]")

    // What is heard here, for the shell (doorbell.h): a page counts once it was heard for three seconds, so no chime does.
    // Paused, it is remembered for ten minutes.
    property Page heard: null
    readonly property Page sounding: pages.find(p => p.recentlyAudible) || null
    Timer { running: root.sounding !== null && root.sounding !== root.heard; interval: 3000; onTriggered: root.heard = root.sounding }
    Timer { running: root.heard !== null && root.sounding === null; interval: 600000; onTriggered: root.heard = null }
    readonly property string sound: !heard ? "{}" : JSON.stringify({ state: sounding === heard ? "Playing" : "Paused", title: heard.name.slice(0, 200), from: site ? site.title : Sites.hostOf(heard.address) })
    onSoundChanged: { Doorbell.tell(sound); rank.restart(); }
    Shown { id: shown; window: root; onChanged: rank.restart() }
    Timer { id: rank; interval: 400; onTriggered: Doorbell.spare(shown.on, root.heard !== null && root.sounding === root.heard) } // after the compositor
    Connections {
        target: Doorbell
        function onAsked(command) { if (root.heard) root.heard.steer(command === "Play" || command === "PlayPause" && root.sounding !== root.heard); }
    }

    // The screen stays on for a video. The compositor then also asks for half the resolution (compositor/apps.c, apps_detail).
    Awake { on: root.page !== null && root.page.showing }
    Component { id: maker; Page { } }
    function add(address, request, before) {
        const made = maker.createObject(sheet, { profile: profile, darkens: Qt.binding(() => store.dark), grown: !!request, later: before ? before.address : "", laterTitle: before ? before.title : "" });
        made.anchors.fill = sheet;
        made.visible = Qt.binding(() => root.page === made && !overview.visible);
        made.opens.connect(r => { if (root.pages.length < 8) root.add("", r); else notice.show(qsTr("Close a page first"), 4000); });
        made.fills.connect(on => root.filled = on);
        made.asksFile.connect(r => picker.ask(r));
        made.asks.connect(r => question.ask(r));
        made.logsIn.connect(r => login.ask(r));
        made.prints.connect(() => { if (root.page === made) printing.open(); }); // "Print" on a page
        made.saved.connect((path, well) => { if (well) notice.visible = false; else notice.show(qsTr("The page could not be saved"), 8000); }); // the shell says it, as with a download
        made.holds.connect(r => { if (r.linkUrl.toString() || r.mediaUrl.toString() && r.mediaType === ContextMenuRequest.MediaTypeImage || r.selectedText || r.isContentEditable) held.ask(r); else more.open(); });
        if (!site) made.loadingChanged.connect(info => {
            if (info.status === WebEngineView.LoadSucceededStatus) store.visited = JSON.stringify(Sites.visited(seen, made.url.toString(), made.title));
        });
        made.windowCloseRequested.connect(() => root.close1(made));
        pages = pages.concat([made]);
        if (!before) current = pages.length - 1;
        if (request) request.openIn(made);
        else if (address) made.url = address;
    }
    function keepPage() {
        notice.show(qsTr("Saving..."), 0);
        const from = page, size = Shelf.letter ? WebEngineView.Letter : WebEngineView.A4;
        // The engine leaves no margin, unless the page asks for one. In a sheet of its own this passes a site's rules for styles.
        from.runJavaScript("{ const s = new CSSStyleSheet; s.insertRule('@page { margin: 14mm }'); document.adoptedStyleSheets = [s, ...document.adoptedStyleSheets]; }",
            () => from.printToPdf(Shelf.place(from.title || Sites.hostOf(from.address)), size));
    }
    // Without the bar there is no button for this menu; so it is said once.
    readonly property bool quiet: site !== null && !bar && !filled && page !== null && !page.loading && !page.failed
    onQuietChanged: if (quiet && !store.told) { store.told = true; notice.show(qsTr("Hold a finger on an empty place for more: find, save as PDF, size"), 9000); }
    function close1(which) {
        const at = pages.indexOf(which);
        if (at < 0) return;
        filled = false;
        pages = pages.filter(p => p !== which);
        current = Math.min(at > 0 && at <= current ? current - 1 : current, pages.length - 1);
        which.destroy();
        if (!pages.length && site) begin();
    }
    function back() {
        if (overview.visible) { overview.visible = false; return; }
        if (seek.visible) { seek.end(); return; }
        for (const d of [picker, question, login, held, more, printing]) if (d.visible) { d.close(); d.dismissed(); return; }
        if (filled) { page.fullScreenCancelled(); filled = false; return; }
        if (!page) return;
        page.failed = "";
        if (page.canGoBack) page.goBack();
        else if (page.grown) close1(page);
        else if (!site) close1(page);
    }
    Shortcut { sequences: ["Back", "Alt+Left"]; onActivated: root.back() }
    Shortcut { sequences: ["Ctrl+R", "F5"]; onActivated: if (root.page) root.page.reload() }
    Shortcut { sequence: "Ctrl+F"; enabled: root.page !== null; onActivated: seek.begin() }
    Shortcut { sequence: "Ctrl+L"; enabled: !root.site; onActivated: { where.input.forceActiveFocus(); where.input.selectAll(); } }
    Shortcut { sequence: "Ctrl+T"; enabled: !root.site; onActivated: root.current = -1 }
    Shortcut { sequence: "Ctrl+W"; onActivated: if (root.page) root.close1(root.page) }

    // ---- where it is
    Item {
        id: top1
        visible: root.bar; width: parent.width; height: visible ? 60 : 0
        Row {
            id: left1
            x: 10; anchors.verticalCenter: parent.verticalCenter; spacing: 6
            PushButton { glyph: "back"; enabled: root.page !== null; onClicked: root.back() }
        }
        Field {
            id: where
            visible: !root.site
            anchors { left: left1.right; leftMargin: 8; right: right1.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
            placeholder: qsTr("Search, or type an address")
            input.inputMethodHints: Qt.ImhUrlCharactersOnly | Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
            readonly property string address: root.page ? root.page.address : ""
            onAddressChanged: if (!input.activeFocus) show()
            function show() { text = input.activeFocus ? address : address.replace(/^https:\/\/(www\.)?/, "").replace(/\/$/, ""); input.cursorPosition = 0; }
            input.onActiveFocusChanged: { show(); if (input.activeFocus) input.selectAll(); }
            onAccepted: root.go(text)
        }
        Label { // an app's: the whole name of the place, which is what counts when a password is asked for
            visible: root.site !== null
            anchors { left: left1.right; leftMargin: 14; right: right1.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
            text: root.page ? (root.page.address.startsWith("https:") ? "" : qsTr("Not encrypted: ")) + Sites.hostOf(root.page.address) : ""
        }
        Row {
            id: right1
            anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } spacing: 6
            PushButton { visible: root.page !== null; glyph: root.page && root.page.loading ? "close" : "repeat"; onClicked: root.page.loading ? root.page.stop() : root.page.reload() }
            PushButton { visible: root.pages.length > 0; text: root.pages.length; onClicked: overview.visible = !overview.visible }
            PushButton { visible: root.page !== null; glyph: "more"; onClicked: more.open() }
        }
        Rectangle { y: 56; width: parent.width; height: 1; color: Theme.line }
        Rectangle { y: 55; height: 3; width: root.page && root.page.loading ? parent.width * root.page.loadProgress / 100 : 0; color: Theme.accent }
    }
    function go(text) {
        const address = Sites.meant(text, "https://duckduckgo.com/?q=%s");
        if (!address) return;
        where.input.focus = false;
        if (page) { page.url = address; page.forceActiveFocus(); } else add(address);
    }
    Column { // pages that may be meant
        z: 8; anchors { top: top1.bottom; left: top1.left; right: top1.right }
        readonly property bool typed: where.visible && where.input.activeFocus && where.text !== where.address && where.text.trim().length > 1
        Repeater {
            model: parent.typed ? Sites.suggested(root.marks, root.seen, where.text, 5) : []
            Row2 {
                required property var modelData
                title: modelData.title; detail: modelData.address.replace(/^https:\/\/(www\.)?/, "").slice(0, 90); chevron: true
                onClicked: root.go(modelData.address)
                Rectangle { width: parent.width; height: 1; anchors.bottom: parent.bottom; color: Theme.line }
            }
        }
    }
    // ---- what is looked for in the page
    Item {
        id: seek
        property Page sought: null
        function begin() { overview.visible = false; visible = true; sought = root.page; sought.runJavaScript("getSelection()?.empty()"); needle.input.forceActiveFocus(); needle.input.selectAll(); if (needle.text) look(false); }
        function end() { visible = false; if (sought) { sought.findText(""); sought.matches = sought.match = 0; } sought = null; }
        function look(back) { if (sought) { if (back) sought.findText(needle.text, WebEngineView.FindBackward); else sought.findText(needle.text); } }
        visible: false; anchors.top: top1.bottom; width: parent.width; height: visible ? 60 : 0
        Connections { target: root; function onPageChanged() { if (seek.visible) seek.end(); } function onFilledChanged() { if (seek.visible) seek.end(); } }
        Field { id: needle; anchors { left: parent.left; leftMargin: 10; right: found.left; rightMargin: 8; verticalCenter: parent.verticalCenter } placeholder: qsTr("Find in this page"); onTextChanged: if (seek.visible) calm.restart(); onAccepted: if (calm.running) calm.fresh(); else seek.look(false) }
        // Not with every letter: the engine would go on from where the last one was found. Nor from where a finger was last (begin).
        Timer { id: calm; interval: 350; onTriggered: fresh(); function fresh() { stop(); if (seek.sought) { seek.sought.findText(""); seek.look(false); } } }
        Row {
            id: found
            anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter } spacing: 6
            Label { height: Theme.touch; color: Theme.muted; text: !needle.text || !seek.sought ? "" : seek.sought.matches ? seek.sought.match + " / " + seek.sought.matches : qsTr("None") }
            PushButton { glyph: "back"; enabled: seek.sought !== null && seek.sought.matches > 0; onClicked: seek.look(true); Accessible.name: qsTr("The one before") }
            PushButton { glyph: "chevron-right"; enabled: seek.sought !== null && seek.sought.matches > 0; onClicked: seek.look(false); Accessible.name: qsTr("The next one") }
            PushButton { glyph: "close"; onClicked: seek.end() }
        }
        Rectangle { y: 59; width: parent.width; height: 1; color: Theme.line }
    }
    Item { id: sheet; anchors { top: seek.bottom; left: parent.left; right: parent.right; bottom: parent.bottom } }

    // ---- the browser's own first page
    Flickable {
        anchors { fill: sheet; margins: 16 }
        visible: !root.site && root.page === null && !overview.visible
        contentHeight: own.height; clip: true; boundsBehavior: Flickable.StopAtBounds
        Column {
            id: own
            width: parent.width; spacing: 8
            Label { visible: root.marks.length === 0; width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; text: qsTr("Pages that you keep will be here. Open one, then More, Keep this page.") }
            Repeater {
                model: root.marks
                Row2 {
                    required property var modelData
                    title: modelData.title; detail: Sites.hostOf(modelData.address); chevron: true
                    onClicked: root.add(modelData.address)
                }
            }
            Item {
                visible: root.seen.length > 0; width: parent.width; height: 60
                Label { x: 4; height: 60; color: Theme.muted; text: qsTr("Visited lately") }
                PushButton { anchors { right: parent.right; verticalCenter: parent.verticalCenter } text: qsTr("Forget them"); onClicked: store.visited = "[]" }
            }
            Repeater {
                model: root.seen.filter(v => !root.marks.some(m => m.address === v.address)).slice(0, 12)
                Row2 {
                    required property var modelData
                    title: modelData.title; detail: Sites.hostOf(modelData.address); chevron: true
                    onClicked: root.add(modelData.address)
                }
            }
        }
    }
    // ---- Canvas: which school
    Column {
        visible: root.finding
        anchors { top: parent.top; topMargin: 24; horizontalCenter: parent.horizontalCenter }
        width: Math.min(parent.width - 40, 640); spacing: 10
        Label { text: qsTr("Which school?"); size: Theme.heading }
        Field { id: school; width: parent.width; placeholder: qsTr("Its name, or its Canvas address"); onTextChanged: { schools.found = []; ask.restart(); } onAccepted: { const home = /\./.test(text) ? Sites.canvasHome(text) : ""; if (home) schools.choose(home); else schools.look(); } }
        Timer { id: ask; interval: 600; onTriggered: if (school.text.trim().length > 2 && !/\./.test(school.text)) schools.look() }
        QtObject {
            id: schools
            property var found: []
            property string problem: ""
            property int asked: 0
            function choose(home) { store.school = home; Qt.inputMethod.hide(); root.begin(); }
            function look() { // the same list that Canvas's own apps use
                const number = ++asked, request = new XMLHttpRequest();
                problem = "";
                request.onreadystatechange = () => {
                    if (request.readyState !== XMLHttpRequest.DONE || number !== asked) return;
                    let list = null;
                    try { list = JSON.parse(request.responseText); } catch (e) { }
                    if (request.status !== 200 || !Array.isArray(list)) { problem = qsTr("The list of schools can't be reached. Check the Wi-Fi, or type the address, such as school.instructure.com."); return; }
                    found = list.filter(s => s && typeof s.name === "string" && Sites.canvasHome(String(s.domain))).slice(0, 20);
                    if (!found.length) problem = qsTr("No school of this name. Try fewer words, or type its address.");
                };
                request.open("GET", "https://canvas.instructure.com/api/v1/accounts/search?per_page=20&name=" + encodeURIComponent(school.text.trim()));
                request.send();
            }
        }
        Label { visible: text; width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; text: schools.problem || (schools.found.length ? "" : qsTr("What you type is sent to Canvas to look for the school.")) }
        ListView {
            highlightFollowsCurrentItem: false
            width: parent.width; height: Math.min(contentHeight, root.height - y - 40); clip: true; spacing: 6
            model: schools.found
            delegate: Row2 { required property var modelData; width: ListView.view.width; title: modelData.name; detail: modelData.domain; chevron: true; onClicked: schools.choose(Sites.canvasHome(modelData.domain)) }
        }
    }
    // ---- all open pages
    ListView {
        highlightFollowsCurrentItem: false
        id: overview
        anchors { fill: sheet; margins: 16 }
        visible: false; clip: true; spacing: 8; model: root.pages
        header: Item { width: overview.width; height: root.site ? 0 : 60; visible: !root.site; PushButton { glyph: "plus"; text: qsTr("New page"); onClicked: { overview.visible = false; root.current = -1; } } }
        delegate: Row2 {
            required property var modelData
            required property int index
            width: overview.width; title: modelData.name; detail: Sites.hostOf(modelData.address); chosen: index === root.current; pressable: true
            onClicked: { root.current = index; overview.visible = false; }
            PushButton { glyph: "close"; onClicked: { root.close1(modelData); if (!root.pages.length) overview.visible = false; } }
        }
    }

    // ---- questions
    Dialog {
        id: more
        title: root.page ? Sites.hostOf(root.page.url.toString()) : ""
        readonly property bool known: root.page !== null && root.marks.some(m => m.address === root.page.url.toString())
        PushButton { visible: !root.site; width: parent.width; text: more.known ? qsTr("Don't keep this page") : qsTr("Keep this page"); onClicked: { root.mark(root.page.url.toString(), root.page.title); more.close(); } }
        Row {
            width: parent.width; spacing: 8
            PushButton { width: (parent.width - 8) / 2; glyph: "search"; text: qsTr("Find in it"); onClicked: { more.close(); seek.begin(); } }
            PushButton { width: (parent.width - 8) / 2; glyph: "book"; text: qsTr("Save as PDF"); onClicked: { more.close(); root.keepPage(); } }
        }
        PushButton { visible: !root.bar; width: parent.width; glyph: "repeat"; text: qsTr("Load it again"); onClicked: { more.close(); root.page.reload(); } }
        Row {
            spacing: 8
            Label { height: Theme.touch; text: root.page ? qsTr("Size %1%").arg(Math.round(root.page.zoomFactor * 100)) : ""; width: 120 }
            PushButton { text: "-"; onClicked: root.page.zoomFactor = Math.max(0.5, root.page.zoomFactor - 0.1) }
            PushButton { text: "+"; onClicked: root.page.zoomFactor = Math.min(3, root.page.zoomFactor + 0.1) }
        }
        Item {
            width: parent.width; height: 40
            Label { height: 40; text: qsTr("Darken bright pages") }
            Toggle { anchors { right: parent.right; verticalCenter: parent.verticalCenter } checked: store.dark; onToggled: on => store.dark = on }
        }
        PushButton { visible: StartApp === "canvas"; width: parent.width; text: qsTr("Another school"); onClicked: { more.close(); while (root.pages.length) { const p = root.pages[0]; root.pages = root.pages.slice(1); p.destroy(); } root.current = -1; store.school = ""; } }
        PushButton { width: parent.width; text: qsTr("Close this page"); onClicked: { more.close(); root.close1(root.page); } }
    }
    LookUp { id: meaning; cards: false } // the sandbox has no notes
    Dialog {
        id: held
        property var request: null
        function ask(r) { request = r; title = r.linkUrl.toString() ? Sites.hostOf(r.linkUrl.toString()) : r.selectedText ? qsTr("Selected text") : qsTr("Here"); open(); }
        component Choice1: PushButton { width: parent.width }
        Choice1 { visible: held.request !== null && /^https?:/.test(held.request.linkUrl); text: qsTr("Open as a new page"); onClicked: { held.close(); if (root.pages.length < 8) root.add(held.request.linkUrl.toString()); } }
        Choice1 { visible: held.request !== null && /^https?:/.test(held.request.linkUrl); text: qsTr("Copy the address"); onClicked: { held.close(); root.page.triggerWebAction(WebEngineView.CopyLinkToClipboard); } }
        Choice1 { visible: held.request !== null && held.request.mediaType === ContextMenuRequest.MediaTypeImage; text: qsTr("Save the picture"); onClicked: { held.close(); root.page.triggerWebAction(WebEngineView.DownloadImageToDisk); } }
        Choice1 {
            readonly property string word: { const w = held.request ? held.request.selectedText.trim() : ""; return w.length < 60 && !/[\n\d]/.test(w) && Meanings.look(w).word !== undefined ? w : ""; }
            visible: word !== ""; text: qsTr("Look up"); onClicked: { const w = word; held.close(); meaning.ask([w]); }
        }
        Choice1 { visible: held.request !== null && held.request.selectedText !== ""; text: qsTr("Copy"); onClicked: { held.close(); root.page.triggerWebAction(WebEngineView.Copy); } }
        Choice1 { visible: !root.bar; text: qsTr("More for this page"); onClicked: { held.close(); more.open(); } }
        Choice1 { visible: held.request !== null && held.request.isContentEditable; text: qsTr("Paste"); onClicked: { held.close(); root.page.triggerWebAction(WebEngineView.Paste); } }
    }
    Dialog { // alert, confirm, prompt, and "leave this page?"
        id: question
        property var request: null
        readonly property int kind: request ? request.type : JavaScriptDialogRequest.DialogTypeAlert
        function ask(r) { request = r; title = Sites.hostOf(r.securityOrigin.toString()); answer.text = r.defaultText; open(); }
        function done(yes) { const r = request; request = null; close(); if (r) { if (yes) r.dialogAccept(answer.text); else r.dialogReject(); } }
        onDismissed: done(false)
        Label { width: parent.width; wrapMode: Text.Wrap; maximumLineCount: 12; textFormat: Text.PlainText; text: question.kind === JavaScriptDialogRequest.DialogTypeBeforeUnload ? qsTr("Leave this page? What you typed may be lost.") : question.request ? question.request.message : "" }
        Field { id: answer; width: parent.width; visible: question.kind === JavaScriptDialogRequest.DialogTypePrompt; onAccepted: question.done(true) }
        Row {
            spacing: 8
            PushButton { text: question.kind === JavaScriptDialogRequest.DialogTypeBeforeUnload ? qsTr("Leave") : qsTr("OK"); primary: true; onClicked: question.done(true) }
            PushButton { visible: question.kind !== JavaScriptDialogRequest.DialogTypeAlert; text: qsTr("Cancel"); onClicked: question.done(false) }
        }
    }
    Dialog { // a site that asks before it shows anything (HTTP authentication)
        id: login
        property var request: null
        function ask(r) { request = r; title = qsTr("%1 wants a name and a password").arg(Sites.hostOf(r.url.toString())); user.text = pass.text = ""; open(); }
        function done(yes) { const r = request; request = null; close(); if (r) { if (yes) r.dialogAccept(user.text, pass.text); else r.dialogReject(); } pass.text = ""; }
        onDismissed: done(false)
        Field { id: user; width: parent.width; placeholder: qsTr("Name"); onAccepted: pass.input.forceActiveFocus() }
        Field { id: pass; width: parent.width; placeholder: qsTr("Password"); secret: true; onAccepted: login.done(true) }
        PushButton { text: qsTr("Log in"); primary: true; onClicked: login.done(true) }
    }
    Dialog {
        id: printing
        title: root.page ? Sites.hostOf(root.page.address) : ""
        Label { width: parent.width; wrapMode: Text.Wrap; text: qsTr("This page wants to print. EliOS can save it as a PDF, in Downloads.") }
        PushButton { width: parent.width; glyph: "book"; text: qsTr("Save as PDF"); primary: true; onClicked: { printing.close(); root.keepPage(); } }
        PushButton { width: parent.width; text: qsTr("Cancel"); onClicked: printing.close() }
    }
    Picker { id: picker; anchors.fill: parent; z: 11 }

    Rectangle {
        id: notice
        function show(text, time) { words.text = text; visible = true; away.stop(); if (time) { away.interval = time; away.start(); } }
        visible: false; z: 9; color: Theme.surface
        anchors { bottom: parent.bottom; bottomMargin: 20; horizontalCenter: parent.horizontalCenter }
        width: Math.min(parent.width - 40, words.implicitWidth + 40); height: 52
        Frame { color: Theme.muted }
        Label { id: words; anchors.centerIn: parent; width: Math.min(implicitWidth, notice.width - 30) }
        Timer { id: away; onTriggered: notice.visible = false }
        TapHandler { onTapped: notice.visible = false }
    }
}
