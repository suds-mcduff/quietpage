// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

Flickable {
    id: root
    signal ask(var q)
    property string path // the paired device whose details are open
    readonly property var dev: Devices.paired.find(d => d.path === path) ?? null
    contentHeight: col.height + 30; clip: true; boundsBehavior: Flickable.StopAtBounds
    Component.onCompleted: if (!Devices.paired.some(d => d.connected)) Devices.search(true) // looking around makes music stutter
    Component.onDestruction: Devices.search(false)
    Column {
        id: col
        width: root.width
        Setting { visible: !root.dev; width: parent.width; label: qsTr("Bluetooth"); note: !Devices.hasBluetooth ? qsTr("Not available") : Devices.bluetooth ? "" : qsTr("Off"); Switch { visible: Devices.hasBluetooth; on: Devices.bluetooth; label: qsTr("Bluetooth"); onTapped: Devices.bluetooth = !Devices.bluetooth } }
        Column {
            visible: !root.dev && Devices.bluetooth; width: parent.width
            Label { visible: Devices.paired.length > 0; topPadding: 20; bottomPadding: 6; strong: true; color: Look.mute; text: qsTr("Paired") }
            Repeater { model: Devices.paired; Setting { required property var modelData; width: col.width; opens: true; icon: modelData.icon; label: modelData.name; note: !modelData.connected ? qsTr("Not connected") : modelData.battery >= 0 ? qsTr("Connected, battery %1%").arg(modelData.battery) : qsTr("Connected"); onTapped: root.path = modelData.path; Btn { label: modelData.connected ? qsTr("Disconnect") : qsTr("Connect"); onTapped: Devices.connectDevice(modelData.path, !modelData.connected) } Icon { name: "right"; size: 20; anchors.verticalCenter: parent.verticalCenter } } }
            Item {
                width: parent.width; height: 54
                Label { anchors { bottom: parent.bottom; bottomMargin: 8 } strong: true; color: Look.mute; text: qsTr("Available") }
                Btn { anchors { right: parent.right; bottom: parent.bottom; bottomMargin: 4 } label: Devices.searching ? qsTr("Stop looking") : qsTr("Look for devices"); onTapped: Devices.search(!Devices.searching) }
            }
            Repeater { model: Devices.found; MenuRow { required property var modelData; width: col.width; enabled: Devices.pairing === ""; icon: modelData.icon; label: modelData.name; note: Devices.pairing === modelData.path ? qsTr("Pairing…") : ""; onTapped: Devices.pair(modelData.path) } }
            Label { visible: !Devices.found.length; width: parent.width; topPadding: 10; bottomPadding: 10; wrapMode: Text.Wrap; color: Look.mute; text: Devices.searching ? qsTr("Looking… Put the device in pairing mode, close to the device.") : qsTr("Put the device in pairing mode, then tap Look for devices.") }
            Label { topPadding: 20; bottomPadding: 6; strong: true; color: Look.mute; text: qsTr("This device") }
            Setting { width: col.width; label: qsTr("Name"); note: Devices.btName; Btn { label: qsTr("Rename"); onTapped: root.ask({ title: qsTr("Bluetooth name"), text: qsTr("What other devices see."), fields: [{ label: qsTr("Name"), value: Devices.btName }], ok: qsTr("Rename"), done: v => { Devices.btName = v[0]; return "" } }) } }
            Setting { width: col.width; label: qsTr("Visible to others"); note: Devices.discoverable ? qsTr("For three minutes. Pair from the other device now.") : qsTr("To pair from the other device"); Switch { on: Devices.discoverable; label: qsTr("Visible to others"); onTapped: Devices.discoverable = !Devices.discoverable } }
        }
        Column { // one paired device
            visible: !!root.dev; width: parent.width
            Tap { width: parent.width; height: 48; label: qsTr("All devices"); onTapped: root.path = ""; Icon { name: "left"; size: 22; anchors.verticalCenter: parent.verticalCenter } Label { x: 30; anchors.verticalCenter: parent.verticalCenter; px: 18; strong: true; text: root.dev?.name ?? "" } }
            Setting { width: parent.width; label: root.dev?.connected ? qsTr("Connected") : qsTr("Not connected"); note: (root.dev?.battery ?? -1) >= 0 ? qsTr("Battery %1%").arg(root.dev.battery) : ""; Btn { label: root.dev?.connected ? qsTr("Disconnect") : qsTr("Connect"); onTapped: Devices.connectDevice(root.path, !root.dev.connected) } }
            Setting { width: parent.width; label: qsTr("Connect by itself"); note: qsTr("When it's switched on close by"); Switch { on: !!root.dev?.automatic; label: qsTr("Connect by itself"); onTapped: Devices.trust(root.path, !on) } }
            Item { width: 1; height: 16 }
            Btn { big: true; label: qsTr("Forget this device"); onTapped: { const d = root.dev; root.ask({ title: qsTr("Forget %1?").arg(d.name), text: qsTr("You have to pair it again to use it."), ok: qsTr("Forget"), run: () => { root.path = ""; Devices.unpair(d.path) } }) } }
        }
    }
}
