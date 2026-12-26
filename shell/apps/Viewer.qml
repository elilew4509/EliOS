// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
// Pictures: all of them, latest first, and one at a time with a swipe to the next. Opened with a
// file, it shows that one, and Back leads nowhere.
AppWindow {
    id: root
    readonly property string file: Arguments[0] || ""
    property var files: file ? beside(file) : all()
    property bool viewing: file !== ""
    property bool zoomed: false
    title: !viewing ? qsTr("Pictures") : files[pages.currentIndex] ? files[pages.currentIndex].split("/").pop() : ""
    canGoBack: viewing && !file
    onBack: () => { if (air.visible) { air.close(); return true; } if (ask.visible) { ask.close(); return true; } if (!canGoBack) return false; viewing = false; zoomed = false; return true; }
    onActiveChanged: if (active && !viewing) { const now = all(); if (now.join("\n") !== files.join("\n")) files = now; }
    function all() { return FileSystem.pictures(FileSystem.home + "/Pictures", true); }
    function beside(path) { const list = FileSystem.pictures(FileSystem.parentOf(path), false); return list.includes(path) ? list : [path]; }
    onKey: event => {
        if (!viewing || ask.visible || air.visible) return false;
        if (event.key === Qt.Key_Left || event.key === Qt.Key_Up) { zoomed = false; pages.decrementCurrentIndex(); }
        else if ([Qt.Key_Right, Qt.Key_Down, Qt.Key_Space].includes(event.key)) { zoomed = false; pages.incrementCurrentIndex(); }
        else if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace) ask.open();
        else return false;
        return true;
    }
    actions: [
        Label { visible: root.viewing && root.files.length > 1; height: Theme.touch; text: qsTr("%1 of %2").arg(pages.currentIndex + 1).arg(root.files.length); color: Theme.muted },
        PushButton { visible: root.viewing && root.files.length > 0; glyph: "exchange"; color: Theme.background; onClicked: air.begin([root.files[pages.currentIndex]]); Accessible.name: air.title },
        PushButton { visible: root.viewing && root.files.length > 0; glyph: "trash"; color: Theme.background; onClicked: ask.open() }
    ]
    PictureGrid {
        anchors { fill: parent; leftMargin: 16; rightMargin: 6 }
        visible: !root.viewing
        model: visible ? root.files : []
        onChosen: index => { root.viewing = true; pages.positionViewAtIndex(index, ListView.SnapPosition); pages.currentIndex = index; }
    }
    Empty { visible: !root.viewing && !root.files.length; glyph: "image"; title: qsTr("No pictures yet"); detail: qsTr("What you put into the folder Pictures, and your sketches, show up here.") }
    ListView {
        highlightResizeDuration: 0
        id: pages
        anchors.fill: parent
        visible: root.viewing
        orientation: ListView.Horizontal; snapMode: ListView.SnapOneItem; highlightRangeMode: ListView.StrictlyEnforceRange
        highlightMoveDuration: 0; boundsBehavior: Flickable.StopAtBounds; cacheBuffer: 0
        interactive: !root.zoomed
        model: root.viewing ? root.files : []
        Component.onCompleted: if (root.file) { const i = root.files.indexOf(root.file); positionViewAtIndex(i, ListView.SnapPosition); currentIndex = i; }
        delegate: Flickable {
            id: page
            required property string modelData
            readonly property bool big: root.zoomed && ListView.isCurrentItem
            width: pages.width; height: pages.height; clip: true
            interactive: big
            contentWidth: big ? width * 2 : width; contentHeight: big ? height * 2 : height
            Image {
                id: image
                // Decoded for the screen, or for twice its size: a photo in full would take 60 MB.
                width: page.contentWidth; height: page.contentHeight
                asynchronous: true; cache: false; fillMode: Image.PreserveAspectFit
                source: "image://picture/fit/" + encodeURIComponent(page.modelData)
                sourceSize: Qt.size(page.width * Screen.devicePixelRatio * (page.big ? 1.5 : 1), page.height * Screen.devicePixelRatio * (page.big ? 1.5 : 1))
            }
            TapHandler {
                onDoubleTapped: point => {
                    const x = point.position.x, y = point.position.y;
                    root.zoomed = !root.zoomed;
                    page.contentX = root.zoomed ? Math.max(0, Math.min(page.width, x * 2 - page.width / 2)) : 0;
                    page.contentY = root.zoomed ? Math.max(0, Math.min(page.height, y * 2 - page.height / 2)) : 0;
                }
            }
            Label { anchors.centerIn: parent; visible: image.status === Image.Error; text: qsTr("This picture can't be shown."); color: Theme.muted }
        }
    }
    OverWifi { id: air }
    Dialog {
        id: ask
        title: qsTr("Move this picture to the trash?")
        Label { visible: text; width: parent.width; text: problem; color: Theme.danger; wrapMode: Text.Wrap; property string problem: ""; id: trouble }
        PushButton {
            width: parent.width; danger: true; text: qsTr("Move to trash")
            onClicked: {
                const at = pages.currentIndex;
                trouble.problem = FileSystem.trash(root.files[at]);
                if (trouble.problem) return;
                ask.close(); root.zoomed = false;
                root.files = root.files.filter((f, i) => i !== at);
                if (!root.files.length) { if (root.file) Qt.quit(); root.viewing = false; return; }
                pages.positionViewAtIndex(Math.min(at, root.files.length - 1), ListView.SnapPosition);
            }
        }
        PushButton { width: parent.width; text: qsTr("Keep it"); onClicked: ask.close() }
    }
}
