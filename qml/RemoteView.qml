// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

// What one server has: play it from there, or put it on the device.
Item {
    id: root
    signal play(var item)
    signal open(string id)
    signal info(var item)
    property var server
    property var have: ({})
    function look() { const h = {}; for (const i of Sources.items) { const l = Sources.local(i.id); if (l) h[i.id] = l } have = h }
    Component.onCompleted: look()
    Connections { target: Sources; function onBrowsed() { root.look() } function onDownloadsChanged() { root.look() } }
    Connections { target: Lib; function onChanged() { root.look() } }

    ListView {
        id: libs
        height: 44; anchors { left: parent.left; right: status.left; rightMargin: 10 } orientation: ListView.Horizontal; spacing: 8; clip: true; boundsBehavior: Flickable.StopAtBounds
        model: Sources.libraries
        delegate: Btn { required property int index; required property string modelData; y: 2; label: modelData; solid: Sources.library === index; onTapped: Sources.pick(index) }
    }
    Label { id: status; anchors { right: parent.right; verticalCenter: libs.verticalCenter } px: 13; strong: true; color: Look.mute; text: Sources.loading ? "" : root.server?.state === "ok" ? qsTr("Connected") : root.server?.state === "offline" ? qsTr("Offline") : root.server?.state === "signin" ? qsTr("Signed out") : "" }
    Label { visible: !list.count; y: 60; width: parent.width; wrapMode: Text.Wrap; px: 17; color: Look.mute; text: Sources.loading ? qsTr("Looking…") : Sources.message }
    Label { visible: list.count > 0 && Sources.message !== ""; y: 50; px: 13; color: Look.mute; text: Sources.message }
    ListView {
        id: list
        anchors { fill: parent; topMargin: 52 }
        clip: true; boundsBehavior: Flickable.StopAtBounds; model: Sources.items
        delegate: Item {
            id: row
            required property var modelData
            readonly property string local: root.have[modelData.id] ?? ""
            readonly property var percent: Sources.downloads[modelData.id]
            width: list.width; height: 74
            Component.onCompleted: Sources.wantCover(modelData.id)
            Tap {
                anchors { left: parent.left; right: buttons.left; rightMargin: 8 } height: 73; label: row.modelData.title; onTapped: root.info(row.modelData)
                Cover { id: pic; y: 6; width: 46; height: 61; marks: false; book: ({ cover: Sources.covers[row.modelData.id], audio: row.modelData.audio }) }
                Column {
                    anchors { left: pic.right; leftMargin: 12; right: parent.right; verticalCenter: parent.verticalCenter }
                    Label { width: parent.width; strong: true; text: row.modelData.title }
                    Label { width: parent.width; px: 12.5; color: Look.mute; text: [row.modelData.author, row.modelData.duration > 0 ? Look.span(row.modelData.duration) : row.modelData.size > 0 ? Look.bytes(row.modelData.size) : row.modelData.format, row.modelData.tag ? qsTr("%1 done").arg(row.modelData.tag) : ""].filter(x => x).join(", ") }
                }
            }
            Row {
                id: buttons
                anchors { right: parent.right; verticalCenter: parent.verticalCenter } spacing: 8
                Btn { visible: row.modelData.audio && !row.modelData.share || row.local !== ""; label: row.modelData.audio ? qsTr("Play") : qsTr("Open"); onTapped: row.local !== "" ? root.open(row.local) : root.play(row.modelData) }
                Row {
                    visible: row.local !== ""; anchors.verticalCenter: parent.verticalCenter; spacing: 4
                    Icon { size: 21; name: "check"; color: Look.mute } Label { anchors.verticalCenter: parent.verticalCenter; px: 13; strong: true; color: Look.mute; text: qsTr("On device") }
                }
                Btn { visible: row.local === "" && row.percent === undefined; label: qsTr("Download"); onTapped: Sources.download(row.modelData.id) }
                Btn { visible: row.local === "" && row.percent !== undefined; label: qsTr("Stop (%1%)").arg(row.percent ?? 0); onTapped: Sources.cancelDownload(row.modelData.id) }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.rule }
        }
    }
}
