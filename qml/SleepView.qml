// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

// When the screen goes off by itself, and when it locks and suspends.
Flickable {
    id: root
    signal ask(var q)
    readonly property var screens: [60, 120, 300, 600, 900, 1800, 3600, 0]
    readonly property var locks: [0, 60, 300, 900, 1800, -1]
    contentHeight: col.height + 30; clip: true; boundsBehavior: Flickable.StopAtBounds
    function minutes(s) { return s === 60 ? qsTr("1 minute") : s === 3600 ? qsTr("1 hour") : qsTr("%1 minutes").arg(s / 60) }
    function off(s) { return s === 0 ? qsTr("Never") : qsTr("After %1").arg(minutes(s)) }
    function lock(s) { return s < 0 ? qsTr("Never") : s === 0 ? qsTr("As soon as the screen is off") : qsTr("%1 after the screen is off").arg(minutes(s)) }
    function choose(title, key, from, name) { ask({ title: title, options: from.map(s => ({ name: name(s) })), current: from.indexOf(Look.saved[key]), done: i => { Look.saved[key] = from[i] } }) }
    component Way: Column {
        id: way
        property string title
        property string screen
        property string locking
        property string suspending
        width: col.width
        Label { topPadding: 18; bottomPadding: 6; strong: true; color: Look.mute; text: way.title }
        Setting { width: parent.width; opens: true; label: qsTr("Turn the screen off"); note: root.off(Look.saved[way.screen]); onTapped: root.choose(label, way.screen, root.screens, root.off); Icon { name: "right"; size: 20 } }
        Setting { visible: Look.saved[way.screen] > 0; width: parent.width; opens: true; label: qsTr("Lock"); note: root.lock(Look.saved[way.locking]); onTapped: root.choose(label, way.locking, root.locks, root.lock); Icon { name: "right"; size: 20 } }
        Setting { width: parent.width; opens: true; label: qsTr("Suspend"); note: root.lock(Look.saved[way.suspending]); onTapped: root.choose(label, way.suspending, root.locks, root.lock); Icon { name: "right"; size: 20 } }
    }
    Column {
        id: col
        width: root.width
        Way { title: Tablet.charging ? qsTr("On battery") : qsTr("On battery (now)"); screen: "offBattery"; locking: "lockBattery"; suspending: "suspendBattery" }
        Way { title: Tablet.charging ? qsTr("Plugged in (now)") : qsTr("Plugged in"); screen: "offPlugged"; locking: "lockPlugged"; suspending: "suspendPlugged" }
        Label { topPadding: 18; width: parent.width; wrapMode: Text.Wrap; color: Look.mute; text: qsTr("The power button always locks and turns the screen off at once. Audiobooks, recordings and downloads go on.") }
        Label { topPadding: 10; width: parent.width; wrapMode: Text.Wrap; color: Look.mute; text: qsTr("Suspended, the device uses the least power but nothing goes on, Wi-Fi included. The power button wakes it. It doesn't suspend by itself during an audiobook, a recording or a download.") }
    }
}
