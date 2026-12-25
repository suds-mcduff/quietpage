// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

// Notes by book and by notebook, the notes in one of those, or the ones a search finds.
Item {
    id: root
    property var group: null // { kind: "all", "book", "notebook" or "rest", name }
    property bool seeking: false
    signal open(string id)
    signal enter(var group)
    signal newNotebook
    readonly property var notes: Notes.list
    readonly property string wanted: seeking ? find.text.trim().toLowerCase() : ""
    readonly property bool overview: !group && wanted === ""
    readonly property var groups: {
        const count = new Map(), shelf = new Map(Notes.notebooks.map(n => [n, 0])); let rest = 0
        for (const n of notes) { if (n.title) count.set(n.title, (count.get(n.title) ?? 0) + 1); if (n.notebook) shelf.set(n.notebook, shelf.get(n.notebook) + 1); if (!n.title && !n.notebook) rest++ }
        const rows = (kind, m) => [...m].map(([name, n]) => ({ kind: kind, name: name, count: n }))
        return [...(notes.length ? [{ kind: "all", name: qsTr("All notes"), count: notes.length }] : []),
            ...(count.size ? [{ head: qsTr("Books") }, ...rows("book", count)] : []), // the book you noted something in last comes first
            { head: qsTr("Notebooks") }, ...rows("notebook", shelf), { kind: "new", name: qsTr("New notebook…") },
            ...(rest ? [{ head: qsTr("Others") }, { kind: "rest", name: qsTr("Not in a book or notebook"), count: rest }] : [])]
    }
    readonly property var shown: {
        if (overview) return []
        const g = group, l = notes.filter(n => (!g || g.kind === "all" || (g.kind === "book" ? n.title === g.name : g.kind === "notebook" ? n.notebook === g.name : !n.title && !n.notebook))
            && (wanted === "" || [n.text, n.quote, n.source, n.title, n.notebook].some(t => t && t.toLowerCase().includes(wanted))))
        const place = n => n.time ?? (n.chapter ?? -1) * 1000 + (n.within ?? 0) // in the order of the book
        return g?.kind === "book" ? l.sort((a, b) => !!a.audio - !!b.audio || place(a) - place(b)) : l
    }
    onSeekingChanged: { find.text = ""; if (seeking) find.input.forceActiveFocus() }
    function fill(list, rows) { const at = list.indexAt(10, list.contentY + 2); list.model = rows; if (at > 0) list.positionViewAtIndex(Math.min(at, rows.length - 1), ListView.Beginning) } // stays where it was
    onGroupsChanged: fill(outer, groups)
    onShownChanged: fill(inner, shown)
    Component.onCompleted: { fill(outer, groups); fill(inner, shown) }

    Field { id: find; visible: root.seeking; x: 22; y: 6; width: parent.width - 44; label: qsTr("Find"); example: qsTr("A word, a book, a chapter…") }
    ListView {
        id: outer
        visible: root.overview; anchors { fill: parent; leftMargin: 22; rightMargin: 22; topMargin: root.seeking ? 58 : 0; bottomMargin: root.seeking ? keys.height : 0 }
        clip: true; boundsBehavior: Flickable.StopAtBounds
        delegate: Item {
            id: line
            required property var modelData
            width: outer.width; height: modelData.head ? 46 : 54
            Label { visible: !!line.modelData.head; anchors { bottom: parent.bottom; bottomMargin: 8 } strong: true; color: Look.mute; text: line.modelData.head ?? "" }
            Tap {
                visible: !line.modelData.head; anchors.fill: parent; label: line.modelData.name ?? ""
                onTapped: if (line.modelData.kind === "new") root.newNotebook(); else root.enter(line.modelData)
                Rectangle { anchors.fill: parent; color: parent.held ? Look.fill : "transparent" }
                Icon { anchors.verticalCenter: parent.verticalCenter; size: 22; name: ({ book: "book", notebook: "folder", "new": "plus" })[line.modelData.kind] ?? "list" }
                Label { x: 36; width: parent.width - 110; anchors.verticalCenter: parent.verticalCenter; px: 16; strong: true; text: parent.label }
                Label { anchors { right: parent.right; rightMargin: 28; verticalCenter: parent.verticalCenter } color: Look.mute; text: line.modelData.count ?? "" }
                Icon { visible: line.modelData.kind !== "new"; anchors { right: parent.right; verticalCenter: parent.verticalCenter } size: 18; name: "right" }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.rule }
            }
        }
    }
    ListView {
        id: inner
        visible: !root.overview; anchors { fill: parent; topMargin: root.seeking ? 58 : 0; bottomMargin: root.seeking ? keys.height : 0 }
        clip: true; boundsBehavior: Flickable.StopAtBounds
        delegate: Tap {
            id: row
            required property var modelData
            width: inner.width; height: lines.height + 28; label: modelData.text || modelData.quote || qsTr("Voice memo")
            onTapped: root.open(modelData.id)
            Rectangle { anchors.fill: parent; color: row.held ? Look.fill : "transparent" }
            Column {
                id: lines
                x: 22; y: 14; width: parent.width - 44; spacing: 5
                Label { visible: text !== ""; width: parent.width; px: 17; wrapMode: Text.Wrap; maximumLineCount: 5; lineHeight: 1.25; font { family: Look.font.family; italic: true } text: row.modelData.quote }
                Label { visible: text !== ""; width: parent.width; strong: true; wrapMode: Text.Wrap; maximumLineCount: 4; text: row.modelData.text }
                Row { visible: !!row.modelData.memo; spacing: 6; Icon { size: 19; name: "mic" } Label { strong: true; text: (row.modelData.memo ?? "").replace(/\.opus$/, "") } }
                Label { width: parent.width; px: 13; color: Look.mute; text: [row.modelData.source || Look.stamp(row.modelData.when), root.group?.kind === "notebook" ? "" : row.modelData.notebook].filter(t => t).join(" · ") }
            }
            Rectangle { anchors { bottom: parent.bottom; left: parent.left; right: parent.right; leftMargin: 22; rightMargin: 22 } height: 1; color: Look.rule }
        }
    }
    Label {
        visible: !root.overview && !root.shown.length; anchors.horizontalCenter: parent.horizontalCenter; y: 130; width: 420; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; color: Look.mute; px: 17
        text: root.wanted !== "" ? qsTr("Nothing found.") : root.group?.kind === "notebook" ? qsTr("This notebook is empty. Tap + to write a note in it, or the list to add ones you have.") : qsTr("No notes here.")
    }
    Label { visible: root.overview && !root.notes.length; anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 220 } width: 420; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; color: Look.mute; px: 17; text: qsTr("No notes yet. Tap + to write one, or hold a finger on a page to save a quote.") }
    Keyboard { id: keys; visible: root.seeking; anchors { left: parent.left; right: parent.right; bottom: parent.bottom } }
}
