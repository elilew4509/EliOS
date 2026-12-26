// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
AppWindow {
    id: root
    property string page: pages.some(p => p.id === Arguments[0]) ? Arguments[0] : "wifi" // "elios-settings developer"
    readonly property bool wide: width >= 760
    property bool showingPage: false
    readonly property var pages: [
        { id: "wifi", name: qsTr("Wi-Fi"), glyph: "wifi-3" }, { id: "bluetooth", name: qsTr("Bluetooth"), glyph: "bluetooth" },
        { id: "display", name: qsTr("Display"), glyph: "sun" }, { id: "sound", name: qsTr("Sound"), glyph: "volume" },
        { id: "appearance", name: qsTr("Appearance"), glyph: "moon" }, { id: "time", name: qsTr("Date and time"), glyph: "clock" }, { id: "gestures", name: qsTr("Gestures"), glyph: "hand" },
        { id: "keyboard", name: qsTr("Keyboard"), glyph: "keyboard" },
        { id: "lock", name: qsTr("Screen lock"), glyph: "lock" },
        { id: "apps", name: qsTr("Apps"), glyph: "grid" }, { id: "battery", name: qsTr("Battery"), glyph: "power" },
        { id: "storage", name: qsTr("Storage"), glyph: "folder" },
        { id: "about", name: qsTr("About"), glyph: "info" }, { id: "developer", name: qsTr("Developer"), glyph: "terminal", hidden: true }] // through About
    title: wide || !showingPage ? qsTr("Settings") : pages.find(p => p.id === page).name
    canGoBack: !wide && showingPage
    onBack: () => {
        if (touch.active) { touch.active = false; return true; }
        if (page === "developer") { page = "about"; return true; }
        if (!canGoBack) return false;
        showingPage = false; return true;
    }
    ListView {
        highlightFollowsCurrentItem: false
        id: menu
        visible: root.wide || !root.showingPage
        width: root.wide ? 260 : parent.width; height: parent.height
        leftMargin: 12; rightMargin: 12; spacing: 2; clip: true
        model: root.pages.filter(p => !p.hidden)
        delegate: Row2 {
            required property var modelData
            width: menu.width - 24; implicitHeight: 50
            title: modelData.name; glyph: modelData.glyph; pressable: true
            chosen: root.wide && (root.page === modelData.id || root.page === "developer" && modelData.id === "about"); color: chosen ? Theme.accent : Theme.background
            onClicked: { root.page = modelData.id; root.showingPage = true; }
        }
    }
    scrolls: sheet
    Flickable {
        id: sheet
        visible: root.wide || root.showingPage
        x: root.wide ? 272 : 12; width: parent.width - x - 16; height: parent.height
        contentHeight: loader.height + 32; clip: true; boundsBehavior: Flickable.StopAtBounds
        Loader { id: loader; width: parent.width; source: "Settings" + root.page.charAt(0).toUpperCase() + root.page.slice(1) + ".qml" }
        Connections { target: loader.item; ignoreUnknownSignals: true; function onDeveloper() { root.page = "developer"; sheet.contentY = 0; } function onTouchTest() { touch.active = true; } }
    }
    Loader { id: touch; parent: root.contentItem; anchors.fill: parent; z: 5; // over the title, too
        active: false; sourceComponent: TouchTest { onDone: touch.active = false } }
}
