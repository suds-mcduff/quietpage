// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

Item {
    id: root
    signal open(string id)
    signal sheet(string kind, var book)
    signal play(var item)
    signal addSource
    signal note(string id)
    signal draw(string id)
    signal ask(var q)
    property int at: 0 // 0: this device, then the servers
    property int kind: 0 // all, books, audiobooks, notes, drawings, memos
    readonly property var shown: {
        const books = Lib.books.filter(b => kind === 0 || (kind === 1 && !b.audio) || (kind === 2 && b.audio)).sort((a, b) => a.id.localeCompare(b.id)).map(b => ({ what: b.audio ? "phones" : "book", name: b.id, sub: Look.bytes(b.size), it: b }))
        const notes = kind !== 0 && kind !== 3 ? [] : Notes.list.map(n => ({ what: "list", name: (n.text || n.quote || n.source).split("\n")[0], sub: qsTr("Note, %1").arg(Look.stamp(n.when)), it: n }))
        const drawings = kind !== 0 && kind !== 4 ? [] : Drawings.list.map(d => ({ what: "pen", name: d.title, sub: qsTr("Drawing"), it: d }))
        const memos = kind !== 0 && kind !== 5 ? [] : Memos.list.map(m => ({ what: "mic", name: m.title, sub: qsTr("Voice memo, %1").arg(Look.bytes(m.size)), it: m }))
        return [...books, ...notes, ...drawings, ...memos]
    }
    function drop(row) {
        const id = row.it.id
        if (row.what === "book" || row.what === "phones") return sheet("delete", row.it)
        ask({ title: qsTr("Delete %1?").arg(row.name || qsTr("this note")), text: qsTr("This can't be undone."), ok: qsTr("Delete"), run: () => {
            if (row.what === "list") Notes.remove(id); else if (row.what === "pen") Drawings.remove(id); else { if (Player.book.id === Memos.path(id)) Player.close(); Memos.remove(id) } } })
    }
    function show(row) {
        const id = row.it.id
        if (row.what === "list") note(id); else if (row.what === "pen") draw(id); else if (row.what === "mic") Player.playFile(Memos.path(id), row.it.title, qsTr("Voice memo"), Math.max(0, row.it.length)); else open(id)
    }
    readonly property var server: at > 0 ? Sources.list[at - 1] : null
    function goTo(i) { at = i; if (i > 0) Sources.browse(Sources.list[i - 1].id) }
    Connections { target: Sources; function onListChanged() { if (root.at > Sources.list.length) root.at = 0 } }
    readonly property var space: { Lib.books; return Lib.storage() }
    Label { id: head; x: 16; y: 14; px: 22; strong: true; text: qsTr("Files") }
    Label { anchors { right: parent.right; rightMargin: 16; baseline: head.baseline } color: Look.mute; text: root.server ? root.server.addr : Lib.folder; elide: Text.ElideMiddle; width: Math.min(implicitWidth, 380) }
    Segments { id: tabs; x: 16; y: 54; width: parent.width - 32 - 52; options: [qsTr("This device"), ...Sources.list.map(s => s.name)]; current: root.at; onPicked: i => root.goTo(i) }
    IconButton { side: 46; icon: "plus"; label: qsTr("Add a source"); anchors { right: parent.right; rightMargin: 14; verticalCenter: tabs.verticalCenter } onTapped: root.addSource() }
    Loader { active: !!root.server; anchors { fill: parent; leftMargin: 16; rightMargin: 16; topMargin: 110 } sourceComponent: RemoteView { server: root.server; onPlay: i => root.play(i); onOpen: id => root.open(id); onInfo: i => root.sheet("info", i) } }
    Row {
        visible: !root.server; x: 16; y: 110; spacing: 7
        Repeater { model: [qsTr("All"), qsTr("Books"), qsTr("Audiobooks"), qsTr("Notes"), qsTr("Drawings"), qsTr("Memos")]; Btn { required property int index; required property string modelData; label: modelData; solid: root.kind === index; onTapped: root.kind = index } }
    }
    ListView {
        id: list
        anchors { fill: parent; leftMargin: 16; rightMargin: 16; topMargin: 158; bottomMargin: 54 }
        visible: !root.server
        clip: true; model: root.shown; boundsBehavior: Flickable.StopAtBounds
        delegate: Item {
            id: row
            required property var modelData
            width: list.width; height: 58
            Tap {
                label: qsTr("Open %1").arg(row.modelData.name); height: 57; anchors { left: parent.left; right: info.left }
                onTapped: root.show(row.modelData)
                Icon { anchors.verticalCenter: parent.verticalCenter; name: row.modelData.what; size: 21 }
                Column {
                    x: 31; width: parent.width - 36; anchors.verticalCenter: parent.verticalCenter
                    Label { width: parent.width; px: 15.75; text: row.modelData.name; elide: Text.ElideMiddle }
                    Label { px: 12; color: Look.mute; text: row.modelData.sub }
                }
            }
            IconButton { id: info; visible: !!row.modelData.it.file; side: 48; iconSize: 21; anchors { right: bin.left; verticalCenter: parent.verticalCenter } icon: "info"; label: qsTr("Info for %1").arg(row.modelData.name); onTapped: root.sheet("info", row.modelData.it) }
            IconButton { id: bin; side: 48; iconSize: 21; anchors { right: parent.right; verticalCenter: parent.verticalCenter } icon: "trash"; label: qsTr("Delete %1").arg(row.modelData.name); onTapped: root.drop(row.modelData) }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.rule }
        }
        Label { visible: !list.count; y: 10; color: Look.mute; text: Lib.scanning && root.kind < 3 ? qsTr("Looking for books…") : qsTr("Nothing here yet.") }
    }
    Rectangle {
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 18; rightMargin: 18; bottomMargin: 34 }
        visible: !root.server; height: 8; radius: 4; color: Look.paper; border { width: 1.5; color: Look.line }
        Rectangle { height: parent.height; radius: 4; color: Look.accent; width: parent.width * (1 - root.space.free / Math.max(1, root.space.total)) }
    }
    Label { visible: !root.server; x: 18; anchors { bottom: parent.bottom; bottomMargin: 10 } px: 13; color: Look.mute; text: qsTr("%1 free of %2").arg(Look.bytes(root.space.free)).arg(Look.bytes(root.space.total)) }
}
