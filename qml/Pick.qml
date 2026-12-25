// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick

// Choose one from a list, over the current screen.
Rectangle {
    id: root
    property string title
    property var options: [] // {name, note}
    property int current: -1
    property bool many: false // several can be marked, then Done
    property var marks: []
    signal picked(int index)
    signal marked(var indices)
    signal closed
    anchors.fill: parent; color: "#73000000"
    MouseArea { anchors.fill: parent; onClicked: root.closed() }
    Rectangle {
        anchors.centerIn: parent; width: 420; height: Math.min(parent.height - 40, 76 + (root.many ? 62 : 0) + root.options.length * 54); radius: 10; color: Look.paper; border { width: 2; color: Look.line }
        MouseArea { anchors.fill: parent }
        Label { x: 22; y: 20; px: 20; strong: true; text: root.title }
        ListView {
            id: list
            anchors { fill: parent; topMargin: 62; bottomMargin: root.many ? 74 : 12; leftMargin: 22; rightMargin: 22 }
            clip: true; boundsBehavior: Flickable.StopAtBounds; model: root.options
            Component.onCompleted: positionViewAtIndex(Math.max(0, root.current), ListView.Center)
            delegate: Tap {
                id: row
                required property int index
                required property var modelData
                width: list.width; height: 54; readonly property bool on: root.many ? root.marks.includes(index) : index === root.current
                label: modelData.name; onTapped: if (!root.many) root.picked(index); else root.marks = on ? root.marks.filter(i => i !== index) : [...root.marks, index]
                Rectangle { anchors.fill: parent; color: row.held ? Look.fill : "transparent" }
                Rectangle { visible: row.index > 0; width: parent.width; height: 1; color: Look.rule }
                Label { width: parent.width - 100; anchors.verticalCenter: parent.verticalCenter; strong: row.on; text: row.label }
                Label { anchors { right: parent.right; rightMargin: row.on ? 30 : 0; verticalCenter: parent.verticalCenter } px: 13; color: Look.mute; text: row.modelData.note ?? "" }
                Icon { visible: row.on; anchors { right: parent.right; verticalCenter: parent.verticalCenter } size: 21; name: "check" }
            }
        }
        Row {
            visible: root.many; spacing: 10; anchors { right: parent.right; rightMargin: 22; bottom: parent.bottom; bottomMargin: 16 }
            Btn { big: true; label: qsTr("Cancel"); onTapped: root.closed() }
            Btn { big: true; solid: true; enabled: root.marks.length > 0; opacity: enabled ? 1 : 0.3; label: root.marks.length ? qsTr("Add %1").arg(root.marks.length) : qsTr("Add"); onTapped: root.marked(root.marks) }
        }
    }
}
