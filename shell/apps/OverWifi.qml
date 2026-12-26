// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
// Another phone or computer takes files and sends some, in its browser.
Dialog {
    id: root
    property var names: []
    signal ended()
    function begin(paths) { names = paths.map(p => p.split("/").pop()); Exchange.start(paths); open(); }
    onVisibleChanged: if (!visible) { Exchange.stop(); ended(); }
    title: qsTr("Over Wi-Fi")
    Awake { on: root.visible }
    Label {
        width: parent.width; wrapMode: Text.Wrap; visible: text; color: Exchange.problem ? Theme.danger : Theme.muted
        text: Exchange.problem || (!Exchange.address ? qsTr("Connect to a Wi-Fi first: Settings, Wi-Fi.") : qsTr("On a phone or computer in the same Wi-Fi, scan this or type the address into the browser."))
    }
    Image { visible: source != ""; anchors.horizontalCenter: parent.horizontalCenter; source: Exchange.picture; width: Math.min(220, root.height - 420); height: width; smooth: false }
    Label { visible: Exchange.address; width: parent.width; horizontalAlignment: Text.AlignHCenter; text: Exchange.address; size: Theme.title; font.weight: Font.Bold }
    Label { visible: Exchange.address; width: parent.width; horizontalAlignment: Text.AlignHCenter; text: qsTr("Code: %1").arg(Exchange.code.slice(0, 4) + " " + Exchange.code.slice(4)) }
    Label {
        visible: Exchange.address; width: parent.width; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight
        text: Exchange.state || (root.names.length ? qsTr("To take there: %1").arg(root.names.join(", ")) : qsTr("What is sent arrives in Downloads."))
    }
    Label { visible: Exchange.address; width: parent.width; wrapMode: Text.Wrap; color: Theme.muted; size: Theme.small; text: qsTr("Not encrypted: in a Wi-Fi with strangers, others could read along.") }
    PushButton { width: parent.width; primary: true; text: qsTr("Done"); onClicked: root.close() }
}
