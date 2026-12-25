// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

Tap {
    id: root
    property string icon
    property string note
    property var net: null // a Wi-Fi network
    label: net?.ssid ?? ""
    implicitHeight: 52; opacity: enabled ? 1 : 0.4
    readonly property string sub: !net ? note : Devices.joining === net.ssid ? qsTr("Connecting…") : net.on ? qsTr("Connected") : net.uuid ? qsTr("Saved") : ""
    Rectangle { anchors.fill: parent; color: root.held ? Look.fill : "transparent" }
    Rectangle { visible: root.y > 0; width: parent.width; height: 1; color: Look.rule }
    Icon { anchors.verticalCenter: parent.verticalCenter; name: !root.net ? root.icon : root.net.signal > 60 ? "wifi" : root.net.signal > 30 ? "wifi2" : "wifi1" }
    Column {
        x: 38; anchors.verticalCenter: parent.verticalCenter; width: parent.width - 38 - (mark.visible ? 28 : 0)
        Label { width: parent.width; px: 15.5; strong: true; text: root.label }
        Label { visible: text !== ""; width: parent.width; px: 12; color: Look.mute; text: root.sub }
    }
    Icon { id: mark; visible: !!root.net && (root.net.on || root.net.secure); size: 19; name: root.net?.on ? "check" : "lock"; anchors { right: parent.right; rightMargin: 2; verticalCenter: parent.verticalCenter } }
}
