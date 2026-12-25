// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

Item {
    id: root
    signal ask(var q)
    signal note(string id)
    readonly property var linked: { const m = {}; for (const n of Notes.list) if (n.memo) m[n.memo] = n; return m }
    function drop(m) { root.ask({ title: qsTr("Delete %1?").arg(m.title), text: qsTr("This can't be undone."), ok: qsTr("Delete"), run: () => { if (Player.book.id === Memos.path(m.id)) Player.close(); Memos.remove(m.id) } }) }
    ListView {
        id: list
        anchors { fill: parent; leftMargin: 16; rightMargin: 16; bottomMargin: panel.visible ? panel.height : 0 }
        model: Memos.list; clip: true; boundsBehavior: Flickable.StopAtBounds
        delegate: Item {
            id: row
            required property var modelData
            readonly property var from: root.linked[modelData.id]
            readonly property bool on: Player.book.id === Memos.path(modelData.id)
            width: list.width; height: 64
            Tap {
                label: qsTr("Play %1").arg(row.modelData.title); height: 63; anchors { left: parent.left; right: shows.left }
                enabled: !Memos.recording; onTapped: if (row.on) Player.toggle(); else Player.playFile(Memos.path(row.modelData.id), row.modelData.title, qsTr("Voice memo"), Math.max(0, row.modelData.length))
                Icon { x: 4; anchors.verticalCenter: parent.verticalCenter; size: 24; filled: true; name: row.on && Player.playing ? "pause" : "play"; opacity: parent.enabled ? 1 : 0.3 }
                Column {
                    x: 40; width: parent.width - 46; anchors.verticalCenter: parent.verticalCenter
                    Label { width: parent.width; px: 16; strong: true; text: row.modelData.title }
                    Label { width: parent.width; px: 13; color: Look.mute; text: (row.from ? row.from.source || qsTr("In a note") : Look.stamp(row.modelData.when)) + (row.modelData.length > 0 ? " · " + Look.hms(row.modelData.length).replace(/^0:/, "") : "") }
                }
            }
            IconButton { id: shows; visible: !!row.from; width: visible ? side : 0; side: 48; iconSize: 21; icon: "list"; label: qsTr("Show the note it belongs to"); anchors { right: pen.left; verticalCenter: parent.verticalCenter } onTapped: root.note(row.from.id) }
            IconButton { id: pen; side: 48; iconSize: 21; icon: "pen"; label: qsTr("Rename %1").arg(row.modelData.title); anchors { right: bin.left; verticalCenter: parent.verticalCenter }
                onTapped: root.ask({ title: qsTr("Rename this memo"), fields: [{ label: qsTr("Name"), value: row.modelData.title }], ok: qsTr("Rename"), done: v => Memos.rename(row.modelData.id, v[0]) ? "" : qsTr("That name can't be used.") }) }
            IconButton { id: bin; side: 48; iconSize: 21; icon: "trash"; label: qsTr("Delete %1").arg(row.modelData.title); anchors { right: parent.right; verticalCenter: parent.verticalCenter } onTapped: root.drop(row.modelData) }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.rule }
        }
    }
    Label { visible: !list.count && !Memos.recording; anchors.centerIn: parent; width: 420; px: 17; color: Look.mute; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: qsTr("No voice memos yet. Tap + to record one.") }
    Rectangle {
        id: panel
        visible: Memos.recording; anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 130; color: Look.paper
        Rectangle { width: parent.width; height: 1.5; color: Look.line }
        Column {
            anchors { left: parent.left; leftMargin: 24; right: end.left; rightMargin: 24; verticalCenter: parent.verticalCenter } spacing: 10
            Row { spacing: 10; Rectangle { width: 14; height: 14; radius: 7; color: Look.ink; anchors.verticalCenter: parent.verticalCenter } Label { px: 26; strong: true; text: Look.hms(Memos.elapsed) } }
            Rectangle { width: parent.width; height: 10; radius: 5; color: Look.rule; Rectangle { height: 10; radius: 5; color: Look.ink; width: Math.max(10, parent.width * Memos.level) } }
            Label { px: 13; color: Look.mute; text: qsTr("Recording. It goes on when the device is locked.") }
        }
        Btn { id: end; big: true; solid: true; label: qsTr("Stop"); anchors { right: parent.right; rightMargin: 24; verticalCenter: parent.verticalCenter } onTapped: Memos.stop() }
    }
}
