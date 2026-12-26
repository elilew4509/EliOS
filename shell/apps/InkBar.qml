// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
// Tools, colors and sizes, below what is drawn on.
Rectangle {
    id: bar
    property string tool: "pen"
    property color ink: "#1c2026"
    property real thickness: sizes[1]
    property var tools: ["pen", "marker", "eraser"]
    property var colours: ["#1c2026", "#c8412f", "#e08a4f", "#d4a72c", "#3f8f5b", "#2f77b5", "#7a5cc0"]
    property var sizes: [2.5, 5, 10]
    readonly property bool tight: width < 900
    height: 68; color: Theme.background
    MouseArea { anchors.fill: parent } // what misses a button is not for the page below
    Row {
        anchors.centerIn: parent; spacing: bar.tight ? 14 : 28
        Row {
            spacing: 6
            Repeater {
                model: bar.tools
                PushButton { required property string modelData; glyph: modelData === "text" ? "keyboard" : modelData; primary: bar.tool === modelData; onClicked: bar.tool = modelData }
            }
        }
        Row {
            spacing: 2
            Repeater {
                model: bar.colours
                Item {
                    id: swatch
                    required property string modelData
                    readonly property bool chosen: Qt.colorEqual(bar.ink, modelData) && bar.tool !== "eraser"
                    width: bar.tight ? 40 : 48; height: 48
                    Rectangle { anchors.centerIn: parent; width: swatch.chosen ? 38 : 30; height: width; color: swatch.modelData; border { width: swatch.chosen ? 3 : 1; color: swatch.chosen ? Theme.text : Theme.muted } }
                    TapHandler { onTapped: { bar.ink = swatch.modelData; if (bar.tool === "eraser") bar.tool = "pen"; } }
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData
                }
            }
        }
        Row {
            spacing: 6
            Repeater {
                model: bar.sizes
                Rectangle {
                    id: size
                    required property real modelData
                    required property int index
                    width: 48; height: 48; color: Theme.background; border { width: bar.thickness === modelData ? 2 : 0; color: Theme.accent }
                    Rectangle { anchors.centerIn: parent; width: [8.5, 13, 22][size.index]; height: width; color: Theme.text }
                    TapHandler { onTapped: bar.thickness = size.modelData }
                }
            }
        }
    }
}
