// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick

// Something to type, over the current screen, with the keyboard below it.
// q: { title, text, fields: [{ label, secret, value, example }], choices, ok }; retype: empty the fields after each try
Rectangle {
    id: root
    property var q: ({})
    property string problem
    signal answered(var values, int choice)
    signal closed
    function go() { const v = []; for (let i = 0; i < rows.count; i++) v.push(rows.itemAt(i).visible ? rows.itemAt(i).text : ""); answered(v, kind.current); if (q.retype) for (let i = 0; i < rows.count; i++) rows.itemAt(i).text = "" }
    color: "#73000000"
    MouseArea { anchors.fill: parent; onClicked: root.closed() }
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter; y: Math.max(8, (parent.height - (keys.visible ? keys.height : 0) - height) / 2)
        width: Math.min(520, parent.width - 24); height: all.height + 34; radius: 10; color: Look.paper; border { width: 2; color: Look.line }
        MouseArea { anchors.fill: parent }
        Column {
            id: all
            x: 20; y: 16; width: parent.width - 40; spacing: 8
            Label { width: parent.width; px: 20; strong: true; wrapMode: Text.Wrap; maximumLineCount: 2; text: root.q.title ?? "" }
            Label { visible: text !== ""; width: parent.width; wrapMode: Text.Wrap; color: Look.mute; text: root.q.text ?? "" }
            Label { visible: text !== ""; width: parent.width; wrapMode: Text.Wrap; strong: true; text: root.problem }
            Segments { id: kind; visible: options.length > 0; width: parent.width; options: root.q.choices ?? []; current: root.q.choice ?? 0; onPicked: i => current = i }
            Repeater {
                id: rows
                model: root.q.fields ?? []
                Field {
                    required property int index
                    required property var modelData
                    visible: !(modelData.secret && root.q.choices && kind.current === 0) // the first choice is a network without a password
                    width: all.width; label: modelData.label; secret: !!modelData.secret; example: modelData.example ?? ""
                    Component.onCompleted: { text = modelData.value ?? ""; if (index === 0) input.forceActiveFocus() }
                    input.onAccepted: { const n = rows.itemAt(index + 1); if (n && n.visible) n.input.forceActiveFocus(); else root.go() }
                }
            }
            Row {
                anchors.right: parent.right; spacing: 10
                Btn { visible: !root.q.told; big: true; label: qsTr("Cancel"); onTapped: root.closed() }
                Btn { big: true; solid: true; label: root.q.ok ?? qsTr("OK"); onTapped: root.go() }
            }
        }
    }
    Keyboard { id: keys; visible: rows.count > 0; anchors { left: parent.left; right: parent.right; bottom: parent.bottom } }
}
