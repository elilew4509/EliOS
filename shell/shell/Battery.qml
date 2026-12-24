// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import EliOS.Ui
import EliOS.System
Item {
    width: 35; height: 13
    Rectangle { width: 32; height: 13; color: "transparent"; border { width: 1; color: Theme.muted } }
    Rectangle { x: 33; y: 4; width: 2; height: 5; color: Theme.muted }
    Bars {
        x: 3; y: 3; width: 26; height: 7; cell: 5; gap: 2; value: Device.battery / 100; off: Theme.background
        on: Device.battery <= 15 && !Device.charging ? Theme.danger : Theme.text
    }
}
