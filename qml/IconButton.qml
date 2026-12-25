// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick

Tap {
    id: root
    property alias icon: glyph.name
    property alias extra: glyph.extra
    property alias filled: glyph.filled
    property alias iconSize: glyph.size
    property bool on: false
    property color fore: Look.ink
    property color back: Look.paper
    property real side: 50
    implicitWidth: side; implicitHeight: side
    opacity: enabled ? 1 : 0.3
    Rectangle { anchors.fill: parent; radius: 5; color: root.on || root.held ? root.fore : "transparent" }
    Icon { id: glyph; anchors.centerIn: parent; color: root.on || root.held ? root.back : root.fore }
}
