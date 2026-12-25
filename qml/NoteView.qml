// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

// Writing one note. It saves itself.
Item {
    id: root
    property string note
    property var was: ({})
    signal done
    signal drop
    signal refile // into a notebook
    signal speak
    signal visit(var spot)
    readonly property bool placed: was.time !== undefined || was.chapter !== undefined
    readonly property string memo: was.memo ?? ""
    readonly property var voice: memo ? Memos.list.find(m => m.id === memo) : null
    readonly property bool on: !!voice && Player.book.id === Memos.path(memo)
    function write() { edit.forceActiveFocus() }
    onNoteChanged: was = Notes.note(note)
    Connections { target: Notes; function onChanged() { root.was = Notes.note(root.note) } }
    function save() { if (note !== "" && !Notes.write(note, edit.text)) problem.visible = true }
    Component.onCompleted: { was = Notes.note(note); edit.text = was.text; edit.cursorPosition = edit.length; edit.forceActiveFocus() }
    Component.onDestruction: save()
    Timer { id: later; interval: 1000; onTriggered: root.save() }

    IconButton { x: 8; y: 3; icon: "trash"; label: qsTr("Delete note"); onTapped: { later.stop(); root.drop() } }
    IconButton { x: 58; y: 3; icon: "folder"; label: qsTr("Put in a notebook"); onTapped: { root.save(); root.refile() } }
    IconButton { x: 108; y: 3; visible: root.memo === "" && !Memos.recording; icon: "mic"; label: qsTr("Add a voice memo"); onTapped: { root.save(); root.speak() } }
    Label { anchors.horizontalCenter: parent.horizontalCenter; y: 16; width: Math.min(implicitWidth, parent.width - 330); strong: true; text: problem.visible ? problem.text : root.was.notebook || qsTr("Note") }
    Label { id: problem; visible: false; opacity: 0; text: qsTr("Couldn't save this note") }
    Btn { anchors { right: parent.right; rightMargin: 14 } y: 8; solid: true; label: qsTr("Done"); onTapped: root.done() }
    Flickable {
        id: view
        anchors { fill: parent; topMargin: 60; bottomMargin: keys.height; leftMargin: 22; rightMargin: 22 }
        contentHeight: all.height + 20; clip: true; boundsBehavior: Flickable.StopAtBounds
        MouseArea { width: view.width; height: Math.max(view.height, all.height); onClicked: { edit.forceActiveFocus(); edit.cursorPosition = edit.length } }
        Column {
            id: all
            width: view.width; spacing: 14
            Label { visible: text !== ""; width: parent.width; px: 18; wrapMode: Text.Wrap; elide: Text.ElideNone; lineHeight: 1.3; font { family: Look.font.family; italic: true } text: root.was.quote ?? "" }
            Label { visible: text !== ""; width: parent.width; px: 13; color: Look.mute; wrapMode: Text.Wrap; maximumLineCount: 2; text: root.was.source ?? "" }
            Flow {
                visible: root.placed || !!root.voice; width: parent.width; spacing: 10
                Btn { visible: root.placed; label: root.was.audio ? qsTr("Play from %1").arg(Look.hms(root.was.time ?? 0)) : qsTr("Show in the book"); onTapped: root.visit(root.was) }
                Btn { visible: !!root.voice; solid: true; label: (root.on && Player.playing ? qsTr("Pause the memo") : qsTr("Play the memo")) + (root.voice?.length > 0 ? " · " + Look.span(root.voice.length) : ""); onTapped: if (root.on) Player.toggle(); else Player.playFile(Memos.path(root.memo), root.voice.title, qsTr("Voice memo"), Math.max(0, root.voice.length)) }
            }
            TextEdit {
                id: edit
                width: parent.width; wrapMode: TextEdit.Wrap; textFormat: TextEdit.PlainText; color: Look.ink; selectionColor: Look.ink; selectedTextColor: Look.paper; font { family: Look.ui; pixelSize: 18 * Look.k }
                Accessible.name: qsTr("Note")
                onTextChanged: later.restart()
                onCursorRectangleChanged: { const y = edit.y + cursorRectangle.y; if (y < view.contentY) view.contentY = y; else if (y + cursorRectangle.height > view.contentY + view.height) view.contentY = y + cursorRectangle.height - view.height }
                cursorDelegate: Rectangle { width: 2; color: Look.ink; visible: edit.activeFocus } // steady: no blinking
            }
        }
    }
    Keyboard { id: keys; anchors { left: parent.left; right: parent.right; bottom: parent.bottom } }
}
