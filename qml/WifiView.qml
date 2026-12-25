// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

Flickable {
    id: root
    signal ask(var q)
    signal join(var net)
    property string uuid // the saved network whose details are open
    readonly property var net: Devices.saved.find(s => s.uuid === uuid) ?? null
    contentHeight: col.height + 30; clip: true; boundsBehavior: Flickable.StopAtBounds
    Component.onCompleted: Devices.look()
    function byHand() {
        ask({ title: qsTr("Add a network"), text: qsTr("For a network that hides its name."), choices: [qsTr("No password"), "WPA2", "WPA3"], choice: 1, ok: qsTr("Connect"),
            fields: [{ label: qsTr("Name (SSID)") }, { label: qsTr("Password"), secret: true }],
            done: (v, c) => { if (v[0] === "") return qsTr("Type the network's name."); if (c > 0 && v[1].length < 8) return qsTr("A Wi-Fi password has at least 8 characters."); Devices.join(v[0], v[1], ["open", "wpa-psk", "sae"][c]); return "" } })
    }
    function address(n) {
        ask({ title: qsTr("Address on %1").arg(n.ssid), ok: qsTr("Save"), fields: [{ label: qsTr("IP address"), value: n.manual ? n.address : n.now, example: "192.168.1.50/24" }, { label: qsTr("Router"), value: n.gateway, example: "192.168.1.1" }, { label: qsTr("DNS"), value: n.dns, example: "192.168.1.1" }],
            done: v => v[0].trim() === "" || !Devices.setAddress(n.uuid, v[0], v[1], v[2]) ? qsTr("That doesn't look like an address.") : "" })
    }
    Column {
        id: col
        width: root.width
        Setting { visible: !root.net; width: parent.width; label: qsTr("Wi-Fi"); note: !Devices.wifi ? qsTr("Off") : Devices.joining !== "" ? qsTr("Connecting to %1…").arg(Devices.joining) : Devices.network !== "" ? qsTr("Connected to %1").arg(Devices.network) : qsTr("Not connected"); Switch { on: Devices.wifi; label: qsTr("Wi-Fi"); onTapped: Devices.wifi = !Devices.wifi } }
        Column {
            visible: !root.net && Devices.wifi; width: parent.width
            Item {
                width: parent.width; height: 54
                Label { anchors { bottom: parent.bottom; bottomMargin: 8 } strong: true; color: Look.mute; text: qsTr("In range") }
                Btn { anchors { right: parent.right; bottom: parent.bottom; bottomMargin: 4 } enabled: !Devices.looking; label: Devices.looking ? qsTr("Looking…") : qsTr("Look again"); onTapped: Devices.look() }
            }
            Repeater { model: Devices.networks; MenuRow { required property var modelData; width: col.width; net: modelData; onTapped: if (modelData.on) root.uuid = modelData.uuid; else root.join(modelData) } }
            Label { visible: !Devices.networks.length; height: 50; verticalAlignment: Text.AlignVCenter; color: Look.mute; text: Devices.looking ? "" : qsTr("No networks found.") }
        }
        Item { visible: !root.net; width: parent.width; height: 54; Label { anchors { bottom: parent.bottom; bottomMargin: 8 } strong: true; color: Look.mute; text: qsTr("Saved") } Btn { visible: Devices.wifi; anchors { right: parent.right; bottom: parent.bottom; bottomMargin: 4 } label: qsTr("Add by hand"); onTapped: root.byHand() } }
        Repeater { model: root.net ? [] : Devices.saved; Setting { required property var modelData; width: col.width; opens: true; label: modelData.ssid; note: (modelData.on ? qsTr("Connected") + ". " : "") + (modelData.automatic ? qsTr("Connects by itself") : qsTr("Only when you ask")); onTapped: root.uuid = modelData.uuid; Icon { name: "right"; size: 20 } } }

        Column { // one saved network
            visible: !!root.net; width: parent.width
            Tap { width: parent.width; height: 48; label: qsTr("All networks"); onTapped: root.uuid = ""; Icon { name: "left"; size: 22; anchors.verticalCenter: parent.verticalCenter } Label { x: 30; anchors.verticalCenter: parent.verticalCenter; px: 18; strong: true; text: root.net?.ssid ?? "" } }
            Setting { width: parent.width; label: root.net?.on ? qsTr("Connected") : qsTr("Not connected"); note: root.net?.on ? root.net.now : ""; Btn { visible: Devices.wifi; enabled: Devices.joining === ""; label: root.net?.on ? qsTr("Disconnect") : Devices.joining !== "" ? qsTr("Connecting…") : qsTr("Connect"); onTapped: root.net.on ? Devices.leave() : Devices.useSaved(root.uuid) } }
            Setting { width: parent.width; label: qsTr("Connect by itself"); note: qsTr("When this network is in range"); Switch { on: !!root.net?.automatic; label: qsTr("Connect by itself"); onTapped: Devices.setAutomatic(root.uuid, !on) } }
            Setting { width: parent.width; label: qsTr("Address"); note: root.net?.manual ? [root.net.address, qsTr("router %1").arg(root.net.gateway || "–"), qsTr("DNS %1").arg(root.net.dns || "–")].join(", ") : qsTr("Given by the router")
                Btn { visible: !!root.net?.manual; label: qsTr("Automatic"); onTapped: Devices.setAddress(root.uuid, "", "", "") }
                Btn { label: root.net?.manual ? qsTr("Change") : qsTr("Set by hand"); onTapped: root.address(root.net) } }
            Item { width: 1; height: 16 }
            Btn { big: true; label: qsTr("Forget this network"); onTapped: { const n = root.net; root.ask({ title: qsTr("Forget %1?").arg(n.ssid), text: qsTr("You need its password to connect again."), ok: qsTr("Forget"), run: () => { root.uuid = ""; Devices.forget(n.uuid) } }) } }
        }
    }
}
