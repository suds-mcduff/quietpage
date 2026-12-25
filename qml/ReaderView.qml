// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Window
import Backend

Item {
    id: root
    property bool full: false   // the page has the whole screen; otherwise it sits between the bars
    readonly property alias page: page
    signal settings
    signal quote(string text, bool speak) // speak: with a voice memo
    function turn(by) { Open.turn(by) }

    PageItem {
        id: page
        // Between the bars, the page's empty bottom margin tucks under the lower one.
        anchors { fill: parent; topMargin: root.full ? 0 : 54; bottomMargin: root.full ? 0 : 84 - 44 }
        clip: true; book: Open
    }
    Label { anchors { horizontalCenter: parent.horizontalCenter; top: page.top; topMargin: 14 } width: Math.min(implicitWidth, parent.width - 120); px: 13; strong: true; color: Look.mute; text: Open.title }
    Label { visible: root.full; anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 16 } px: 13; color: Look.mute; text: Open.pageText }
    Label { visible: Open.error !== ""; anchors.centerIn: parent; width: 420; wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter; px: 17; text: qsTr("This book can't be opened: %1").arg(Open.error) }

    Repeater { // the words being picked out
        model: Open.pickedRects
        Rectangle { required property rect modelData; x: page.x + modelData.x / root.dpr; y: page.y + modelData.y / root.dpr; width: modelData.width / root.dpr; height: modelData.height / root.dpr; color: Look.ink; opacity: 0.22 }
    }
    readonly property real dpr: Screen.devicePixelRatio
    MouseArea { // tap the sides or swipe to turn, tap the middle for the bars, hold and drag to pick out words
        id: touch
        property real from: 0
        property real fromY: 0
        property bool picking: false
        function pickTo(m) { Open.pick(from * root.dpr, (fromY - page.y) * root.dpr, m.x * root.dpr, (m.y - page.y) * root.dpr) }
        anchors.fill: parent
        onPressed: m => { from = m.x; fromY = m.y; picking = false }
        onPressAndHold: m => { if (Math.abs(m.x - from) < 20 && Math.abs(m.y - fromY) < 20) { picking = true; pickTo(m) } }
        onPositionChanged: m => { if (picking) pickTo(m) }
        onCanceled: picking = false
        onReleased: m => {
            const d = m.x - from
            if (picking) { picking = false; return }
            if (Open.pickedRects.length) Open.unpick()
            else if (Math.abs(d) > 40) root.turn(d < 0 ? 1 : -1)
            else if (root.full && m.y < 54) root.full = false // where the bar was
            else if (m.x < width * 0.3) root.turn(-1)
            else if (m.x > width * 0.7) root.turn(1)
            else root.full = false
        }
    }
    component Handle: Item { // drag it to take in more words or fewer
        id: handle
        property bool end
        property point from // where the finger went down, from the middle of the line
        readonly property rect word: { const l = Open.pickedRects; return l.length ? l[end ? l.length - 1 : 0] : Qt.rect(0, 0, 0, 0) }
        readonly property point spot: Qt.point(end ? word.x + word.width - 1 : word.x + 1, word.y + word.height / 2) // in the page's pixels
        readonly property bool held: grip.pressed
        property point other
        visible: Open.pickedRects.length > 0; width: 56; height: 62
        x: page.x + spot.x / root.dpr - (end ? 10 : 46); y: page.y + (word.y + word.height) / root.dpr - 12
        Rectangle { x: handle.end ? 9 : 45; y: 12 - handle.word.height / root.dpr; width: 2.5; height: 14 + handle.word.height / root.dpr; color: Look.ink }
        Rectangle { x: handle.end ? 9 : 24; y: 22; width: 24; height: 24; radius: 12; color: Look.ink; border { width: 2; color: Look.paper } }
        MouseArea {
            id: grip
            anchors.fill: parent; preventStealing: true
            function at(m) { const p = mapToItem(page, m.x, m.y); return Qt.point(p.x * root.dpr, p.y * root.dpr) }
            onPressed: m => { const p = at(m); handle.from = Qt.point(p.x - handle.spot.x, p.y - handle.spot.y); handle.other = (handle.end ? first : last).spot }
            onPositionChanged: m => { const p = at(m); Open.pick(handle.other.x, handle.other.y, p.x - handle.from.x, p.y - handle.from.y) }
        }
    }
    Handle { id: first; end: false }
    Handle { id: last; end: true }
    Rectangle { // clear of the picked words where there is room, and out of the way while they change
        readonly property real upper: Open.pickedRects.length ? Open.pickedRects[0].y / root.dpr : 0
        readonly property real lower: Open.pickedRects.length ? (last.word.y + last.word.height) / root.dpr : 0
        readonly property bool below: lower < page.height - 230 || upper < 150
        visible: Open.pickedRects.length > 0 && !touch.picking && !first.held && !last.held; width: acts.width + 24; height: 62; radius: 8; color: Look.paper; border { width: 2; color: Look.line }
        anchors.horizontalCenter: parent.horizontalCenter; y: below ? parent.height - 170 : 74
        MouseArea { anchors.fill: parent }
        Row {
            id: acts; anchors.centerIn: parent; spacing: 10
            Btn { big: true; label: qsTr("Cancel"); onTapped: Open.unpick() }
            Btn { big: true; visible: !Memos.recording; label: qsTr("Voice memo"); onTapped: root.quote(Open.pickedText, true) }
            Btn { big: true; solid: true; label: qsTr("Save to Notes"); onTapped: root.quote(Open.pickedText, false) }
        }
    }
    IconButton { visible: root.full; x: 8; y: 2; icon: "shrink"; label: qsTr("Leave full screen"); opacity: 0.6; onTapped: root.full = false }
    Rectangle {
        visible: !root.full; anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 84; color: Look.paper
        MouseArea { anchors.fill: parent }
        Rectangle { width: parent.width; height: 1; color: Look.rule }
        Row { // looking at a note's page
            visible: Open.visiting; anchors.centerIn: parent; spacing: 12
            Btn { big: true; solid: true; label: qsTr("Back to your place"); onTapped: Open.settle(true) }
            Btn { big: true; label: qsTr("Read on from here"); onTapped: Open.settle(false) }
        }
        Slide { id: where; visible: !Open.visiting; x: 24; y: 6; width: parent.width - 48 - aa.width - 16; label: qsTr("Place in the book"); value: Open.progress; onReleased: to => Open.seek(to) }
        Label { visible: !Open.visiting; x: 24; anchors { bottom: parent.bottom; bottomMargin: 14 } px: 13.5; color: Look.mute; text: Open.pageText }
        Btn { id: aa; visible: !Open.visiting; big: true; label: "Aa"; anchors { right: parent.right; rightMargin: 24; verticalCenter: parent.verticalCenter } Accessible.name: qsTr("Text settings"); onTapped: root.settings() }
    }
}
