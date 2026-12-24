// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
AppWindow {
    id: root
    title: qsTr("Get Apps")
    ListView {
        id: list
        anchors { fill: parent; leftMargin: 16; rightMargin: 16 }
        clip: true; spacing: 8; boundsBehavior: Flickable.StopAtBounds
        model: Catalogue.list
        header: Column {
            width: list.width; bottomPadding: 10; spacing: 8
            Label { width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; font.pixelSize: Theme.small; text: qsTr("From Alpine Linux. Every app runs in a sandbox: it can't see your files or other apps unless you allow it in Settings.") }
            Label { width: parent.width; visible: text; wrapMode: Text.Wrap; color: Theme.danger; text: Catalogue.error }
        }
        delegate: Row2 {
            id: row
            required property var modelData
            readonly property bool mine: Catalogue.busy === modelData.key
            readonly property var app: Applications.find(modelData.id)
            title: modelData.name; detail: modelData.summary
            implicitHeight: 76
            Label { visible: row.mine; height: Theme.touch; color: Theme.muted; text: Catalogue.progress > 0 ? Math.round(Catalogue.progress * 100) + "%" : qsTr("Starting...") }
            PushButton { visible: !row.mine && row.modelData.installed; text: qsTr("Remove"); enabled: !Catalogue.busy; onClicked: Catalogue.remove(row.modelData.key) }
            PushButton { visible: !row.mine && !row.modelData.installed; text: qsTr("Install"); primary: true; enabled: !Catalogue.busy; onClicked: Catalogue.install(row.modelData.key) }
        }
    }
}
