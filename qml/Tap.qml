// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick

// A touch target with an accessible name.
Item {
    id: root
    property string label
    readonly property bool held: area.pressed
    signal tapped
    property bool holds: false // holding a finger on it does something else
    signal heldLong
    Accessible.role: Accessible.Button
    Accessible.name: label
    Accessible.onPressAction: tapped()
    MouseArea { id: area; anchors.fill: parent; enabled: root.enabled; onClicked: root.tapped(); onPressAndHold: m => { if (root.holds) root.heldLong(); else m.accepted = false } }
}
