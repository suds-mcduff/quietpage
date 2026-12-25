// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

Rectangle {
    id: root
    property string menu: "" // which menu is open: light, bt, sound, wifi or power
    property bool reading: false
    property bool full: false
    property bool listening: false // its controls are on the screen already
    readonly property bool loading: Sources.fetching !== ""
    readonly property int tight: width >= 620 ? 0 : (Look.saved.twelve || Look.k > 1 ? 1 : 0) + (loading ? 1 : 0) // how much closer together
    signal toggleFull
    signal home
    signal back
    signal listen
    signal memo
    signal download
    height: 54; color: Look.paper
    Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Look.rule }
    MouseArea { anchors.fill: parent } // the page behind must not turn
    Row {
        anchors { left: parent.left; leftMargin: 8; verticalCenter: parent.verticalCenter }
        IconButton { side: [46, 42, 38][root.tight]; icon: "home"; label: qsTr("Home"); onTapped: root.home() }
        IconButton { side: [46, 42, 38][root.tight]; icon: "back"; label: qsTr("Back"); onTapped: root.back() }
        IconButton {
            side: [46, 42, 38][root.tight]; visible: Tablet.session; icon: "rotate"; extra: Tablet.autoRotate ? "" : "M3.5 3.5l17 17"
            label: Tablet.autoRotate ? qsTr("Auto-rotate on") : qsTr("Auto-rotate off")
            onTapped: Tablet.autoRotate = !Tablet.autoRotate
        }
        IconButton { side: [46, 42, 38][root.tight]; icon: "bulb"; label: qsTr("Brightness"); on: root.menu === "light"; onTapped: root.menu = on ? "" : "light" }
        IconButton { side: [46, 42, 38][root.tight]; visible: root.reading; icon: root.full ? "shrink" : "expand"; label: root.full ? qsTr("Leave full screen") : qsTr("Full screen"); onTapped: root.toggleFull() }
    }
    Row {
        anchors { right: parent.right; rightMargin: 8; verticalCenter: parent.verticalCenter }
        spacing: 5
        Row {
            anchors.verticalCenter: parent.verticalCenter
            IconButton { side: [42, 36, 31][root.tight]; iconSize: 23; visible: Memos.recording; on: true; icon: "mic"; label: qsTr("Recording a memo"); onTapped: root.memo() }
            IconButton { side: [42, 36, 31][root.tight]; iconSize: 23; visible: Player.active && !root.listening && !Memos.recording; on: Player.playing; icon: "phones"; label: qsTr("Show what is playing"); onTapped: root.listen() }
            IconButton { side: [42, 36, 31][root.tight]; iconSize: 23; visible: Devices.hasBluetooth; icon: "bt"; extra: Devices.bluetooth ? "" : "M3.5 3.5l17 17"; label: qsTr("Bluetooth"); on: root.menu === "bt"; onTapped: root.menu = on ? "" : "bt" }
            IconButton { // the arrow blinks while something is being downloaded
                id: arriving
                property bool lit: true
                side: [42, 36, 31][root.tight]; iconSize: 23; visible: root.loading; icon: "download"; extra: lit ? "M12 4v11M7 10.5l5 5 5-5" : ""; label: qsTr("Downloading"); onTapped: root.download()
                Timer { interval: 700; repeat: true; running: root.loading && !Tablet.asleep; onTriggered: arriving.lit = !arriving.lit }
            }
            IconButton { side: [42, 36, 31][root.tight]; iconSize: 23; icon: "vol"; label: qsTr("Sound"); on: root.menu === "sound"; onTapped: { root.menu = on ? "" : "sound"; Devices.refreshSound() } }
            IconButton { side: [42, 36, 31][root.tight]; iconSize: 23; icon: "wifi"; extra: Devices.network !== "" ? "" : "M3.5 3.5l17 17"; label: qsTr("Wi-Fi"); on: root.menu === "wifi"; onTapped: root.menu = on ? "" : "wifi" }
        }
        Item {
            visible: Tablet.battery >= 0; width: 28; height: 14; anchors.verticalCenter: parent.verticalCenter
            Rectangle {
                width: 25; height: 14; radius: 2; color: "transparent"; border { width: 1.6; color: Look.ink }
                Rectangle { x: 3; y: 3; height: 8; width: 19 * Tablet.battery / 100; color: Tablet.charging ? Look.rule : Look.ink }
                Icon { visible: Tablet.charging; anchors.centerIn: parent; size: 15; name: "bolt"; filled: true }
            }
            Rectangle { x: 25; y: 4; width: 3; height: 6; color: Look.ink }
        }
        Label { visible: Tablet.battery >= 0; strong: true; text: Tablet.battery + "%"; Accessible.name: Tablet.charging ? qsTr("Battery %1%, plugged in").arg(Tablet.battery) : qsTr("Battery %1%").arg(Tablet.battery); anchors.verticalCenter: parent.verticalCenter; rightPadding: 6 }
        Label { strong: true; anchors.verticalCenter: parent.verticalCenter; text: Look.clock(Look.now) }
        IconButton { side: 46; icon: "power"; label: qsTr("Power menu"); on: root.menu === "power"; onTapped: root.menu = on ? "" : "power" }
    }
}
