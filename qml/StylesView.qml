// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

// Every theme, or every reading font: use one, star it for Settings, or add one from a file.
Item {
    id: root
    property bool theme: true
    property int tone: 0       // all, light, dark
    property var found: null   // what can be added, while the question is open
    signal say(string what)
    readonly property string kind: theme ? "theme" : "font"
    readonly property var inUse: theme ? Look.theme : Look.font
    readonly property var items: !theme ? Look.fonts : Look.themes.filter(t => tone === 0 || Look.isDark(t) === (tone === 2))

    Label { x: 16; y: 14; px: 22; strong: true; text: root.theme ? qsTr("Themes") : qsTr("Reading fonts") }
    Btn { anchors { right: parent.right; rightMargin: 16 } y: 9; label: qsTr("Add from file"); onTapped: root.found = Styles.files(root.kind) }
    Segments { visible: root.theme; x: 16; y: 58; width: 270; options: [qsTr("All"), qsTr("Light"), qsTr("Dark")]; current: root.tone; onPicked: i => root.tone = i }
    Label { id: hint; x: 16; y: root.theme ? 114 : 56; color: Look.mute; px: 14; text: root.theme ? qsTr("Tap to use. Starred themes show in Settings.") : qsTr("Tap to use. Starred fonts show in Settings.") }

    ListView {
        id: list
        anchors { fill: parent; leftMargin: 16; rightMargin: 16; topMargin: hint.y + 26 }
        clip: true; boundsBehavior: Flickable.StopAtBounds; model: root.items
        delegate: Item {
            id: row
            required property var modelData
            readonly property bool starred: Look.starred(root.theme).includes(modelData.id)
            width: list.width; height: 66
            Tap {
                anchors { left: parent.left; right: bin.visible ? bin.left : star.left } height: 65; label: row.modelData.name
                onTapped: if (root.theme) Look.use(row.modelData.id); else Look.saved.font = row.modelData.id
                Rectangle {
                    visible: root.theme; anchors.verticalCenter: parent.verticalCenter; width: 74; height: 48; radius: 5; border { width: 1; color: Look.rule }
                    color: root.theme ? row.modelData.c[0] : "transparent"
                    Text { anchors.centerIn: parent; text: "Aa"; font { family: Look.fonts[0].family; pixelSize: 20; bold: true } color: root.theme ? row.modelData.c[2] : "transparent" }
                    Rectangle { anchors { bottom: parent.bottom; bottomMargin: 5; horizontalCenter: parent.horizontalCenter } width: 30; height: 3; radius: 1.5; color: root.theme ? row.modelData.c[6] : "transparent" }
                }
                Column {
                    x: root.theme ? 86 : 0; width: parent.width - x - used.width - 12; anchors.verticalCenter: parent.verticalCenter
                    Label { width: parent.width; px: root.theme ? 15 : 21; strong: root.theme; text: row.modelData.name; font.family: root.theme ? Look.ui : row.modelData.family }
                    Label { visible: root.theme; width: parent.width; px: 12; color: Look.mute; text: row.modelData.from ?? "" }
                }
                Row {
                    id: used; visible: root.inUse.id === row.modelData.id; anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter } spacing: 5
                    Icon { name: "check"; size: 21 }
                    Label { px: 13; strong: true; text: qsTr("In use"); anchors.verticalCenter: parent.verticalCenter }
                }
            }
            IconButton {
                id: bin; side: 48; iconSize: 21; visible: !!row.modelData.mine; icon: "trash"; anchors { right: star.left; verticalCenter: parent.verticalCenter } label: qsTr("Remove %1").arg(row.modelData.name)
                onTapped: { const name = row.modelData.name; if (row.starred) Look.star(root.theme, row.modelData.id); root.say(Styles.remove(root.kind, row.modelData.id) ? qsTr("%1 removed").arg(name) : qsTr("Couldn't remove %1").arg(name)) }
            }
            IconButton {
                id: star; side: 48; iconSize: 23; icon: "star"; filled: row.starred; anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                label: (row.starred ? qsTr("Hide from Settings: %1") : qsTr("Show in Settings: %1")).arg(row.modelData.name)
                onTapped: if (!Look.star(root.theme, row.modelData.id)) root.say(qsTr("Settings shows %1. Unstar one first.").arg(root.theme ? 6 : 4))
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.rule }
        }
    }

    Rectangle {
        visible: !!root.found; anchors.fill: parent; color: "#73000000"
        MouseArea { anchors.fill: parent; onClicked: root.found = null }
        Rectangle {
            anchors.centerIn: parent; width: 480; height: Math.min(parent.height - 40, 168 + text.height + Math.max(1, root.found?.length ?? 0) * 62); radius: 10; color: Look.paper; border { width: 2; color: Look.line }
            MouseArea { anchors.fill: parent }
            Label { id: title; x: 22; y: 20; px: 20; strong: true; text: root.theme ? qsTr("Add a theme from a file") : qsTr("Add a font from a file") }
            Label {
                id: text; x: 22; anchors.top: title.bottom; anchors.topMargin: 8; width: parent.width - 44; wrapMode: Text.Wrap; color: Look.mute
                text: root.theme ? qsTr("Any base16 theme works (a .yaml file). Copy it to Downloads or Books on the device and it shows here.")
                                 : qsTr("Any .ttf or .otf font works. Copy its files to Downloads or Books on the device and it shows here. Unpack .zip files first.")
            }
            ListView {
                id: choices
                anchors { left: parent.left; right: parent.right; top: text.bottom; bottom: shut.top; margins: 22; topMargin: 10; bottomMargin: 12 }
                clip: true; boundsBehavior: Flickable.StopAtBounds; model: root.found ?? []
                Label { visible: !choices.count; y: 14; strong: true; text: root.theme ? qsTr("No theme files found.") : qsTr("No font files found.") }
                delegate: Item {
                    id: item
                    required property var modelData
                    width: choices.width; height: 62
                    Column {
                        width: parent.width - 100; anchors.verticalCenter: parent.verticalCenter
                        Label { width: parent.width; strong: true; text: item.modelData.name }
                        Label { width: parent.width; px: 12; color: Look.mute; elide: Text.ElideMiddle; text: item.modelData.why || item.modelData.where }
                    }
                    Label { visible: item.modelData.have; anchors { right: parent.right; verticalCenter: parent.verticalCenter } px: 13; strong: true; color: Look.mute; text: qsTr("Added") }
                    Btn {
                        visible: !item.modelData.have && !item.modelData.why; label: qsTr("Add"); anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                        onTapped: root.addIt(item.modelData)
                    }
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.rule }
                }
            }
            Btn { id: shut; big: true; label: qsTr("Close"); anchors { right: parent.right; bottom: parent.bottom; margins: 20 } onTapped: root.found = null }
        }
    }
    function addIt(f) {
        const ok = Styles.add(kind, f.name, f.files)
        found = null
        tone = 0
        if (ok) list.positionViewAtEnd()
        say(ok ? qsTr("%1 added").arg(f.name) : qsTr("Couldn't add %1").arg(f.name))
    }
}
