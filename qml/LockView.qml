// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

Rectangle {
    id: root
    property string menu: "" // "all", or what was chosen from it
    signal leave(string kind)
    readonly property var ways: [["suspend", qsTr("Suspend")], ["logout", qsTr("Log out")], ["restart", qsTr("Restart")], ["power", qsTr("Shut down")]]
    color: Look.paper
    function go() { if (pass.text !== "" && !Lock.busy) { Lock.unlock(pass.text); pass.text = "" } }
    Component.onCompleted: pass.input.forceActiveFocus()
    Connections { target: Lock; function onChanged() { if (!Lock.busy) pass.input.forceActiveFocus() } }
    MouseArea { anchors.fill: parent; onClicked: { root.menu = ""; pass.input.forceActiveFocus() } }
    Column {
        anchors.horizontalCenter: parent.horizontalCenter; y: (parent.height - keys.height - (now.visible || Memos.recording ? now.height + 10 : 0) - height) / 2; width: 420; spacing: 12
        Label {
            width: parent.width; horizontalAlignment: Text.AlignHCenter; px: 64; strong: true; text: Look.clock(Look.now)
        }
        Label { width: parent.width; horizontalAlignment: Text.AlignHCenter; color: Look.mute; text: Look.now.toLocaleDateString(Qt.locale(), "dddd d MMMM") }
        Field { id: pass; width: parent.width; label: qsTr("Password"); secret: true; input.onAccepted: root.go() }
        Label { width: parent.width; height: 40; horizontalAlignment: Text.AlignHCenter; wrapMode: Text.Wrap; text: Lock.busy ? qsTr("Checking…") : Lock.problem }
        Btn { big: true; solid: true; anchors.horizontalCenter: parent.horizontalCenter; label: qsTr("Unlock"); onTapped: root.go() }
    }
    Rec { visible: Memos.recording; width: now.width; anchors.fill: now }
    Mini { id: now; visible: Player.active && !Memos.recording; bare: true; width: Math.min(520, parent.width - 24); anchors { horizontalCenter: parent.horizontalCenter; bottom: keys.top; bottomMargin: 8 } }
    IconButton { anchors { right: parent.right; rightMargin: 8 } y: 2; side: 46; icon: "power"; label: qsTr("Power menu"); on: root.menu !== ""; onTapped: root.menu = on ? "" : "all" }
    Rectangle {
        visible: root.menu !== ""; x: parent.width - width - 8; y: 58; width: 290; height: what.height + 24; radius: 8; color: Look.paper; border { width: 2; color: Look.line }
        MouseArea { anchors.fill: parent }
        Column {
            id: what
            x: 14; y: 12; width: parent.width - 28; spacing: root.menu === "all" ? 0 : 12
            Repeater { model: root.menu === "all" ? root.ways : []; MenuRow { required property var modelData; width: what.width; icon: modelData[0]; label: modelData[1]; onTapped: if (modelData[0] === "suspend") { root.leave("suspend"); root.menu = "" } else root.menu = modelData[0] } }
            Label { visible: root.menu !== "all"; px: 18; strong: true; text: qsTr("%1?").arg(root.ways.find(w => w[0] === root.menu)?.[1] ?? "") }
            Row {
                visible: root.menu !== "all"; anchors.right: parent.right; spacing: 10
                Btn { big: true; label: qsTr("Cancel"); onTapped: root.menu = "" }
                Btn { big: true; solid: true; label: root.ways.find(w => w[0] === root.menu)?.[1] ?? ""; onTapped: root.leave(root.menu) }
            }
        }
    }
    Keyboard { id: keys; anchors { left: parent.left; right: parent.right; bottom: parent.bottom } }
}
