// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Window
import Backend

Window {
    id: win
    property string screen_: "library"
    property var past: []
    property var sheet: null   // { kind, book }
    property string toast: ""
    property var after: null   // what to do once the drawing is put away
    readonly property real ratio: Screen.devicePixelRatio
    width: 600; height: 960; minimumWidth: 600; minimumHeight: 600; visible: true; title: "Quietpage"; color: Look.paper

    property var q: null       // a question with something to type or choose, see Ask.qml
    property string wrong: ""  // what is wrong with the answer
    property bool mini: true   // the floating player is open; closed, it is the headphones in the bar
    function ask(what) { // the drawing would cover it
        if (Drawings.active) { after = () => ask(what); Drawings.done(); return }
        wrong = ""; q = what
    }
    function answer(f, ...args) { const asked = q, p = f ? f(...args) : ""; if (p) wrong = p; else if (q === asked) q = null }
    function unask() { const f = q?.no; q = null; if (f) f() }
    function go(to) { if (to !== screen_) { past = [...past, screen_]; screen_ = to } bar.menu = "" }
    function home() { past = []; screen_ = "library"; bar.menu = ""; library.tab = 0; library.shelf = library.group = null; library.seeking = false; library.page = 0 }
    function back() {
        bar.menu = ""
        if (past.length) { screen_ = past[past.length - 1]; past = past.slice(0, -1) } // in this order: the Files page must not be dropped in between
        else { library.shelf = library.group = null; library.seeking = false }
    }
    function open(id) {
        sheet = null
        if (Lib.book(id).audio) { Player.play(id); go("player"); return }
        Open.open(id); Sources.checkPlace(id); reader.full = false; go("reader")
    }
    function listen(item) { Player.stream(item.id); go("player") }
    onQChanged: if (!q && screen_ === "note") notePage.item?.write()
    // A note or a voice memo about these words, or this moment of the audiobook.
    function record(id, about) { // for a note
        Player.hush(); const memo = Memos.record(about)
        if (memo === "" || !Notes.link(id, memo)) say(qsTr("Couldn't record a memo for this note"))
    }
    function quote(text, speak) {
        const id = Notes.add(text, qsTr("%1, %2%, %3").arg(Open.title).arg(Math.round(Open.progress * 100)).arg(new Date().toLocaleDateString(Qt.locale(), "d MMM yyyy")), Open.spot())
        Open.unpick()
        if (!id) say(qsTr("Couldn't save the note")); else if (speak) record(id, Open.title); else say(qsTr("Saved to Notes"))
    }
    function heard(speak) {
        const b = Player.book, t = Player.position, part = Player.chapters.length > 1 ? Player.chapters[Player.chapter]?.title : ""
        const id = Notes.add("", [b.title, part, Look.hms(t)].filter(x => x).join(", "), { book: b.id, title: b.title, audio: true, time: t })
        if (speak) record(id, b.title); else win.note(id)
    }
    function visit(n) { // where a note was made; the book may have moved to another shelf since
        const b = [Lib.book(n.book ?? ""), Lib.book(Sources.local(n.book ?? "")), ...Lib.books].find((b, i) => b.id && (i < 2 || (b.title === n.title && !!b.audio === !!n.audio)))
        if (n.audio && (b || Player.book.id === n.book)) { Player.visit(b?.id ?? n.book, n.time); go("player") }
        else if (b && !n.audio) { reader.full = false; Open.visit(b.id, n.chapter, n.within ?? 0); go("reader") }
        else say(qsTr("%1 isn't on this device").arg(n.title))
    }
    function refile() {
        const l = [...Notes.notebooks], put = b => { const id = Notes.file(noteId, b); if (id) noteId = id; else say(qsTr("Couldn't move this note")) }
        ask({ title: qsTr("Notebook"), options: [qsTr("No notebook"), ...l, qsTr("New notebook…")].map(n => ({ name: n })), current: l.indexOf(Notes.note(noteId).notebook) + 1, done: i => {
            if (i <= l.length) put(i ? l[i - 1] : "")
            else ask({ title: qsTr("New notebook"), fields: [{ label: qsTr("Name") }], ok: qsTr("Create"), done: v => { if (!Notes.addNotebook(v[0])) return qsTr("That name can't be used."); put(Notes.notebooks.find(b => !l.includes(b)) ?? ""); return "" } })
        } })
    }
    function note(id) { noteId = id; go("note") }
    function draw(id) { Drawings.setColours(Look.ink, Look.paper); if (id) Drawings.open(id); else Drawings.create(win.width, win.height - 108) }
    property string noteId
    function power(kind, name) {
        if (kind === "lock") { if (!lock()) say(qsTr("This device can't check your password, so it can't lock.")) }
        else if (kind === "suspend") suspend(false)
        else if (Drawings.active) { after = () => power(kind, name); Drawings.done() }
        else if (kind === "gear" || kind === "wifi" || kind === "bt") { go("settings"); if (kind !== "gear") settings.item.tab = kind === "wifi" ? 2 : 3 }
        else if (!Tablet.session) leave(kind)
        else sheet = { kind: kind, name: name }
    }
    function lock() { // an open drawing stays open beneath the lock screen
        Drawings.keep(); Lib.save(); bar.menu = ""; if (drawBar.item) drawBar.item.menu = ""
        if (!Lock.lock()) return false
        sheet = null; if (q) unask(); return true
    }
    function suspend(byItself) { // sound and recordings can't go on through it
        if (!Lock.on && (!byItself || Tablet.lockAfter >= 0)) lock()
        Memos.stop(); Player.hush(); Lib.save(); Tablet.suspend()
    }
    function leave(kind) {
        if (kind === "suspend") return suspend(false)
        if (Drawings.active) { after = () => leave(kind); Drawings.done(); return }
        Lib.save(); if (kind === "logout") Tablet.logOut(); else if (kind === "restart") Tablet.restart(); else Tablet.shutDown()
    }
    function join(net) {
        if (net.on || Devices.joining !== "") return
        if (net.company) say(qsTr("%1 needs a company sign-in, which Quietpage can't do").arg(net.ssid))
        else if (net.uuid) Devices.useSaved(net.uuid)
        else if (net.secure) askWifi(net.ssid, "", "")
        else Devices.join(net.ssid)
    }
    function askWifi(ssid, kind, problem) {
        ask({ title: ssid, text: problem, fields: [{ label: qsTr("Password"), secret: true }], ok: qsTr("Connect"), done: v => { if (v[0].length < 8) return qsTr("A Wi-Fi password has at least 8 characters."); Devices.join(ssid, v[0], kind); return "" } })
    }
    function shelve(book) {
        const l = Lib.shelves.filter(s => s.shelf !== "").map(s => s.shelf), put = s => { if (!Lib.moveTo(book.id, s)) say(qsTr("Couldn't move %1").arg(book.title)); else say(s ? qsTr("Moved to %1").arg(s) : qsTr("Taken off its shelf")) }
        ask({ title: qsTr("Bookshelf"), options: [qsTr("Not on a shelf"), ...l, qsTr("New bookshelf…")].map(n => ({ name: n })), current: book.shelf ? l.indexOf(book.shelf) + 1 : 0, done: i => {
            if (i <= l.length) put(i ? l[i - 1] : "")
            else ask({ title: qsTr("New bookshelf"), fields: [{ label: qsTr("Name") }], ok: qsTr("Create"), done: v => { if (!Lib.addShelf(v[0])) return qsTr("That name can't be used."); put(v[0].trim()); return "" } })
        } })
    }
    function say(what) { toast = what; gone.restart() }
    onScreen_Changed: {
        mini = screen_ !== "reader" // over a page it waits in the bar
        if (screen_ === "library") { Open.close(); Lib.changed() } // fresh progress on the covers
        was = screen_; root.forceActiveFocus()
    }
    property string was: "library"

    function shape() { Open.setView(Math.round(reader.page.width * ratio), Math.round(reader.page.height * ratio)) }
    Timer { id: settle; interval: 60; onTriggered: win.shape() }
    Connections { target: reader.page; function onWidthChanged() { settle.restart() } function onHeightChanged() { settle.restart() } }
    onRatioChanged: settle.restart()
    readonly property var style: [Look.font.id, Math.round(Look.saved.size * ratio), Look.ink, Look.paper]
    onStyleChanged: Open.setStyle(...style)
    Component.onCompleted: { Player.speed = Look.saved.speed; Open.setStyle(...style); shape() }

    Connections {
        target: Tablet
        function onFailed(what) { win.say(what) }
        function onLockDue() { if (!Lock.on) win.lock() }
        function onSuspendDue() { if (Player.playing || Memos.recording || Sources.fetching !== "") Tablet.later(); else win.suspend(true) }
        function onWondering() { Drawings.look() }
        function onPowerKey() {
            if (Tablet.asleep) return Tablet.wake()
            if (!Lock.on) win.lock()
            Tablet.darken()
        }
    }
    Connections {
        target: Drawings
        function onFailed(what) { win.say(what) }
        function onIdle(nothingNew) { if (nothingNew) Tablet.darken(); else Tablet.wake() }
        function onStateChanged() { Tablet.elsewhere = Drawings.active }
        function onClosed() { const f = win.after; win.after = null; if (f) f() }
    }
    Connections {
        target: Sources
        function onPlaceFound(id, progress, chapter, page, when) { if (Open.id === id && win.screen_ === "reader" && !win.sheet) win.sheet = { kind: "place", at: [progress, chapter, page], when: when } }
    }
    // Its own window, on top of Xournal++. A file, not a part of this one: it needs a module only the device has.
    Loader {
        id: drawBar
        active: Drawings.active; source: "DrawBar.qml"
        onLoaded: { item.picked.connect(win.power); item.join.connect(win.join); item.leave.connect(win.leave); item.memo.connect(() => { win.after = win.memos; Drawings.done() }) }
        onStatusChanged: if (status === Loader.Error) { win.say(qsTr("Drawing needs the layer-shell-qt package")); Drawings.done() }
    }
    Connections {
        target: Devices
        function onFailed(what) { win.say(what) }
        function onStepped(volume) { win.say(qsTr("Volume %1%").arg(volume)) }
        function onWrongPassword(ssid, kind) { if (kind === "open") win.say(qsTr("Couldn't connect to %1").arg(ssid)); else win.askWifi(ssid, kind, qsTr("Couldn't connect. Check the password and try again.")) }
        function onQuestion(kind, name, code) { // from a Bluetooth device being paired
            if (kind === "over") { if (win.q?.bt) win.q = null; return }
            const no = () => Devices.answer(false)
            if (kind === "show") win.ask({ bt: true, told: true, title: qsTr("Pair with %1").arg(name), text: qsTr("Type %1 on it, then press Enter.").arg(code) })
            else if (kind === "confirm") win.ask({ bt: true, title: qsTr("Pair with %1?").arg(name), text: code ? qsTr("Only if it shows the code %1 too.").arg(code) : "", ok: qsTr("Pair"), run: () => Devices.answer(true), no: no })
            else win.ask({ bt: true, title: qsTr("Pair with %1").arg(name), text: qsTr("Type the code it shows, or the one in its manual."), fields: [{ label: qsTr("Code") }], ok: qsTr("Pair"), done: v => { if (v[0].trim() === "") return qsTr("Type the code."); Devices.answer(true, v[0]); return "" }, no: no })
        }
    }
    Connections { target: Memos; function onFailed(what) { win.say(what) } function onKept(title) { win.say(qsTr("Saved %1").arg(title)) } }
    Connections { target: Clock; function onFailed(what) { win.say(what) } function onZoneChanged() { Date.timeZoneUpdated(); Look.now = new Date() } }
    Connections { target: Permit; function onChanged() { if (Permit.asking && Drawings.active) Drawings.done() } }
    Binding { target: Tablet; property: "locked"; value: Lock.on }
    Binding { target: Tablet; property: "screenAfter"; value: Tablet.charging ? Look.saved.offPlugged : Look.saved.offBattery }
    Binding { target: Tablet; property: "lockAfter"; value: Tablet.charging ? Look.saved.lockPlugged : Look.saved.lockBattery }
    Binding { target: Tablet; property: "suspendAfter"; value: Tablet.charging ? Look.saved.suspendPlugged : Look.saved.suspendBattery }
    function memos() { home(); library.tab = 3 }
    Connections { target: Sources; function onSay(what) { win.say(what) } }

    Item {
        id: root
        anchors.fill: parent; focus: true
        Keys.onPressed: e => {
            if (Lock.on) return
            if ((win.q || Permit.asking) && e.key !== Qt.Key_Escape) return
            if (win.screen_ === "reader" && (e.key === Qt.Key_Right || e.key === Qt.Key_PageDown || e.key === Qt.Key_Space)) reader.turn(1)
            else if (win.screen_ === "reader" && (e.key === Qt.Key_Left || e.key === Qt.Key_PageUp)) reader.turn(-1)
            else if (e.key === Qt.Key_Escape) { if (Permit.asking) Permit.refuse(); else if (win.q) win.unask(); else if (win.sheet) win.sheet = null; else win.back() }
            else return
            e.accepted = true
        }

        Item { // nothing here can be reached while the device is locked
        anchors.fill: parent; enabled: !Lock.on
        ReaderView {
            id: reader; anchors.fill: parent; visible: win.screen_ === "reader"; onSettings: win.go("settings")
            onQuote: (text, speak) => win.quote(text, speak)
        }
        Item {
            anchors { fill: parent; topMargin: bar.height; bottomMargin: (floating.visible || taping.visible) && win.screen_ !== "reader" ? floating.height + 8 : 0 }
            LibraryView { id: library; anchors.fill: parent; visible: win.screen_ === "library"; onOpen: id => win.open(id); onFiles: win.go("files"); onNote: id => win.note(id); onDraw: id => win.draw(id); onAsk: q => win.ask(q); onSay: what => win.say(what); onInfo: book => win.sheet = { kind: "info", book: book } }
            Loader { id: notePage; anchors.fill: parent; active: win.screen_ === "note"; sourceComponent: NoteView { note: win.noteId; onRefile: win.refile(); onSpeak: win.record(win.noteId, was.title || qsTr("Note")); onVisit: n => win.visit(n); onDone: win.back(); onDrop: win.sheet = { kind: "delnote" } } }
            // Kept while something is open on top, so you come back to the same spot.
            Loader { anchors.fill: parent; visible: win.screen_ === "files"; active: visible || win.past.includes("files"); sourceComponent: FilesView { onAddSource: { win.go("settings"); settings.item.add() } onPlay: item => win.listen(item); onOpen: id => win.open(id); onNote: id => win.note(id); onDraw: id => win.draw(id); onAsk: q => win.ask(q); onSheet: (kind, book) => win.sheet = { kind: kind, book: book } } }
            Loader { id: settings; anchors.fill: parent; visible: win.screen_ === "settings"; active: visible; sourceComponent: SettingsView { onAll: kind => win.go(kind + "s"); onAsk: q => win.ask(q); onJoin: net => win.join(net) } }
            Loader { anchors.fill: parent; active: win.screen_ === "player"; sourceComponent: PlayerView { onNote: speak => win.heard(speak) } }
            Loader { anchors.fill: parent; active: win.screen_ === "themes" || win.screen_ === "fonts"; sourceComponent: StylesView { theme: win.screen_ === "themes"; onSay: what => win.say(what) } }
        }
        Bar { id: bar; width: parent.width; visible: !reading || !reader.full; reading: win.screen_ === "reader"; full: reader.full; listening: win.screen_ === "player" || floating.visible; onListen: win.mini = true; onMemo: win.memos(); onDownload: { const l = Object.values(Sources.downloads); win.say(qsTr("Downloading %1, %2%").arg(Sources.fetching).arg(Math.max(...l)) + (l.length > 1 ? qsTr(", %1 more waiting").arg(l.length - 1) : "")) } onToggleFull: { menu = ""; reader.full = true } onHome: win.home(); onBack: win.back() }

        Mini {
            id: floating
            visible: Player.active && !Memos.recording && win.mini && win.screen_ !== "player" && !(win.screen_ === "reader" && reader.full)
            width: Math.min(560, parent.width - 16); anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: win.screen_ === "reader" ? 92 : 4 }
            onShow: win.go("player"); onSmaller: win.mini = false
        }
        Rec {
            id: taping
            visible: Memos.recording && !(win.screen_ === "library" && library.tab === 3)
            width: floating.width; anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: win.screen_ === "reader" && !reader.full ? 92 : 4 }
        }

        Menus { anchors.fill: parent; menu: bar.menu; onShut: bar.menu = ""; onPicked: (kind, name) => win.power(kind, name); onJoin: net => { bar.menu = ""; win.join(net) } }

        // questions and book details
        Rectangle {
            visible: !!win.sheet; anchors.fill: parent; color: "#73000000"
            MouseArea { anchors.fill: parent; onClicked: win.sheet = null }
            Rectangle {
                id: box
                readonly property string kind: win.sheet?.kind ?? ""
                readonly property var b: win.sheet?.book ?? ({})
                readonly property bool isInfo: kind === "info"
                readonly property bool remote: isInfo && !!b.src // on a server, maybe on the device too
                readonly property string local: remote ? Sources.local(b.id) : b.id ?? ""
                anchors.centerIn: parent; width: 460; height: inside.height + 42; radius: 10; color: Look.paper; border { width: 2; color: Look.line }
                MouseArea { anchors.fill: parent }
                Column {
                    id: inside
                    x: 22; y: 20; width: parent.width - 44; spacing: 14
                    Row {
                        spacing: 16; width: parent.width
                        Cover { visible: box.isInfo; width: 84; height: 112; marks: false; book: box.remote ? { title: box.b.title, cover: Sources.covers[box.b.id] } : box.b }
                        Label { width: parent.width - (box.isInfo ? 100 : 0); px: 20; strong: true; wrapMode: Text.Wrap; maximumLineCount: 4
                            text: box.isInfo ? box.b.title ?? "" : box.kind === "delete" ? qsTr("Delete %1?").arg(box.b.file) : box.kind === "delnote" ? qsTr("Delete this note?") : box.kind === "place" ? qsTr("You read on somewhere else") : qsTr("%1?").arg(win.sheet?.name ?? "") }
                    }
                    Label { visible: !box.isInfo; width: parent.width; wrapMode: Text.Wrap; color: Look.mute
                        text: box.kind === "delnote" ? (Notes.note(win.noteId).memo ? qsTr("Its voice memo stays under Memos. The note can't be brought back.") : qsTr("This can't be undone.")) : box.kind === "place" ? qsTr("On %1 you were at %2. This device is at %3%.").arg(Look.stamp(win.sheet.when)).arg(win.sheet.at[0] >= 0 ? Math.round(win.sheet.at[0] * 100) + "%" : qsTr("page %1").arg(win.sheet.at[2] + 1)).arg(Math.round(Open.progress * 100)) : box.kind === "delete" ? qsTr("This frees %1 on the device and can't be undone. Your reading position is kept in case you add the book again.").arg(Look.bytes(box.b.size ?? 0)) : qsTr("Your reading position is saved first.") }
                    Column {
                        visible: box.isInfo; width: parent.width; spacing: 5
                        Repeater {
                            model: box.isInfo ? [[box.b.share ? qsTr("Folder") : qsTr("Author"), box.b.author], [qsTr("Published"), box.b.date], [qsTr("Language"), box.b.language ? Qt.locale(box.b.language).nativeLanguageName : ""], [qsTr("Format"), box.b.format], [qsTr("Size"), box.b.size > 0 ? Look.bytes(box.b.size) : ""], [qsTr("Length"), box.b.duration > 0 ? Look.span(box.b.duration) : ""], [qsTr("Progress"), box.b.tag], [qsTr("Bookshelf"), box.remote ? "" : box.b.shelf], [qsTr("File"), box.local]].filter(r => r[1]) : []
                            Row {
                                required property var modelData
                                Label { width: 112; color: Look.mute; text: parent.modelData[0] }
                                Label { width: 300; wrapMode: Text.WrapAnywhere; maximumLineCount: 3; text: parent.modelData[1] }
                            }
                        }
                    }
                    Row {
                        anchors.right: parent.right; spacing: 10
                        Btn { big: true; label: box.isInfo ? qsTr("Close") : box.kind === "place" ? qsTr("Stay here") : qsTr("Cancel"); onTapped: win.sheet = null }
                        Btn { visible: box.isInfo && box.local !== ""; big: true; label: qsTr("Shelf"); Accessible.name: qsTr("Move to a bookshelf"); onTapped: { const b = Lib.book(box.local); win.sheet = null; win.shelve(b) } }
                        Btn { visible: box.isInfo && box.local !== ""; big: true; label: qsTr("Delete"); onTapped: win.sheet = { kind: "delete", book: Lib.book(box.local) } }
                        Btn {
                            big: true; solid: true; label: box.isInfo ? (box.local === "" ? qsTr("Download") : box.b.audio ? qsTr("Play") : qsTr("Open")) : box.kind === "delete" || box.kind === "delnote" ? qsTr("Delete") : box.kind === "place" ? qsTr("Go there") : (win.sheet?.name ?? "")
                            onTapped: {
                                const kind = box.kind, b = box.b, local = box.local, at = win.sheet.at
                                win.sheet = null
                                if (kind === "info") { if (local === "") Sources.download(b.id); else win.open(local) }
                                else if (kind === "delete") { if (Player.book.id === b.id) Player.close(); win.say(Lib.remove(b.id) ? qsTr("Deleted %1").arg(b.file) : qsTr("Couldn't delete %1").arg(b.file)) }
                                else if (kind === "place") Open.goTo(...at)
                                else if (kind === "delnote") { const id = win.noteId; win.noteId = ""; win.back(); Notes.remove(id) }
                                else win.leave(kind)
                            }
                        }
                    }
                }
            }
        }

        Loader { anchors.fill: parent; active: !!win.q; sourceComponent: win.q?.options ? choose : question }
        Component { id: choose; Pick { title: win.q?.title ?? ""; options: win.q?.options ?? []; many: !!win.q?.many; current: win.q?.current ?? -1; onClosed: win.unask(); onPicked: i => win.answer(win.q.done, i); onMarked: l => win.answer(win.q.done, l) } }
        Component { id: question; Ask { q: win.q ?? ({}); problem: win.wrong; onClosed: win.unask(); onAnswered: (v, choice) => win.answer(win.q.done ?? win.q.run, v, choice) } }
        Loader { // the system wants to be sure it's you
            anchors.fill: parent; active: Permit.asking
            sourceComponent: Ask { q: ({ title: qsTr("Your login password"), text: Permit.why, fields: [{ label: qsTr("Password"), secret: true }], ok: qsTr("Allow"), retype: true }); problem: Permit.problem; onClosed: Permit.refuse(); onAnswered: v => Permit.answer(v[0]) }
        }
        }
        Loader { anchors.fill: parent; active: Lock.on && !Drawings.active; sourceComponent: LockView { onLeave: kind => win.leave(kind) } }
        Rectangle {
            visible: win.toast !== ""; anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 100 }
            width: Math.min(parent.width - 40, note.implicitWidth + 32); height: 44; radius: 6; color: Look.ink
            Label { id: note; anchors.centerIn: parent; width: Math.min(implicitWidth, parent.width - 20); strong: true; color: Look.paper; text: win.toast }
            Timer { id: gone; interval: 2600; onTriggered: win.toast = "" }
        }
        Rectangle { anchors.fill: parent; visible: Tablet.asleep; color: "black" } // any touch wakes it
    }
}
