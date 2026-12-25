// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick

Item {
    id: root
    property string label
    property alias text: input.text
    property alias input: input
    property bool secret: false
    property bool shown: false
    property string example
    height: 48
    Label { width: 104; anchors.verticalCenter: parent.verticalCenter; strong: true; text: root.label }
    Rectangle {
        anchors { left: parent.left; leftMargin: 108; right: parent.right; verticalCenter: parent.verticalCenter } height: 44; radius: 6; color: Look.paper; border { width: input.activeFocus ? 2.5 : 1.5; color: input.activeFocus ? Look.line : Look.rule }
        MouseArea { anchors.fill: parent; onClicked: input.forceActiveFocus() }
        Label { visible: input.text === ""; x: 12; anchors.verticalCenter: parent.verticalCenter; color: Look.mute; text: root.example }
        TextInput {
            id: input
            anchors { left: parent.left; right: eye.visible ? eye.left : parent.right; leftMargin: 12; rightMargin: 12; verticalCenter: parent.verticalCenter }
            clip: true; color: Look.ink; selectionColor: Look.ink; selectedTextColor: Look.paper; selectByMouse: true; font { family: Look.ui; pixelSize: 16 * Look.k }
            passwordCharacter: "•"
            echoMode: root.secret && !root.shown ? TextInput.Password : TextInput.Normal
            Accessible.name: root.label
        }
        Btn { id: eye; visible: root.secret; anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter } height: 36; label: root.shown ? qsTr("Hide") : qsTr("Show"); onTapped: root.shown = !root.shown }
    }
}
