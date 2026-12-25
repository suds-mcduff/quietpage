// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick

Item {
    id: root
    property real value: 0   // 0..1, set from outside
    property real live: area.pressed ? area.at : value
    property string label
    signal moving(real to)
    signal released(real to)
    implicitHeight: 44
    Accessible.role: Accessible.Slider
    Accessible.name: label
    Rectangle {
        anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter }
        height: 6; radius: 3; color: Look.rule
        Rectangle { width: parent.width * root.live; height: parent.height; radius: 3; color: Look.accent }
    }
    Rectangle { x: (root.width - width) * root.live; anchors.verticalCenter: parent.verticalCenter; width: 24; height: 24; radius: 12; color: Look.accent; border { width: 2; color: Look.paper } }
    MouseArea {
        id: area
        property real at: 0
        function follow(x) { at = Math.max(0, Math.min(1, (x - 12) / (width - 24))) }
        anchors.fill: parent; preventStealing: true
        onPressed: m => { follow(m.x); root.moving(at) }
        onPositionChanged: m => { follow(m.x); root.moving(at) }
        onReleased: root.released(at)
    }
}
