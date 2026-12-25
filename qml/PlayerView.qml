// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

Item {
    id: root
    readonly property bool wide: width > height
    readonly property var book: Player.book
    readonly property var speeds: [0.75, 0.9, 1, 1.1, 1.25, 1.5, 1.75, 2]
    readonly property var naps: [0, 600, 900, 1800, 2700, 3600, -1]
    property string asking: ""
    signal note(bool speak)
    property real to: -1 // where a sliding finger is
    function sleepName(s) { return s === 0 ? qsTr("Off") : s === -1 ? qsTr("End of the chapter") : qsTr("%1 minutes").arg(s / 60) }

    Grid {
        anchors.centerIn: parent; columns: root.wide ? 2 : 1; spacing: root.wide ? 48 : 26
        horizontalItemAlignment: Grid.AlignHCenter; verticalItemAlignment: Grid.AlignVCenter
        Cover { width: 240; height: 320; marks: false; book: root.book }
        Column {
            width: Math.min(500, root.width - (root.wide ? 380 : 88)); spacing: 6
            Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; px: 24; strong: true; wrapMode: Text.Wrap; maximumLineCount: 2; text: root.book.title ?? "" }
            Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; text: root.book.author ?? "" }
            Label {
                width: parent.width; horizontalAlignment: Text.AlignHCenter; px: 13.5; color: Look.mute; wrapMode: Text.Wrap; maximumLineCount: 2; strong: Player.problem !== ""
                text: Player.problem !== "" ? Player.problem : Player.waiting ? qsTr("Getting ready…") : root.book.where ?? ""
            }
            Slide {
                width: parent.width; label: qsTr("Place in the book"); enabled: Player.length > 0; value: Player.length > 0 ? Player.position / Player.length : 0
                onMoving: at => root.to = at * Player.length
                onReleased: at => { root.to = -1; Player.seek(at * Player.length) }
            }
            Item {
                width: parent.width; height: 20
                Label { px: 13.5; color: Look.mute; text: Look.hms(root.to >= 0 ? root.to : Player.position) }
                Label { anchors.horizontalCenter: parent.horizontalCenter; width: Math.min(implicitWidth, parent.width - 170); px: 13.5; strong: true; text: Player.chapters[Player.chapter]?.title ?? "" }
                Label { anchors.right: parent.right; px: 13.5; color: Look.mute; text: Look.hms(Player.length) }
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter; spacing: 18; topPadding: 12; bottomPadding: 16
                Btn { big: true; label: "−30 s"; anchors.verticalCenter: parent.verticalCenter; Accessible.name: qsTr("Back 30 seconds"); onTapped: Player.skip(-30) }
                Tap {
                    width: 84; height: 84; label: Player.playing ? qsTr("Pause") : qsTr("Play"); onTapped: Player.toggle()
                    Rectangle { anchors.fill: parent; radius: 42; color: Look.ink; opacity: parent.held ? 0.7 : 1 }
                    Icon { anchors.centerIn: parent; size: 36; color: Look.paper; filled: true; name: Player.playing ? "pause" : "play" }
                }
                Btn { big: true; label: "+30 s"; anchors.verticalCenter: parent.verticalCenter; Accessible.name: qsTr("Forward 30 seconds"); onTapped: Player.skip(30) }
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter; spacing: 10
                Btn { label: qsTr("Speed %1×").arg(Player.speed); onTapped: root.asking = "speed" }
                Btn { label: Player.sleepLeft > 0 ? qsTr("Sleep in %1 min").arg(Math.ceil(Player.sleepLeft / 60)) : Player.sleepLeft < 0 ? qsTr("Sleep at chapter end") : qsTr("Sleep timer"); solid: Player.sleepLeft !== 0; onTapped: root.asking = "sleep" }
                Btn { visible: Player.chapters.length > 1; label: qsTr("Chapters"); onTapped: root.asking = "chapters" }
            }
            Row { // tied to this moment
                visible: Player.length > 0 && !(root.book.id ?? "/").startsWith("/"); anchors.horizontalCenter: parent.horizontalCenter; spacing: 10; topPadding: 6
                Btn { label: qsTr("Take a note"); onTapped: root.note(false) }
                Btn { visible: !Memos.recording; label: qsTr("Record a voice memo"); onTapped: root.note(true) }
            }
            Row { // listening at a note's place
                visible: Player.from >= 0; anchors.horizontalCenter: parent.horizontalCenter; spacing: 10; topPadding: 12
                Btn { solid: true; label: qsTr("Back to %1").arg(Look.hms(Player.from)); onTapped: Player.settle(true) }
                Btn { label: qsTr("Go on from here"); onTapped: Player.settle(false) }
            }
        }
    }
    Loader {
        anchors.fill: parent; active: root.asking !== ""
        sourceComponent: Pick {
            title: root.asking === "speed" ? qsTr("Speed") : root.asking === "sleep" ? qsTr("Sleep timer") : qsTr("Chapters")
            options: root.asking === "speed" ? root.speeds.map(s => ({ name: s + "×" })) : root.asking === "sleep" ? root.naps.filter(n => n !== -1 || Player.chapters.length > 1).map(n => ({ name: root.sleepName(n) }))
                   : Player.chapters.map((c, i) => ({ name: c.title || qsTr("Chapter %1").arg(i + 1), note: Look.hms(c.start) }))
            current: root.asking === "speed" ? root.speeds.indexOf(Player.speed) : root.asking === "sleep" ? (Player.sleepLeft === 0 ? 0 : -1) : Player.chapter
            onClosed: root.asking = ""
            onPicked: i => {
                const what = root.asking; root.asking = ""
                if (what === "speed") { Player.speed = root.speeds[i]; Look.saved.speed = root.speeds[i] }
                else if (what === "sleep") Player.sleepAfter(root.naps[i])
                else Player.seek(Player.chapters[i].start)
            }
        }
    }
}
