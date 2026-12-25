// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

Item {
    id: root
    property int tab: 0
    property var shelf: null // an open shelf
    property var group: null // an open group of notes
    property bool seeking: false
    readonly property string opened: shelf?.name ?? group?.name ?? ""
    property int page: 0
    readonly property bool wide: width > height
    readonly property bool tiles: Look.saved.covers || tab === 4 // drawings are always pictures
    readonly property bool showsShelves: tab === 1 && !shelf
    readonly property var items: showsShelves ? Lib.shelves : tab === 4 ? Drawings.list : tab > 1 ? [] : shelf ? Lib.books.filter(b => b.shelf === shelf.shelf) : Lib.books
    readonly property int lines: wide ? 2 : 3 // of covers
    readonly property int names: Math.max(1, Math.floor((height - 100) / 49))
    readonly property int per: tiles ? lines * grid.columns : names * (wide ? 2 : 1)
    readonly property int pages: Math.max(1, Math.ceil(items.length / per))
    readonly property var shown: items.slice(page * per, page * per + per)
    signal open(string id)
    signal files
    signal note(string id)
    signal draw(string id) // empty: a new one
    signal ask(var q)
    signal info(var book)
    signal say(string what)
    function named(name) { page = 0; shelf = Lib.shelves.find(s => s.shelf === name.trim()) ?? null }
    function newShelf() { ask({ title: qsTr("New bookshelf"), fields: [{ label: qsTr("Name") }], ok: qsTr("Create"), done: v => { if (!Lib.addShelf(v[0])) return qsTr("That name can't be used."); named(v[0]); return "" } }) }
    function renameShelf() { const s = shelf.shelf; ask({ title: qsTr("Rename this bookshelf"), fields: [{ label: qsTr("Name"), value: s }], ok: qsTr("Rename"), done: v => { if (v[0].trim() !== s) { if (!Lib.renameShelf(s, v[0])) return qsTr("That name can't be used."); named(v[0]) } return "" } }) }
    function dropShelf() { const s = shelf.shelf; ask({ title: qsTr("Delete the bookshelf %1?").arg(s), text: qsTr("Its books stay on the device, under Not on a shelf."), ok: qsTr("Delete"), run: () => { shelf = null; page = 0; if (!Lib.removeShelf(s)) say(qsTr("Other files are left in that folder, so it stays")) } }) }
    function fillShelf() {
        const s = shelf.shelf, all = Lib.books.filter(b => b.shelf !== s)
        if (!all.length) return say(qsTr("All your books are on this shelf already"))
        ask({ title: qsTr("Add to %1").arg(s), many: true, options: all.map(b => ({ name: b.title, note: b.shelf })), done: l => { for (const i of l) if (!Lib.moveTo(all[i].id, s)) say(qsTr("Couldn't move %1").arg(all[i].title)) } })
    }
    function dressShelf() {
        const s = shelf.shelf, books = Lib.books.filter(b => b.shelf === s && b.cover), now = Lib.shelves.find(x => x.shelf === s), at = books.findIndex(b => b.id === now?.coverBook)
        const path = () => ask({ title: qsTr("Picture for %1").arg(s), text: qsTr("A small copy is kept, so the file may move later."), fields: [{ label: qsTr("Path"), value: "~/", example: "~/Pictures/whale.jpg" }], ok: qsTr("Use it"), done: v => Lib.setShelfPicture(s, v[0]) })
        ask({ title: qsTr("Picture for %1").arg(s), options: [{ name: qsTr("No picture") }, ...books.map(b => ({ name: b.title })), { name: qsTr("A picture file…") }], current: at >= 0 ? at + 1 : now?.cover ? books.length + 1 : 0, done: i => {
            if (i <= books.length) return Lib.setShelfCover(s, i ? books[i - 1].id : "")
            const l = Lib.pictures(); if (!l.length) return path()
            ask({ title: qsTr("Picture file"), options: [{ name: qsTr("Type a path…") }, ...l], done: j => { if (!j) return path(); const why = Lib.setShelfPicture(s, l[j - 1].path); if (why) say(why) } })
        } })
    }
    function appeared(before) { group = { kind: "notebook", name: Notes.notebooks.find(n => !before.includes(n)) ?? "" } } // its name may have been tidied up
    function newNotebook() { ask({ title: qsTr("New notebook"), fields: [{ label: qsTr("Name") }], ok: qsTr("Create"), done: v => { const l = [...Notes.notebooks]; if (!Notes.addNotebook(v[0])) return qsTr("That name can't be used."); appeared(l); return "" } }) }
    function renameNotebook() { const g = group.name; ask({ title: qsTr("Rename this notebook"), fields: [{ label: qsTr("Name"), value: g }], ok: qsTr("Rename"), done: v => { if (v[0].trim() !== g) { const l = [...Notes.notebooks]; if (!Notes.renameNotebook(g, v[0])) return qsTr("That name can't be used."); appeared(l) } return "" } }) }
    function dropNotebook() { const g = group.name; ask({ title: qsTr("Delete the notebook %1?").arg(g), text: qsTr("Its notes stay, without a notebook."), ok: qsTr("Delete"), run: () => { group = null; if (!Notes.removeNotebook(g)) say(qsTr("Other files are left in that folder, so it stays")) } }) }
    function fillNotebook() {
        const g = group.name, l = Notes.list.filter(n => n.notebook !== g), short = t => t && t.length > 16 ? t.slice(0, 15) + "…" : t ?? ""
        if (!l.length) return say(qsTr("All your notes are in this notebook already"))
        ask({ title: qsTr("Add to %1").arg(g), many: true, options: l.map(n => ({ name: (n.text || n.quote || n.source || qsTr("Voice memo")).split("\n")[0], note: short(n.notebook || n.title) })), done: m => { for (const i of m) if (!Notes.file(l[i].id, g)) say(qsTr("Couldn't move a note")) } })
    }
    // Lives here, not in the tile: opening a shelf removes the tile that was tapped.
    function pick(item) { if (showsShelves) { page = 0; shelf = item } else if (tab === 4) draw(item.id); else open(item.id) }
    onPagesChanged: page = Math.min(page, pages - 1)

    Row {
        x: 10; height: 52; visible: root.opened === ""
        Repeater {
            model: [qsTr("Recent"), qsTr("Bookshelves"), qsTr("Notes"), qsTr("Memos"), qsTr("Drawings"), qsTr("Terminal")]
            Tap {
                required property int index
                required property string modelData
                visible: index !== 4 || Tablet.session // drawing puts a bar of its own over the whole screen
                width: t.implicitWidth + (Look.k > 1 ? 8 : 14); height: 52; label: modelData
                onTapped: { root.tab = index; root.shelf = root.group = null; root.seeking = false; root.page = 0 }
                Label { id: t; anchors.centerIn: parent; strong: true; text: parent.modelData; color: root.tab === parent.index ? Look.ink : Look.mute }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 3; color: root.tab === parent.index ? Look.ink : "transparent" }
            }
        }
    }
    Tap { // an open shelf: its name takes the place of the tabs
        visible: root.opened !== ""; x: 10; width: Math.min(shelfName.implicitWidth + 40, parent.width - tools.width - 24); height: 52; label: root.group ? qsTr("All notes") : qsTr("All bookshelves"); onTapped: { root.shelf = root.group = null; root.seeking = false; root.page = 0 }
        Icon { anchors.verticalCenter: parent.verticalCenter; name: "left"; size: 22 }
        Label { id: shelfName; x: 30; width: parent.width - 30; anchors.verticalCenter: parent.verticalCenter; strong: true; px: 17; text: root.opened }
    }
    Row {
        id: tools
        anchors { right: parent.right; rightMargin: 10 } y: 4
        IconButton {
            side: 44; visible: root.tab > 0 && root.tab < 5 && (!root.shelf || root.shelf.shelf !== "") && !(root.tab === 3 && Memos.recording); icon: "plus"
            label: root.shelf ? qsTr("Add books to this shelf") : ["", qsTr("New bookshelf"), qsTr("New note"), qsTr("Record a memo"), qsTr("New drawing")][root.tab] ?? ""
            onTapped: if (root.shelf) root.fillShelf(); else if (root.tab === 1) root.newShelf(); else if (root.tab === 2) root.note(Notes.add("", "", root.group?.kind === "book" ? { title: root.group.name } : {}, root.group?.kind === "notebook" ? root.group.name : "")); else if (root.tab === 4) root.draw(""); else { Player.hush(); Memos.record() }
        }
        IconButton { side: 44; visible: root.tab === 2; icon: "search"; on: root.seeking; label: qsTr("Search your notes"); onTapped: root.seeking = !root.seeking }
        IconButton { side: 44; visible: root.group?.kind === "notebook"; icon: "list"; label: qsTr("Add notes you have"); onTapped: root.fillNotebook() }
        IconButton { side: 44; visible: root.group?.kind === "notebook"; icon: "pen"; label: qsTr("Rename this notebook"); onTapped: root.renameNotebook() }
        IconButton { side: 44; visible: root.group?.kind === "notebook"; icon: "trash"; label: qsTr("Delete this notebook"); onTapped: root.dropNotebook() }
        IconButton { side: 44; visible: !!root.shelf?.shelf; icon: "picture"; label: qsTr("Choose this shelf's picture"); onTapped: root.dressShelf() }
        IconButton { side: 44; visible: !!root.shelf?.shelf; icon: "pen"; label: qsTr("Rename this shelf"); onTapped: root.renameShelf() }
        IconButton { side: 44; visible: !!root.shelf?.shelf; icon: "trash"; label: qsTr("Delete this shelf"); onTapped: root.dropShelf() }
        IconButton { side: 44; visible: !root.group; icon: "folder"; label: qsTr("Files"); onTapped: root.files() }
        IconButton { side: 44; visible: root.tab < 2; icon: root.tiles ? "list" : "grid"; label: root.tiles ? qsTr("Show as a list") : qsTr("Show covers"); onTapped: { Look.saved.covers = !Look.saved.covers; root.page = 0 } }
    }

    Label {
        visible: !root.items.length && (root.tab < 2 || root.tab === 4); anchors.centerIn: parent; width: 420; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; color: Look.mute; px: 17
        text: root.tab === 4 ? qsTr("No drawings yet. Tap + to make one.") : root.shelf ? qsTr("This shelf is empty. Tap + to add books.") : root.showsShelves && Lib.books.length ? qsTr("No bookshelves yet. Tap + to make one.") : Lib.scanning ? qsTr("Looking for books…") : qsTr("No books yet. Copy EPUB or PDF files into %1 and they appear here.").arg(Lib.folder)
    }

    Grid { // covers
        id: grid
        readonly property real cell: width / columns
        readonly property real tile: Math.min(root.wide ? 118 : 144, ((root.height - 106) / root.lines - rowSpacing - 62 * Look.k) * 3 / 4) // smaller when the player takes some room
        visible: root.tiles; x: 14; y: 60; width: parent.width - 28
        columns: root.wide ? Math.max(3, Math.min(6, Math.floor(width / 150))) : 3; rowSpacing: root.wide ? 8 : 12
        Repeater {
            model: root.tiles ? root.shown : []
            Item {
                id: cell
                required property var modelData
                width: grid.cell; height: grid.tile * 4 / 3 + 62 * Look.k
                Tap {
                    width: grid.tile; height: parent.height; anchors.horizontalCenter: parent.horizontalCenter
                    label: cell.modelData.title ?? cell.modelData.name
                    onTapped: root.pick(cell.modelData); holds: root.tab < 2 && !root.showsShelves; onHeldLong: root.info(cell.modelData)
                    Cover { id: cover; visible: !root.showsShelves || !!cell.modelData.cover; width: parent.width; height: width * 4 / 3; marks: root.tab !== 4 && !root.showsShelves; whole: root.tab === 4; book: cell.modelData; opacity: parent.held ? 0.6 : 1 }
                    Rectangle {
                        visible: root.showsShelves && !cell.modelData.cover; anchors.fill: cover; color: Look.paper; border { width: 1.5; color: Look.line }
                        Icon { anchors.centerIn: parent; name: "books"; size: 54 }
                    }
                    Rectangle {
                        visible: root.showsShelves; anchors { top: cover.top; right: cover.right } width: Math.max(26, many.implicitWidth + 14); height: 24; color: Look.paper; border { width: 1.5; color: Look.line }
                        Label { id: many; anchors.centerIn: parent; strong: true; px: 13; text: cell.modelData.count ?? "" }
                    }
                    Label { id: name; y: cover.height + 6; width: parent.width; strong: true; px: root.wide ? 13 : 14; text: parent.label; wrapMode: Text.Wrap; maximumLineCount: 2 }
                    Label { anchors.top: name.bottom; width: parent.width; px: 12.5; color: Look.mute; text: cell.modelData.author ?? "" }
                }
            }
        }
    }
    Grid { // names only
        visible: !root.tiles; x: 14; y: 56; width: parent.width - 28
        columns: root.wide ? 2 : 1; columnSpacing: 28; flow: Grid.TopToBottom; rows: root.names
        Repeater {
            model: root.tiles ? [] : root.shown
            Tap {
                id: row
                required property var modelData
                width: root.wide ? (parent.width - 28) / 2 : parent.width; height: 49; label: modelData.title ?? modelData.name
                onTapped: root.pick(modelData); holds: root.tab < 2 && !root.showsShelves; onHeldLong: root.info(modelData)
                Rectangle { anchors.fill: parent; color: row.held ? Look.fill : "transparent" }
                Icon { x: 4; anchors.verticalCenter: parent.verticalCenter; size: 21; name: root.showsShelves ? "books" : row.modelData.audio ? "phones" : "book" }
                Label { x: 35; width: parent.width - 100; anchors.verticalCenter: parent.verticalCenter; px: 15.75; text: row.label }
                Label { anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter } strong: true; color: Look.mute; text: row.modelData.tag ?? row.modelData.count ?? "" }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.rule }
            }
        }
    }
    Loader { active: root.tab === 2; anchors { fill: parent; topMargin: 52 } sourceComponent: NotesView { group: root.group; seeking: root.seeking; onOpen: id => root.note(id); onEnter: g => { root.seeking = false; root.group = g } onNewNotebook: root.newNotebook() } }
    Loader { active: root.tab === 3; anchors { fill: parent; topMargin: 56 } sourceComponent: MemosView { onAsk: q => root.ask(q); onNote: id => root.note(id) } }
    Loader { // starts when first shown, then keeps running behind the other tabs
        id: term
        property bool wanted: false
        active: wanted; visible: root.tab === 5; anchors { fill: parent; topMargin: 52 } source: "TerminalView.qml"
        Connections { target: term.item; function onEnded() { term.wanted = false; root.tab = 0 } }
    }
    onTabChanged: if (tab === 5) term.wanted = true
    Label { visible: root.tab === 5 && term.status === Loader.Error; anchors.centerIn: parent; color: Look.mute; text: qsTr("The terminal couldn't start.") }
    Row {
        visible: root.pages > 1; anchors { right: parent.right; rightMargin: 12; bottom: parent.bottom }
        IconButton { side: 44; iconSize: 21; icon: "left"; label: qsTr("Previous page"); enabled: root.page > 0; onTapped: root.page-- }
        Label { anchors.verticalCenter: parent.verticalCenter; px: 13.5; color: Look.mute; text: qsTr("%1 of %2").arg(root.page + 1).arg(root.pages) }
        IconButton { side: 44; iconSize: 21; icon: "right"; label: qsTr("Next page"); enabled: root.page < root.pages - 1; onTapped: root.page++ }
    }
}
