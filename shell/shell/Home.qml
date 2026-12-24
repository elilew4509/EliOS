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
    readonly property var paper: Theme.wallpapers[Config.wallpaper] || Theme.wallpapers.dusk
    readonly property color ink: Theme.luminance(Qt.color(paper[0])) > 0.3 ? "#1c1510" : "#ffffff"
    readonly property var dockApps: Config.dock.map(id => Applications.find(id)).filter(a => a.id !== undefined)
    readonly property var gridApps: Applications.list
    function closeSearch() { searching = false; search.text = ""; menuApp = null; }
    function inDock(id) { return Config.dock.indexOf(id) >= 0; }

    visible: true
    color: paper[1]
    LayerShell.Window.scope: "elios-home"
    LayerShell.Window.layer: LayerShell.Window.LayerBottom
    LayerShell.Window.anchors: LayerShell.Window.AnchorTop | LayerShell.Window.AnchorBottom | LayerShell.Window.AnchorLeft | LayerShell.Window.AnchorRight
    LayerShell.Window.exclusionZone: -1
    LayerShell.Window.keyboardInteractivity: searching ? LayerShell.Window.KeyboardInteractivityExclusive : LayerShell.Window.KeyboardInteractivityNone

    Rectangle {
        anchors.fill: parent
        gradient: Gradient { GradientStop { position: 0; color: root.paper[0] } GradientStop { position: 1; color: root.paper[1] } }
    }

    Item {
        id: header
        anchors { top: parent.top; topMargin: 28 + (root.searching ? 16 : 44); left: parent.left; right: parent.right; leftMargin: 56; rightMargin: 56 }
        height: root.searching ? 56 : 132
        Column {
            visible: !root.searching
            Label { text: Clock.bigTime; color: root.ink; font { pixelSize: 88; weight: Font.Light } height: 92 }
            Label { text: Clock.longDate; color: root.ink; font.pixelSize: Theme.title }
        }
        Rectangle {
            id: searchBox
            anchors { right: parent.right; bottom: root.searching ? undefined : parent.bottom }
            width: root.searching ? parent.width : 220; height: 48; radius: 24
            color: Theme.surface
            Glyph { x: 15; anchors.verticalCenter: parent.verticalCenter; name: "search"; size: 20; color: Theme.muted }
            Label { x: 46; height: parent.height; text: qsTr("Search apps"); color: Theme.muted; visible: !search.text }
            TextInput {
                id: search
                enabled: root.searching
                anchors { fill: parent; leftMargin: 46; rightMargin: 56 }
                verticalAlignment: TextInput.AlignVCenter; clip: true
                color: Theme.text; font { family: Theme.font; pixelSize: Theme.body }
                onAccepted: if (results.count) { root.launch(results.model[0].id); }
                Keys.onEscapePressed: root.closeSearch()
            }
            TapHandler { enabled: !root.searching; onTapped: { root.searching = true; search.forceActiveFocus(); } }
            PushButton { visible: root.searching; anchors.right: parent.right; glyph: "close"; color: Theme.surface; onClicked: root.closeSearch() }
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
            Rectangle { required property int index; width: index === pages.currentIndex ? 20 : 8; height: 8; radius: 4; color: root.ink }
        }
    }

    Rectangle {
        id: dock
        visible: !root.searching && root.dockApps.length > 0
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 20 }
        width: dockRow.width + 28; height: 92; radius: 26
        color: Theme.surface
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
            width: ListView.view.width
            title: modelData.name; pressable: true
            onClicked: root.launch(modelData.id)
            AppIcon { icon: parent.parent.modelData.icon; name: parent.parent.modelData.name; size: 40 }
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
}
