// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Window
import org.kde.layershell as LayerShell
import EliOS.Ui
import EliOS.System
Window {
    id: root
    property bool searching: false
    property var menuApp: null
    signal launch(string id)
    readonly property color ink: Theme.text
    readonly property var dockApps: Config.dock.map(id => Applications.find(id)).filter(a => a.id !== undefined)
    readonly property var gridApps: Applications.list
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
        Rectangle {
            id: searchBox
            anchors.right: parent.right
            y: parent.height - height
            width: root.searching ? parent.width : 220; height: 48
            color: Theme.background; border { width: 1; color: root.searching ? Theme.accent : Theme.line }
            Label { x: 16; height: parent.height; text: ">"; color: Theme.accent; font.weight: Font.Bold }
            Label { x: 34; height: parent.height; text: qsTr("Search apps"); color: Theme.muted; visible: !search.text }
            TextInput {
                id: search
                enabled: root.searching
                anchors { fill: parent; leftMargin: 34; rightMargin: 56 }
                verticalAlignment: TextInput.AlignVCenter; clip: true
                color: Theme.text; font { family: Theme.face(Theme.body); pixelSize: Theme.snap(Theme.body) }
                onAccepted: if (results.count) root.launch(results.model[Math.max(0, results.currentIndex)].id)
                onTextChanged: results.currentIndex = 0
                Keys.onUpPressed: results.decrementCurrentIndex()
                Keys.onDownPressed: results.incrementCurrentIndex()
                Keys.onEscapePressed: root.closeSearch()
                TextTools {}
            }
            TapHandler { enabled: !root.searching; onTapped: root.openSearch("") }
            PushButton { visible: root.searching; anchors.right: parent.right; glyph: "close"; color: "transparent"; onClicked: root.closeSearch() }
        }
    }

    // Pages of apps, side by side.
    ListView {
        id: pages
        visible: !root.searching
        anchors { top: header.bottom; topMargin: 28; left: parent.left; right: parent.right; bottom: dots.top }
        orientation: ListView.Horizontal
        snapMode: ListView.SnapOneItem
        highlightRangeMode: ListView.StrictlyEnforceRange
        highlightMoveDuration: 180
        boundsBehavior: Flickable.StopAtBounds
        cacheBuffer: 0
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
                        app: modelData; ink: root.ink
                        width: (pages.width - 80) / pages.columns; height: pages.rowHeight
                        onOpened: root.launch(app.id)
                        onHeld: root.menuApp = app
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
                    app: modelData; labelled: false; iconSize: 60; width: 84; height: 84
                    onOpened: root.launch(app.id)
                    onHeld: root.menuApp = app
                }
            }
        }
    }

    ListView {
        id: results
        visible: root.searching
        anchors { top: header.bottom; topMargin: 8; left: header.left; right: header.right; bottom: parent.bottom }
        clip: true; spacing: 4
        model: Applications.search(search.text)
        delegate: Row2 {
            required property var modelData
            required property int index
            chosen: Compositor.keyboard && search.text && ListView.isCurrentItem // what Return opens
            width: ListView.view.width
            title: modelData.name; pressable: true
            onClicked: root.launch(modelData.id)
            AppIcon { icon: parent.parent.modelData.icon; name: parent.parent.modelData.name; size: 40; color: parent.parent.chosen ? Theme.inverse : Theme.accent }
        }
        Label { visible: search.text && !results.count; y: 16; text: qsTr("No app is called that."); color: root.ink }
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
