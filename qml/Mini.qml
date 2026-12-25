// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

// What is playing, floating over the other screens. Ink and paper are swapped, with a paper edge around it,
// so it stands out from anything beneath it in every theme.
Item {
    id: root
    property bool bare: false // on the lock screen: only the playing itself
    signal show
    signal smaller
    readonly property var book: Player.book
    height: 78
    Rectangle { anchors.fill: parent; radius: 15; color: Look.paper; border { width: 1; color: Look.line } }
    Rectangle {
        anchors { fill: parent; margins: 4 } radius: 11; color: Look.ink
        MouseArea { anchors.fill: parent }
        Tap {
            enabled: !root.bare; label: qsTr("Show %1").arg(root.book.title ?? ""); anchors { left: parent.left; right: buttons.left; rightMargin: 6 } height: parent.height; onTapped: root.show()
            Cover { id: art; x: 9; y: 8; width: 40; height: 54; marks: false; book: Object.assign({ audio: true }, root.book) }
            Column {
                anchors { left: art.right; leftMargin: 11; right: parent.right; verticalCenter: parent.verticalCenter } spacing: 1
                Label { width: parent.width; px: 15; strong: true; color: Look.paper; text: root.book.title ?? "" }
                Label { width: parent.width; px: 12.5; color: Look.paper; opacity: 0.8; text: Player.problem !== "" ? Player.problem : Player.waiting ? qsTr("Getting ready…") : Player.length > 0 ? [Player.chapters.length > 1 ? Player.chapters[Player.chapter]?.title : "", qsTr("%1 left").arg(Look.span(Player.length - Player.position))].filter(x => x).join(" · ") : "" }
            }
        }
        Row {
            id: buttons
            anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }
            component Jump: Tap { property int by; width: 46; height: 50; onTapped: Player.skip(by); Label { anchors.centerIn: parent; strong: true; color: Look.paper; opacity: parent.held ? 0.5 : 1; text: (parent.by < 0 ? "−" : "+") + Math.abs(parent.by) } }
            Jump { by: -30; label: qsTr("Back 30 seconds") }
            Tap {
                width: 54; height: 50; label: Player.playing ? qsTr("Pause") : qsTr("Play"); onTapped: Player.toggle()
                Rectangle { anchors.centerIn: parent; width: 46; height: 46; radius: 23; color: Look.paper; opacity: parent.held ? 0.7 : 1 }
                Icon { anchors.centerIn: parent; size: 25; filled: true; name: Player.playing ? "pause" : "play" }
            }
            Jump { by: 30; label: qsTr("Forward 30 seconds") }
            IconButton { visible: !root.bare; side: 42; iconSize: 22; fore: Look.paper; back: Look.ink; icon: "down"; label: qsTr("Hide these controls"); onTapped: root.smaller() }
            IconButton { visible: !root.bare; side: 42; iconSize: 22; fore: Look.paper; back: Look.ink; icon: "close"; label: qsTr("Stop playing"); onTapped: Player.close() }
        }
        Rectangle { // how far along
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: 11; rightMargin: 11; bottomMargin: 3 } height: 2; color: "transparent"
            Rectangle { height: 2; color: Look.paper; width: Player.length > 0 ? parent.width * Player.position / Player.length : 0 }
        }
    }
}
