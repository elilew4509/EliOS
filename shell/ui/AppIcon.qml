// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
// An app's icon in characters. Apps that aren't EliOS's have their own, turned into dots of the one colour, or their
// initial when they have none. Small ones are symbols: there is no room for characters.
Item {
    id: root
    property string icon
    property string name
    property int size: 72
    property color color: Theme.accent
    readonly property var art: Art.icons[icon]
    // Websites as apps have one icon. In it are the first letters of the name: "GC", "Gma".
    readonly property string letters: {
        const words = name.split(/[^\w]+/).filter(w => /^[A-Za-z0-9]/.test(w)), all = words.length > 1 ? words.map(w => w[0]).join("") : words.length ? words[0] : "www";
        return all.slice(0, 3).padStart(2, " ").padEnd(3, " ");
    }
    width: size; height: size
    Label {
        visible: root.art !== undefined && root.size >= 60
        anchors.centerIn: parent
        text: visible ? root.art[1].replace("www", root.letters) : ""; color: root.color; size: 12; font.weight: Font.Bold; elide: Text.ElideNone
        lineHeightMode: Text.FixedHeight; lineHeight: 12
    }
    Glyph { visible: root.art !== undefined && root.size < 60; anchors.centerIn: parent; size: root.size >= 40 ? 36 : 24; name: visible ? root.art[0] : ""; color: root.color }
    Image {
        id: image
        anchors.fill: parent
        asynchronous: true
        fillMode: Image.PreserveAspectFit
        sourceSize: Qt.size(root.size * Screen.devicePixelRatio, root.size * Screen.devicePixelRatio)
        source: root.icon && !root.art ? "image://icon/" + Theme.hex(root.color) + "/" + root.icon : ""
    }
    Rectangle {
        anchors { fill: parent; margins: 4 }
        visible: !root.art && image.status !== Image.Ready && image.status !== Image.Loading
        color: "transparent"; border { width: 1; color: root.color }
        Label { anchors.centerIn: parent; text: root.name.charAt(0).toUpperCase(); size: root.size * 0.45; color: root.color }
    }
}
