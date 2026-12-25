// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick

Tap {
    id: root
    property bool on: false
    implicitWidth: 62; implicitHeight: 44
    Accessible.role: Accessible.CheckBox
    Accessible.checked: on
    Rectangle {
        anchors.centerIn: parent; width: 54; height: 30; radius: 15; color: root.on ? Look.ink : Look.paper; border { width: 2; color: Look.line }
        Rectangle { width: 18; height: 18; radius: 9; x: root.on ? 30 : 6; anchors.verticalCenter: parent.verticalCenter; color: root.on ? Look.paper : Look.ink }
    }
}
