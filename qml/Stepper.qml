// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick

// A value between − and +. Holding one keeps going.
Row {
    id: root
    property string text
    property string label
    property real room: 60
    signal step(int by)
    spacing: 4
    component Side: Btn {
        id: side
        property int by
        property bool ran: false
        width: 44; Accessible.name: (by < 0 ? qsTr("%1 down") : qsTr("%1 up")).arg(root.label)
        onTapped: { if (!ran) root.step(by); ran = false }
        onHeldChanged: if (held) ran = false
        Timer { interval: side.ran ? 90 : 450; repeat: true; running: side.held; onTriggered: { side.ran = true; root.step(side.by) } }
    }
    Side { label: "−"; by: -1 }
    Label { width: root.room; anchors.verticalCenter: parent.verticalCenter; horizontalAlignment: Text.AlignHCenter; strong: true; text: root.text }
    Side { label: "+"; by: 1 }
}
