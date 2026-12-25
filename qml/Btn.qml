// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick

Tap {
    id: root
    property bool solid: false
    property bool big: false
    readonly property bool dark: solid !== held
    implicitWidth: Math.max(48, t.implicitWidth + (big ? 36 : 24)); implicitHeight: big ? 46 : 40
    Rectangle { anchors.fill: parent; radius: 6; color: root.dark ? Look.ink : Look.paper; border { width: 1.5; color: Look.line } }
    Label { id: t; anchors.centerIn: parent; px: 14; strong: true; text: root.label; color: root.dark ? Look.paper : Look.ink }
}
