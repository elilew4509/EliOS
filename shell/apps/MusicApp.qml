// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
// Albums and songs, a bar with what plays, and that in large. Started with a file, it plays it
// and then the rest of its folder.
AppWindow {
    id: root
    readonly property bool wide: width >= 760
    property string view: "albums"
    property var album: null
    property bool large: false      // what plays, on the whole window
    readonly property var found: Songs.songs && Songs.search(search.text)
    title: large ? "" : album ? album.name : qsTr("Music")
    canGoBack: large || album !== null
    onBack: () => { if (!canGoBack) return false; if (large) large = false; else album = null; return true; }
    actions: [
        PushButton { visible: root.album && !root.large; glyph: "shuffle"; onClicked: root.playAll(root.album.songs, 0, true) },
        PushButton { visible: root.album && !root.large; glyph: "play"; text: qsTr("Play"); primary: true; onClicked: root.playAll(root.album.songs, 0, false) },
        Segments { visible: !root.canGoBack; options: [["albums", qsTr("Albums")], ["songs", qsTr("Songs")]]; value: root.view; onChosen: v => root.view = v }
    ]
    onActiveChanged: if (active) Songs.refresh(); else Player.inBackground()
    Connections { target: Player; function onChanged() { if (!root.active) Player.inBackground(); } }
    Component.onCompleted: if (Arguments[0]) { const all = Songs.beside(Arguments[0]); Player.play(all, all.indexOf(Arguments[0])); large = true; }

    function playAll(songs, index, shuffled) { Player.play(songs.map(s => s.path), index, shuffled); }
    function clock(seconds) {
        const s = Math.max(0, Math.floor(seconds)), h = Math.floor(s / 3600), two = n => String(n).padStart(2, "0");
        return (h ? h + ":" + two(Math.floor(s / 60) % 60) : Math.floor(s / 60)) + ":" + two(s % 60);
    }

    component SongRow: Rectangle {
        id: row
        property var song
        property string number
        property string detail: song.artist
        signal chosen()
        readonly property bool current: song.path === Player.file
        width: ListView.view ? ListView.view.width : 0; height: 60; radius: Theme.radius
        color: tap.pressed ? Theme.pressed : Theme.background
        TapHandler { id: tap; gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: row.chosen() }
        Label { visible: row.number; x: 6; width: 34; horizontalAlignment: Text.AlignRight; anchors.verticalCenter: parent.verticalCenter; text: row.number; color: Theme.muted }
        Column {
            x: row.number ? 56 : 14; anchors.verticalCenter: parent.verticalCenter; width: parent.width - x - 80; spacing: 2
            Label { width: parent.width; text: row.song.title; color: row.current ? Theme.accent : Theme.text; font.weight: row.current ? Font.DemiBold : Font.Normal }
            Label { width: parent.width; visible: text; text: row.detail; color: Theme.muted; font.pixelSize: Theme.small }
        }
        Label { anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } visible: row.song.seconds > 0; text: root.clock(row.song.seconds); color: Theme.muted; font.pixelSize: 14 }
        Accessible.role: Accessible.Button
        Accessible.name: song.title
    }

    Item {
        id: library
        visible: !root.large
        anchors { fill: parent; bottomMargin: bar.visible ? bar.height + 12 : 0 }
        GridView {
            id: grid
            readonly property int columns: Math.max(2, Math.round(width / 200))
            visible: root.view === "albums" && !root.album
            anchors { fill: parent; leftMargin: 16; rightMargin: 4 }
            clip: true; cacheBuffer: 0
            cellWidth: Math.floor(width / columns); cellHeight: cellWidth + 46
            model: Songs.albums
            delegate: Item {
                id: cell
                required property var modelData
                width: grid.cellWidth; height: grid.cellHeight
                Cover { id: picture; width: parent.width - 12; height: width; path: cell.modelData.path; name: cell.modelData.name }
                Rectangle { anchors.fill: picture; visible: press.pressed; color: "transparent"; border { width: 4; color: Theme.accent } }
                Label { y: picture.height + 6; width: picture.width; text: cell.modelData.name; font { pixelSize: 14; weight: Font.DemiBold } }
                Label { y: picture.height + 25; width: picture.width; text: cell.modelData.artist; color: Theme.muted; font.pixelSize: Theme.small }
                TapHandler { id: press; gesturePolicy: TapHandler.DragThreshold; onTapped: root.album = cell.modelData }
                Accessible.role: Accessible.Button
                Accessible.name: modelData.name
            }
        }
        Item {
            anchors.fill: parent; visible: root.view === "songs" && !root.album
            Field { id: search; x: 16; width: parent.width - 32; color: Theme.surface; placeholder: qsTr("Search songs, artists and albums") }
            ListView {
                id: list
                anchors { fill: parent; topMargin: 58; leftMargin: 16; rightMargin: 16 }
                clip: true; model: root.found
                delegate: SongRow {
                    required property var modelData
                    required property int index
                    song: modelData; detail: [modelData.artist, modelData.album].filter(t => t).join(" · ")
                    onChosen: root.playAll(root.found, index, false)
                }
            }
            Empty { visible: Songs.songs.length > 0 && !list.count; glyph: "search"; title: qsTr("Nothing found") }
        }
        // One album: its picture beside its songs, or above them.
        Cover {
            id: front
            visible: root.album !== null
            x: root.wide ? 22 : (parent.width - width) / 2; width: root.wide ? 300 : 220; height: width
            path: root.album ? root.album.path : ""; name: root.album ? root.album.name : ""
        }
        Label {
            visible: front.visible; x: root.wide ? front.x : 22; y: front.height + 12; width: root.wide ? front.width : parent.width - 44
            horizontalAlignment: root.wide ? Text.AlignLeft : Text.AlignHCenter; color: Theme.muted
            text: root.album ? [root.album.artist, root.album.year || ""].filter(t => t).join(" · ") : ""
        }
        ListView {
            visible: front.visible
            anchors { fill: parent; leftMargin: root.wide ? 344 : 16; rightMargin: 16; topMargin: root.wide ? 0 : 264 }
            clip: true; model: root.album ? root.album.songs : []
            delegate: SongRow {
                required property var modelData
                required property int index
                song: modelData; number: modelData.track || " "; detail: modelData.artist === root.album.artist ? "" : modelData.artist
                onChosen: root.playAll(root.album.songs, index, false)
            }
        }
        Empty {
            visible: !Songs.songs.length || (root.view === "albums" && !root.album && !Songs.albums.length)
            glyph: "music"; title: Songs.busy ? qsTr("Looking for music") : Songs.songs.length ? qsTr("No albums") : qsTr("No music yet")
            detail: Songs.busy ? "" : Songs.songs.length ? qsTr("None of your songs says which album it is from.") : qsTr("Copy songs into the folder Music. MP3, M4A, FLAC, Ogg, Opus and WAV can be played.")
        }
    }
    Rectangle {
        id: bar
        visible: Player.file !== "" && !root.large
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 12 }
        height: 68; radius: Theme.radius; color: Theme.surface
        TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: root.large = true }
        Cover { x: 8; y: 8; width: 52; height: 52; path: bar.visible ? Player.file : ""; name: Player.album }
        Column {
            anchors { left: parent.left; leftMargin: 74; right: keys.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
            spacing: 2
            Label { width: parent.width; text: Player.title; font.weight: Font.DemiBold }
            Label { width: parent.width; visible: text; text: Player.problem || Player.artist; color: Player.problem ? Theme.danger : Theme.muted; font.pixelSize: Theme.small }
        }
        Row {
            id: keys
            anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }
            spacing: 6
            PushButton { glyph: "previous"; color: Theme.surface; onClicked: Player.previous() }
            PushButton { glyph: Player.playing ? "pause" : "play"; primary: true; onClicked: Player.toggle() }
            PushButton { glyph: "next"; color: Theme.surface; onClicked: Player.next() }
        }
    }

    // What plays, in large.
    Item {
        id: stage
        anchors.fill: parent; visible: root.large
        readonly property bool beside: width > height
        readonly property real side: stage.beside ? Math.min(height - 60, width * 0.44) : Math.min(width - 120, height * 0.44)
        Cover {
            id: art
            x: stage.beside ? 40 : (parent.width - width) / 2; y: stage.beside ? (parent.height - height) / 2 - 16 : 0
            width: stage.side; height: width; path: root.large ? Player.file : ""; name: Player.album
        }
        Column {
            id: panel
            x: stage.beside ? art.x + art.width + 44 : 60; width: parent.width - x - (stage.beside ? 40 : 60); y: stage.beside ? art.y : art.height + 20
            spacing: 4
            Label { width: parent.width; text: Player.title; font { pixelSize: Theme.heading; weight: Font.DemiBold } }
            Label { width: parent.width; text: [Player.artist, Player.album].filter(t => t).join(" · ") || " "; color: Theme.muted }
            Label { width: parent.width; visible: text; text: Player.problem; color: Theme.danger; wrapMode: Text.Wrap }
            Item { // a thin line, but as high as a finger
                id: line
                property real at: 0
                property bool held: false
                width: parent.width; height: 52
                Timer { running: stage.visible && root.active && !line.held; interval: 500; repeat: true; triggeredOnStart: true; onTriggered: line.at = Player.position() }
                Connections { target: Player; function onChanged() { if (!line.held) line.at = Player.position(); } }
                readonly property real part: Player.duration > 0 ? Math.min(1, at / Player.duration) : 0
                Rectangle { y: 18; width: parent.width; height: 6; radius: 3; color: Theme.raised }
                Rectangle { y: 18; width: Math.round(parent.width * line.part); height: 6; radius: 3; color: Theme.accent }
                Rectangle { x: Math.round((parent.width - width) * line.part); y: 21 - height / 2; width: line.held ? 24 : 16; height: width; radius: width / 2; color: Theme.accent }
                Label { y: 34; text: root.clock(line.at); color: Theme.muted; font.pixelSize: Theme.small }
                Label { y: 34; anchors.right: parent.right; text: Player.duration > 0 ? root.clock(Player.duration) : ""; color: Theme.muted; font.pixelSize: Theme.small }
                MouseArea {
                    anchors.fill: parent; enabled: Player.duration > 0; preventStealing: true
                    function set(x) { line.at = Math.max(0, Math.min(1, x / width)) * Player.duration; }
                    onPressed: mouse => { line.held = true; set(mouse.x); }
                    onPositionChanged: mouse => set(mouse.x)
                    onReleased: { Player.seek(line.at); line.held = false; }
                    onCanceled: line.held = false
                }
                Accessible.role: Accessible.Slider
                Accessible.name: qsTr("Place in the song")
            }
            Item { width: 1; height: 6 }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter; spacing: 12
                PushButton { glyph: "shuffle"; color: Player.shuffle ? Theme.raised : Theme.background; anchors.verticalCenter: parent.verticalCenter; onClicked: Player.shuffle = !Player.shuffle }
                PushButton { glyph: "previous"; implicitWidth: 60; implicitHeight: 60; onClicked: Player.previous() }
                PushButton { glyph: Player.playing ? "pause" : "play"; primary: true; implicitWidth: 76; implicitHeight: 60; onClicked: Player.toggle() }
                PushButton { glyph: "next"; implicitWidth: 60; implicitHeight: 60; onClicked: Player.next() }
                PushButton {
                    glyph: "repeat"; text: Player.repeat === "one" ? "1" : ""; color: Player.repeat ? Theme.raised : Theme.background; anchors.verticalCenter: parent.verticalCenter
                    onClicked: Player.repeat = { "": "all", "all": "one", "one": "" }[Player.repeat]
                }
            }
        }
        Label { id: heading; visible: next.count > 0; x: panel.x; y: panel.y + panel.height + 22; text: qsTr("Up next"); color: Theme.muted; font { pixelSize: 14; weight: Font.DemiBold } }
        ListView {
            id: next
            anchors { top: heading.bottom; topMargin: 6; bottom: parent.bottom; left: panel.left; right: panel.right; leftMargin: -14; rightMargin: -14 }
            clip: true; model: stage.visible ? Player.upNext : []
            delegate: SongRow { required property string modelData; required property int index; song: Songs.describe(modelData); onChosen: Player.skip(index + 1) }
        }
    }
}
