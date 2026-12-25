// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

// The servers you signed in to, and signing in to another.
Item {
    id: root
    property string adding: "" // type being added
    property string from: ""   // address to start with
    property var removing: null
    signal done
    function add(type, address) { from = address ?? ""; adding = type }
    Connections { target: Sources; function onAdded() { root.adding = ""; root.done() } }
    onAddingChanged: if (adding === "") { Sources.cancelSignIn(); root.forceActiveFocus() }
    Component.onDestruction: Sources.cancelSignIn()

    Flickable {
        visible: root.adding === ""; anchors.fill: parent; contentHeight: col.height + 20; clip: true; boundsBehavior: Flickable.StopAtBounds
        Column {
            id: col
            width: parent.width
            Repeater {
                model: Sources.list
                Item {
                    id: row
                    required property var modelData
                    width: col.width; height: 72
                    Icon { id: glyph; anchors.verticalCenter: parent.verticalCenter; name: "server" }
                    Column {
                        anchors { left: glyph.right; leftMargin: 12; right: acts.left; rightMargin: 8; verticalCenter: parent.verticalCenter }
                        Label { width: parent.width; strong: true; text: row.modelData.name }
                        Label { width: parent.width; px: 12.5; color: Look.mute; elide: Text.ElideMiddle; text: row.modelData.state === "signin" ? qsTr("Signed out") : row.modelData.state === "offline" ? qsTr("Can't be reached now") : (row.modelData.state === "ok" ? qsTr("Connected, %1") : "%1").arg(row.modelData.addr) }
                    }
                    Row {
                        id: acts; spacing: 8; anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        Btn { visible: row.modelData.state === "signin"; solid: true; label: qsTr("Sign in"); onTapped: root.add(row.modelData.type, row.modelData.addr) }
                        Btn { label: qsTr("Remove"); onTapped: root.removing = row.modelData }
                    }
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.rule }
                }
            }
            Label { topPadding: 18; bottomPadding: 6; strong: true; text: qsTr("Add a source") }
            Repeater {
                model: [["audiobookshelf", "Audiobookshelf", qsTr("Audiobooks and ebooks")], ["jellyfin", "Jellyfin", qsTr("Books, audiobooks and comics")], ["share", qsTr("Network share"), qsTr("SMB, NFS, SFTP or WebDAV folder")]]
                Item {
                    id: kind
                    required property var modelData
                    width: col.width; height: 68
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        Label { strong: true; text: kind.modelData[1] } Label { px: 12.5; color: Look.mute; text: kind.modelData[2] }
                    }
                    Btn { anchors { right: parent.right; verticalCenter: parent.verticalCenter } label: qsTr("Add"); Accessible.name: qsTr("Add %1").arg(kind.modelData[1]); onTapped: root.add(kind.modelData[0]) }
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.rule }
                }
            }
        }
    }

    Loader {
        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: keys.top } active: root.adding !== ""
        sourceComponent: Flickable {
            id: view
            contentHeight: form.height + 8; clip: true; boundsBehavior: Flickable.StopAtBounds
            function reveal(f) { const y = f.mapToItem(form, 0, 0).y; contentY = Math.max(0, Math.min(contentHeight - height, y - (height - f.height) / 2)) } // the field in use stays clear of the keyboard
        Column {
            id: form
            readonly property bool jf: root.adding === "jellyfin"
            readonly property bool share: root.adding === "share"
            readonly property bool named: share ? proto.current !== 1 && auth.on : true // has a username and password
            readonly property string title: share ? qsTr("Add a network share") : jf ? qsTr("Add Jellyfin") : qsTr("Add Audiobookshelf")
            function go() {
                if (where.text.trim() === "") return
                if (share) { const a = where.text.trim().replace(/\\/g, "/").replace(/^\/+/, ""); Sources.addShare(a.includes("://") ? a : ["smb", "nfs", "sftp", "https"][proto.current] + "://" + a, named ? who.text : "", named ? pass.text : "") }
                else if (who.text.trim() === "") { who.input.forceActiveFocus(); return }
                else Sources.signIn(root.adding, where.text, who.text, pass.text)
                view.contentY = 0
            }
            width: view.width; spacing: 2
            Component.onCompleted: { where.text = root.from; (root.from !== "" ? who : where).input.forceActiveFocus() }
            Item { // buttons and messages at the top, where the keyboard never covers them
                width: parent.width; height: 50
                Column {
                    anchors { left: parent.left; right: act.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
                    Label { width: parent.width; px: 18; strong: true; text: form.title }
                    Label { visible: text !== ""; width: parent.width; px: 13; strong: !Sources.busy; color: Sources.busy ? Look.mute : Look.ink; wrapMode: Text.Wrap; maximumLineCount: 2; text: Sources.problem !== "" ? Sources.problem : Sources.code !== "" ? qsTr("Waiting for you to approve it…") : Sources.busy ? (form.share ? qsTr("Looking…") : qsTr("Signing in…")) : "" }
                }
                Row {
                    id: act
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter } spacing: 10
                    Btn { label: qsTr("Cancel"); onTapped: root.adding = "" }
                    Btn { solid: true; visible: !Sources.busy; label: form.share ? qsTr("Add") : qsTr("Sign in"); onTapped: form.go() }
                }
            }
            Segments { id: proto; visible: form.share; width: parent.width; options: ["SMB", "NFS", "SFTP", "WebDAV"]; onPicked: i => current = i }
            Field { id: where; width: parent.width; label: qsTr("Address"); example: form.share ? ["nas/books", "nas/export/books", "nas/home/me/books", "nas/dav/books"][proto.current] : form.jf ? "media.example.net" : "listen.example.net"; enabled: !Sources.busy; input.onAccepted: form.named ? who.input.forceActiveFocus() : form.go(); input.onActiveFocusChanged: if (input.activeFocus) view.reveal(where) }
            Item {
                visible: form.share && proto.current !== 1; width: parent.width; height: 48
                Label { anchors.verticalCenter: parent.verticalCenter; strong: true; text: qsTr("Needs a sign-in") }
                Switch { id: auth; on: true; label: qsTr("Needs a sign-in"); anchors { right: parent.right; verticalCenter: parent.verticalCenter } onTapped: on = !on }
            }
            Field { id: who; visible: form.named; width: parent.width; label: qsTr("Username"); enabled: !Sources.busy; input.onAccepted: pass.input.forceActiveFocus(); input.onActiveFocusChanged: if (input.activeFocus) view.reveal(who) }
            Field { id: pass; visible: form.named; width: parent.width; label: qsTr("Password"); secret: true; enabled: !Sources.busy; input.onAccepted: form.go(); input.onActiveFocusChanged: if (input.activeFocus) view.reveal(pass) }
            Label { visible: text !== ""; width: parent.width; px: 13; topPadding: 4; wrapMode: Text.Wrap; color: Look.mute; text: !form.share ? "" : proto.current === 1 ? qsTr("NFS has no password. The NAS allows or blocks this device by its network address.") : form.named ? qsTr("Shares have no sign-in keys, so the password is kept on the device, in a file only you can read. Books are only ever copied from the share.") : "" }
            Btn { visible: form.jf && !Sources.busy && Sources.code === ""; label: qsTr("Use Quick Connect instead"); enabled: where.text.trim() !== ""; opacity: enabled ? 1 : 0.4; onTapped: { Sources.signIn("jellyfin", where.text, "", ""); root.forceActiveFocus(); view.contentY = 0 } }
            Label { visible: where.text.trim().startsWith("http://"); width: parent.width; px: 13; wrapMode: Text.Wrap; color: Look.mute; text: qsTr("This address isn't encrypted: others on the network could read what is sent.") }
            Label { visible: Sources.code !== ""; width: parent.width; topPadding: 10; wrapMode: Text.Wrap; text: qsTr("On your phone or PC, open Jellyfin, tap your user icon, choose Quick Connect and enter this code:") }
            Label { visible: Sources.code !== ""; width: parent.width; topPadding: 8; bottomPadding: 8; horizontalAlignment: Text.AlignHCenter; px: 40; strong: true; font.letterSpacing: 6; text: Sources.code }
        }
        }
    }
    Item { // only while typing an address
        id: keys
        anchors { bottom: parent.bottom; left: parent.left; right: parent.right; margins: -16; bottomMargin: 0 } height: board.item?.height ?? 0
        Loader { id: board; active: root.adding !== "" && Sources.code === ""; width: parent.width; sourceComponent: Keyboard {} }
    }

    Rectangle {
        visible: !!root.removing; anchors { fill: parent; margins: -16; topMargin: -112 } color: "#73000000"
        MouseArea { anchors.fill: parent; onClicked: root.removing = null }
        Rectangle {
            anchors.centerIn: parent; width: Math.min(440, parent.width - 32); height: ask.height + 42; radius: 10; color: Look.paper; border { width: 2; color: Look.line }
            MouseArea { anchors.fill: parent }
            Column {
                id: ask
                x: 22; y: 20; width: parent.width - 44; spacing: 14
                Label { width: parent.width; px: 20; strong: true; text: qsTr("Remove %1?").arg(root.removing?.name ?? "") }
                Label { width: parent.width; wrapMode: Text.Wrap; color: Look.mute; text: qsTr("The device signs out. Books you already downloaded stay on it, and nothing is removed from the server.") }
                Row {
                    anchors.right: parent.right; spacing: 10
                    Btn { big: true; label: qsTr("Cancel"); onTapped: root.removing = null }
                    Btn { big: true; solid: true; label: qsTr("Remove"); onTapped: { const id = root.removing.id; root.removing = null; Sources.remove(id) } }
                }
            }
        }
    }
}
