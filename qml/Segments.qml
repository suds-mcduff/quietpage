// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick

Rectangle {
    id: root
    property var options: [] // labels
    property int current: 0
    signal picked(int index)
    implicitHeight: 46; radius: 6; color: Look.paper; border { width: 1.5; color: Look.line }
    Row {
        anchors.fill: parent
        Repeater {
            model: root.options
            Tap {
                required property int index
                required property string modelData
                width: root.width / root.options.length; height: root.height; label: modelData
                onTapped: root.picked(index)
                Rectangle { anchors { fill: parent; margins: 1.5 } radius: 4.5; visible: root.current === parent.index; color: Look.ink }
                Label { anchors.centerIn: parent; strong: true; text: parent.modelData; color: root.current === parent.index ? Look.paper : Look.ink }
            }
        }
    }
}
