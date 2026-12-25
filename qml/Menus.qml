// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

// What drops down from the bar.
Item {
    id: root
    property string menu: ""
    readonly property var near: [...Devices.paired, ...Devices.found.map(d => Object.assign({ fresh: true }, d))]
    readonly property int most: Math.min(6, Math.floor((height - 200) / 52)) // rows of a list
    readonly property var heights: ({ light: 66, bt: 48 + 28 + 52 + (Devices.bluetooth ? Math.min(most, near.length) * 52 : 0), sound: 66 + Devices.outputs.length * 52, wifi: 48 + 28 + 52 + Math.min(most, Devices.networks.length) * 52, power: (Tablet.session ? 6 : 2) * 52 + 16 })
    signal shut
    signal picked(string kind, string name) // from the power menu, or the settings of one of these
    signal join(var net)
    onMenuChanged: {
        if (menu === "wifi") Devices.look()
        if (menu === "bt" && !Devices.paired.some(d => d.connected)) Devices.search(true) // looking around makes music stutter
        else if (menu !== "bt" && was === "bt") Devices.search(false)
        was = menu
    }
    property string was
    visible: menu !== ""
    MouseArea { anchors { fill: parent; topMargin: 54 } onClicked: root.shut() }
    Rectangle {
        y: 58; x: root.menu === "light" ? 8 : parent.width - width - 8
        visible: height > 0; width: 310; height: root.heights[root.menu] ?? 0; radius: 8; color: Look.paper; border { width: 2; color: Look.line }
        MouseArea { anchors.fill: parent }
        Row {
            visible: root.menu === "light"; anchors.centerIn: parent; spacing: 10
            Icon { name: "bulb"; size: 21; anchors.verticalCenter: parent.verticalCenter }
            Slide { width: 190; label: qsTr("Brightness"); value: Tablet.brightness / 100; onMoving: to => Tablet.brightness = Math.round(to * 100) }
            Label { width: 48; strong: true; horizontalAlignment: Text.AlignRight; anchors.verticalCenter: parent.verticalCenter; text: Tablet.brightness + "%" }
        }
        Column {
            visible: root.menu === "sound"; x: 14; y: 11; width: parent.width - 28
            Row {
                spacing: 10
                Icon { name: "vol"; size: 21; anchors.verticalCenter: parent.verticalCenter }
                Slide { width: 190; label: qsTr("Volume"); value: Devices.volume / 100; onMoving: to => Devices.volume = Math.round(to * 100) }
                Label { width: 48; strong: true; horizontalAlignment: Text.AlignRight; anchors.verticalCenter: parent.verticalCenter; text: Devices.volume + "%" }
            }
            Repeater { model: Devices.outputs; MenuRow { required property var modelData; width: parent.width; label: modelData.name; icon: modelData.on ? "check" : ""; onTapped: Devices.useOutput(modelData.sink, modelData.port) } }
        }
        component Head: Item {
            property string title
            property string note
            property alias on: sw.on
            signal flip
            width: parent.width; height: 56
            Column {
                width: parent.width - 70; anchors.verticalCenter: parent.verticalCenter
                Label { width: parent.width; strong: true; text: parent.parent.title }
                Label { visible: text !== ""; width: parent.width; px: 12.5; color: Look.mute; text: parent.parent.note }
            }
            Switch { id: sw; label: parent.title; anchors { right: parent.right; verticalCenter: parent.verticalCenter } onTapped: parent.flip() }
        }
        Column {
            visible: root.menu === "wifi"; x: 14; y: 10; width: parent.width - 28
            Head { title: qsTr("Wi-Fi"); on: Devices.wifi; note: !Devices.wifi ? qsTr("Off. Books on the device still work") : Devices.looking && !Devices.networks.length ? qsTr("Looking for networks…") : Devices.network === "" ? qsTr("Not connected") : ""; onFlip: Devices.wifi = !Devices.wifi }
            ListView { width: parent.width; height: Math.min(root.most, count) * 52; clip: true; boundsBehavior: Flickable.StopAtBounds; model: Devices.networks; delegate: MenuRow { required property var modelData; width: ListView.view.width; net: modelData; onTapped: root.join(modelData) } }
            MenuRow { width: parent.width; icon: "gear"; label: qsTr("Wi-Fi settings"); onTapped: { root.shut(); root.picked("wifi", "") } }
        }
        Column {
            visible: root.menu === "bt"; x: 14; y: 10; width: parent.width - 28
            Head { title: qsTr("Bluetooth"); on: Devices.bluetooth; note: !Devices.bluetooth ? qsTr("Off") : Devices.searching ? qsTr("Looking for devices…") : ""; onFlip: { const on = !Devices.bluetooth; Devices.bluetooth = on } }
            ListView {
                visible: Devices.bluetooth; width: parent.width; height: Math.min(root.most, count) * 52; clip: true; boundsBehavior: Flickable.StopAtBounds; model: root.near
                delegate: MenuRow {
                    required property var modelData
                    width: ListView.view.width; label: modelData.name; icon: modelData.connected ? "check" : modelData.icon
                    note: Devices.pairing === modelData.path ? qsTr("Pairing…") : modelData.fresh ? qsTr("Tap to pair") : modelData.connected ? (modelData.battery >= 0 ? qsTr("Connected, battery %1%").arg(modelData.battery) : qsTr("Connected")) : qsTr("Paired")
                    enabled: Devices.pairing === ""
                    onTapped: if (modelData.fresh) Devices.pair(modelData.path); else Devices.connectDevice(modelData.path, !modelData.connected)
                }
            }
            MenuRow { width: parent.width; icon: "gear"; label: qsTr("Bluetooth settings"); onTapped: { root.shut(); root.picked("bt", "") } }
        }
        Column {
            visible: root.menu === "power"; x: 14; y: 8; width: parent.width - 28
            Repeater {
                model: !Tablet.session ? [["gear", qsTr("Settings")], ["logout", qsTr("Close")]] : [["gear", qsTr("Settings")], ["lock", qsTr("Lock")], ["suspend", qsTr("Suspend")], ["logout", qsTr("Log out")], ["restart", qsTr("Restart")], ["power", qsTr("Shut down")]]
                MenuRow {
                    required property var modelData
                    width: parent.width; label: modelData[1]; icon: modelData[0]
                    onTapped: { root.shut(); root.picked(modelData[0], modelData[1]) }
                }
            }
        }
    }
}
