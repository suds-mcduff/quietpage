// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

// A voice memo being recorded, floating over the other screens like Mini.
Item {
    id: root
    height: 78
    Rectangle { anchors.fill: parent; radius: 15; color: Look.paper; border { width: 1; color: Look.line } }
    Rectangle {
        anchors { fill: parent; margins: 4 } radius: 11; color: Look.ink
        MouseArea { anchors.fill: parent }
        Icon { id: mic; x: 14; anchors.verticalCenter: parent.verticalCenter; name: "mic"; color: Look.paper }
        Column {
            anchors { left: mic.right; leftMargin: 14; right: stop.left; rightMargin: 16; verticalCenter: parent.verticalCenter } spacing: 7
            Label { width: parent.width; px: 15; strong: true; color: Look.paper; text: qsTr("Recording %1").arg(Look.hms(Memos.elapsed)) }
            Item { width: parent.width; height: 6; Rectangle { anchors.fill: parent; radius: 3; color: Look.paper; opacity: 0.3 } Rectangle { height: 6; radius: 3; color: Look.paper; width: Math.max(6, parent.width * Memos.level) } }
        }
        Tap {
            id: stop
            width: 84; height: 46; anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter } label: qsTr("Stop"); onTapped: Memos.stop()
            Rectangle { anchors.fill: parent; radius: 6; color: Look.paper; opacity: parent.held ? 0.7 : 1 }
            Label { anchors.centerIn: parent; strong: true; text: parent.label }
        }
    }
}
