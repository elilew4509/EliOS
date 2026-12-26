// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtWebEngine
import EliOS.Ui
// One page. It asks its window (Web.qml) for all that needs a question or a place of its own.
WebEngineView {
    id: view
    property string failed: "" // why there is nothing to see
    property bool away: false // the site did not answer at all, as without Wi-Fi or just after waking
    property string wanted: "" // the engine forgets the address of a page that did not come
    // From the last time: it is loaded when it is looked at.
    property string later: ""
    property string laterTitle: ""
    function wake() { if (visible && later) { url = later; later = ""; } }
    onVisibleChanged: wake()
    readonly property string address: url.toString() || wanted || later
    readonly property string name: title || laterTitle || address
    Timer { // asks now and then, and opens the page once there is an answer
        property var asked: null
        running: view.away && view.visible; interval: 4000; repeat: true
        onTriggered: {
            if (asked) asked.abort();
            const request = asked = new XMLHttpRequest();
            request.onreadystatechange = () => { if (request === asked && request.readyState === XMLHttpRequest.DONE && request.status && view.away) view.again(); };
            request.open("HEAD", view.wanted.replace(/^(https?:\/\/[^\/?#]+).*/, "$1/")); request.send();
        }
    }
    function again() { failed = ""; away = false; if (url.toString()) reload(); else url = wanted; }
    property bool grown: false // opened by another page: Back at its beginning closes it
    property bool showing: false // a video plays here, or in a page within it, as those of courses are
    Timer {
        property bool found: false
        running: view.visible && !view.loading; interval: 1500; repeat: true
        onRunningChanged: if (!running) view.showing = found = false
        onTriggered: { view.showing = found; found = false; look(view.mainFrame, 0); }
        function look(frame, depth) {
            if (!frame.isValid) return;
            frame.runJavaScript("[...document.querySelectorAll('video')].some(v => !v.paused && !v.ended && v.clientWidth >= 200)", yes => { if (yes === true) found = true; });
            if (depth < 4) for (const inner of frame.children) look(inner, depth + 1);
        }
    }
    // Pause and Play from outside: the control center, the headphones' button, an alarm. "Play" goes on with what was paused.
    function steer(play) {
        steering.restart(); // a page that rests would do nothing
        const all = "const all = [...document.querySelectorAll('video, audio')]; ";
        const script = play ? all + "const last = window.eliosPaused || []; window.eliosPaused = null; const which = all.filter(m => last.includes(m)); "
                                  + "for (const m of which.length ? which : all.filter(m => m.paused && m.currentTime > 0).slice(0, 1)) m.play().catch(() => {});"
                            : all + "const on = all.filter(m => !m.paused && !m.muted && !m.ended); if (on.length) window.eliosPaused = on; on.forEach(m => m.pause());";
        const each = (frame, depth) => {
            if (!frame.isValid) return;
            frame.runJavaScript("{ " + script + " }", WebEngineScript.ApplicationWorld);
            if (depth < 4) for (const inner of frame.children) each(inner, depth + 1);
        };
        each(mainFrame, 0);
    }
    Timer { id: steering; interval: 8000 }
    signal opens(var request)
    signal asksFile(var request)
    signal asks(var request)
    signal logsIn(var request)
    signal holds(var request)
    signal fills(bool on)
    signal saved(string path, bool well)
    signal prints()
    onPrintRequested: prints()
    property int matches: 0 // of what is searched for in the page, and which of them is shown
    property int match: 0
    onFindTextFinished: result => { matches = result.numberOfMatches; match = result.activeMatch; }
    onPdfPrintingFinished: (path, well) => saved(path, well)

    backgroundColor: "white"
    property bool darkens: false
    settings {
        forceDarkMode: view.darkens
        fullScreenSupportEnabled: true
        errorPageEnabled: false               // there is one below
        pdfViewerEnabled: true
        showScrollBars: false                 // a finger needs none, and pages count on their width
        focusOnNavigationEnabled: false       // or the keyboard comes up by itself
        playbackRequiresUserGesture: false
        screenCaptureEnabled: false
        webGLEnabled: false                   // there is no GPU to draw it
        accelerated2dCanvasEnabled: false
        scrollAnimatorEnabled: false
        javascriptCanAccessClipboard: true    // to copy; reading asks
        dnsPrefetchEnabled: false
        webRTCPublicInterfacesOnly: true
        preferCSSMarginsForPrinting: true     // the browser sets some (Web.qml, keepPage)
    }
    // What is not seen rests: its timers stop and its memory can go to the compressed swap. What plays goes on.
    lifecycleState: visible || recentlyAudible || loading || steering.running ? WebEngineView.LifecycleState.Active : WebEngineView.LifecycleState.Frozen

    onNewWindowRequested: request => { if (request.userInitiated) opens(request); }
    onFullScreenRequested: request => { request.accept(); fills(request.toggleOn); }
    onFileDialogRequested: request => { request.accepted = true; asksFile(request); }
    onJavaScriptDialogRequested: request => { request.accepted = true; asks(request); }
    onAuthenticationDialogRequested: request => { request.accepted = true; logsIn(request); }
    onContextMenuRequested: request => { request.accepted = true; holds(request); }
    onTooltipRequested: request => request.accepted = true
    onColorDialogRequested: request => { request.accepted = true; request.dialogReject(); }
    // The iPad's camera, microphone and place are not there for pages. Nor may they send notifications.
    onPermissionRequested: permission => permission.deny()
    onCertificateError: error => { error.rejectCertificate(); failed = qsTr("This site can't prove that it is %1. Somebody may be listening, or the iPad's date is wrong.").arg(error.url.host); }
    onLoadingChanged: info => {
        if (info.status === WebEngineView.LoadStartedStatus) { failed = wanted = ""; away = false; }
        else if (info.status === WebEngineView.LoadFailedStatus && info.errorDomain !== WebEngineView.InternalErrorDomain && !failed) {
            wanted = info.url.toString();
            away = info.errorDomain === WebEngineView.ConnectionErrorDomain || info.errorDomain === WebEngineView.DnsErrorDomain;
            failed = away ? qsTr("The site can't be reached. Check the Wi-Fi, and the address.") : info.errorString || qsTr("The page could not be opened.");
        }
    }
    onRenderProcessTerminated: (status, code) => {
        if (status !== WebEngineView.NormalTerminationStatus) failed = qsTr("This page needed more memory than there is, or it had a fault.");
    }
    Rectangle {
        z: 1 // the engine's picture is a child, too, and a later one
        anchors.fill: parent; visible: view.failed; color: Theme.background
        MouseArea { anchors.fill: parent }
        Column {
            anchors.centerIn: parent; width: Math.min(parent.width - 60, 520); spacing: 20
            Label { width: parent.width; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter; text: view.failed }
            PushButton { anchors.horizontalCenter: parent.horizontalCenter; text: qsTr("Try again"); primary: true; onClicked: view.again() }
        }
    }
}
