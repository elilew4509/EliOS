// SPDX-License-Identifier: GPL-2.0-or-later
import QtQml
// Holds windows, timers and connections. Not an Item: Qt keeps windows inside an Item hidden
// until that Item has a window itself.
QtObject { default property list<QtObject> parts }
