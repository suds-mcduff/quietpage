// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick

// One line in Settings: what it is on the left, its control on the right.
Item {
    id: root
    property string label
    property string note
    property string icon
    property bool line: true
    property bool opens: false // the whole line can be tapped
    signal tapped
    default property alias control: right.data
    implicitHeight: Math.max(60, words.height + 18)
    Tap { anchors.fill: parent; visible: root.opens; label: root.label; onTapped: root.tapped(); Rectangle { anchors.fill: parent; color: parent.held ? Look.fill : "transparent" } }
    Icon { id: glyph; visible: root.icon !== ""; name: root.icon; size: 22; anchors.verticalCenter: parent.verticalCenter }
    Column {
        id: words
        anchors { left: parent.left; leftMargin: glyph.visible ? 34 : 0; right: right.left; rightMargin: 12; verticalCenter: parent.verticalCenter }
        Label { width: parent.width; strong: true; text: root.label }
        Label { visible: text !== ""; width: parent.width; px: 12.5; color: Look.mute; wrapMode: Text.Wrap; maximumLineCount: 3; text: root.note }
    }
    Row { id: right; spacing: 8; anchors { right: parent.right; verticalCenter: parent.verticalCenter } }
    Rectangle { visible: root.line; anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.rule }
}
