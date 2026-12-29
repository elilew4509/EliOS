// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
import "qrc:/qt/qml/EliOS/Ui/pages.mjs" as Pages
AppWindow {
    id: root
    property string page: pages.some(p => p.id === Arguments[0]) ? Arguments[0] : "wifi" // "elios-settings developer"
    readonly property bool wide: width >= 760
    property bool showingPage: false
    readonly property var pages: Pages.settings
    title: wide || !showingPage ? qsTr("Settings") : pages.find(p => p.id === page).name
    canGoBack: !wide && showingPage
    onBack: () => {
        if (touch.active) { touch.active = false; return true; }
        if (page === "developer") { page = "about"; return true; }
        if (!canGoBack) return false;
        showingPage = false; return true;
    }
    Asked { onCame: what => { if (root.pages.some(p => p.id === what)) { touch.active = false; root.page = what; root.showingPage = true; sheet.contentY = 0; } } } // from the search
    ListView {
        highlightFollowsCurrentItem: false
        id: menu
        visible: root.wide || !root.showingPage
        width: root.wide ? 260 : parent.width; height: parent.height
        leftMargin: 12; rightMargin: 12; spacing: 2; clip: true
        model: root.pages.filter(p => !p.hidden)
        delegate: Row2 {
            required property var modelData
            width: menu.width - 24; implicitHeight: 46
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
        Connections { target: loader.item; ignoreUnknownSignals: true; function onLeads(page) { root.page = page; sheet.contentY = 0; } function onDeveloper() { root.page = "developer"; sheet.contentY = 0; } function onTouchTest() { touch.active = true; } }
    }
    Loader { id: touch; parent: root.contentItem; anchors.fill: parent; z: 5; // over the title, too
        active: false; sourceComponent: TouchTest { onDone: touch.active = false } }
}
