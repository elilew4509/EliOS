// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Item {
    width: 27; height: 13
    Rectangle { width: 24; height: 13; radius: 4; color: "transparent"; border { width: 1; color: Theme.muted } }
    Rectangle { x: 25; y: 4; width: 2; height: 5; radius: 1; color: Theme.muted }
    Rectangle {
        x: 2; y: 2; height: 9; radius: 2; width: Math.max(2, 20 * Device.battery / 100)
        color: Device.charging ? Theme.good : Device.battery <= 15 ? Theme.danger : Theme.text
    }
}
