// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

Item {
    id: view
    signal all(string kind)
    signal ask(var q)
    signal join(var net)
    property int tab: 0 // appearance, sources, Wi-Fi, Bluetooth, time, sleep
    function add() { tab = 1 }
    Label { x: 16; y: 14; px: 22; strong: true; text: qsTr("Settings") }
    Segments { x: 16; y: 54; width: parent.width - 32; options: [qsTr("Appearance"), qsTr("Sources"), qsTr("Wi-Fi"), qsTr("Bluetooth"), qsTr("Time"), ...(Tablet.session ? [qsTr("Sleep")] : [])]; current: view.tab; onPicked: i => view.tab = i }
    Loader { active: view.tab > 0; anchors { fill: parent; margins: 16; topMargin: 112; bottomMargin: 0 } sourceComponent: [null, sources, wifi, bluetooth, time, sleep][view.tab] }
    Component { id: sources; SourcesView {} }
    Component { id: wifi; WifiView { onAsk: q => view.ask(q); onJoin: net => view.join(net) } }
    Component { id: bluetooth; BluetoothView { onAsk: q => view.ask(q) } }
    Component { id: sleep; SleepView { onAsk: q => view.ask(q) } }
    Component { id: time; TimeView { onAsk: q => view.ask(q) } }
Flickable {
    id: root
    visible: view.tab === 0; anchors { fill: parent; topMargin: 104 }
    readonly property bool wide: view.width > view.height
    readonly property real column: wide ? (width - 60) / 2 : width - 32
    contentHeight: flow.height + 40; boundsBehavior: Flickable.StopAtBounds; clip: true
    Flow {
        id: flow
        x: 16; y: 14; width: parent.width - 32; spacing: 28
        Column {
            width: root.column; spacing: 8
            Item {
                width: parent.width; height: 34
                Label { anchors.verticalCenter: parent.verticalCenter; strong: true; text: qsTr("Theme: %1").arg(Look.theme.name) }
                Tap {
                    id: at; anchors { right: parent.right; verticalCenter: parent.verticalCenter } width: att.implicitWidth + 12; height: 44; label: att.text; onTapped: view.all("theme")
                    Label { id: att; anchors.centerIn: parent; strong: true; font.underline: true; text: qsTr("All themes") }
                }
            }
            Grid {
                columns: 3; spacing: 10
                Repeater {
                    model: Look.starred(true).map(id => Look.themes.find(t => t.id === id)).filter(t => t)
                    Tap {
                        id: card
                        required property var modelData
                        readonly property bool on: Look.theme.id === modelData.id
                        width: (root.column - 20) / 3; height: 88 + 38 * Look.k; label: modelData.name
                        onTapped: Look.use(modelData.id)
                        Rectangle { anchors.fill: parent; radius: 8; color: "transparent"; border { width: card.on ? 2.5 : 1.5; color: card.on ? Look.line : Look.rule } }
                        Rectangle {
                            x: 6; y: 6; width: parent.width - 12; height: 74; radius: 4; color: card.modelData.c[0]; border { width: 1; color: Look.rule }
                            Text { x: 11; y: 7; text: "Aa"; font { family: Look.fonts[0].family; pixelSize: 19; bold: true } color: card.modelData.c[2] }
                            Repeater {
                                model: [[0.9, 2], [0.7, 3], [0.36, 6]]
                                Rectangle { required property int index; required property var modelData; x: 11; y: 37 + index * 10; height: 4; radius: 2; width: (parent.width - 22) * modelData[0]; color: card.modelData.c[modelData[1]] }
                            }
                        }
                        Label { x: 7; y: 85; width: parent.width - 14; px: 14; strong: true; text: card.modelData.name }
                        Label { x: 7; y: 85 + 18 * Look.k; width: parent.width - 14; px: 11.7; color: Look.mute; text: card.modelData.from }
                    }
                }
            }
        }
        Column {
            width: root.column; spacing: 8
            Item {
                width: parent.width; height: 34
                Label { anchors.verticalCenter: parent.verticalCenter; strong: true; text: qsTr("Reading font: %1").arg(Look.font.name) }
                Tap {
                    id: af; anchors { right: parent.right; verticalCenter: parent.verticalCenter } width: aft.implicitWidth + 12; height: 44; label: aft.text; onTapped: view.all("font")
                    Label { id: aft; anchors.centerIn: parent; strong: true; font.underline: true; text: qsTr("All fonts") }
                }
            }
            Grid {
                columns: 2; spacing: 8
                Repeater {
                    model: Look.starred(false).map(id => Look.fonts.find(f => f.id === id)).filter(f => f)
                    Tap {
                        id: face
                        required property var modelData
                        readonly property bool on: Look.font.id === modelData.id
                        width: (root.column - 8) / 2; height: 50; label: modelData.name
                        onTapped: Look.saved.font = modelData.id
                        Rectangle { anchors.fill: parent; radius: 6; color: "transparent"; border { width: face.on ? 2.5 : 1.5; color: face.on ? Look.line : Look.rule } }
                        Label { x: 12; width: parent.width - 20; anchors.verticalCenter: parent.verticalCenter; px: 17; text: face.modelData.name; font.family: face.modelData.family }
                    }
                }
            }
            Item {
                width: parent.width; height: 58
                Label { anchors.verticalCenter: parent.verticalCenter; strong: true; text: qsTr("Book text size") }
                Row {
                    anchors { right: parent.right; verticalCenter: parent.verticalCenter } spacing: 6
                    Btn { label: "A−"; enabled: Look.saved.size > 16; opacity: enabled ? 1 : 0.3; onTapped: Look.saved.size -= 2 }
                    Label { width: 44; horizontalAlignment: Text.AlignHCenter; anchors.verticalCenter: parent.verticalCenter; strong: true; text: Look.saved.size }
                    Btn { label: "A+"; enabled: Look.saved.size < 34; opacity: enabled ? 1 : 0.3; onTapped: Look.saved.size += 2 }
                }
                Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Look.rule }
            }
            Item {
                width: parent.width; height: 58
                Label { anchors.verticalCenter: parent.verticalCenter; strong: true; text: qsTr("Menu text size") }
                Segments {
                    readonly property var sizes: [0.92, 1, 1.1]
                    width: 270; anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                    options: [qsTr("Small"), qsTr("Medium"), qsTr("Large")]; current: sizes.indexOf(Look.saved.menu)
                    onPicked: i => Look.saved.menu = sizes[i]
                }
            }
            Rectangle {
                width: parent.width; height: 150; radius: 6; clip: true; color: Look.paper; border { width: 1.5; color: Look.rule }
                Text {
                    anchors { fill: parent; margins: 14 }
                    wrapMode: Text.Wrap; lineHeight: 1.2; color: Look.ink; font { family: Look.font.family; pixelSize: Look.saved.size }
                    text: "Call me Ishmael. Some years ago—never mind how long precisely—having little or no money in my purse, I thought I would sail about a little."
                }
            }
        }
    }
}
}
