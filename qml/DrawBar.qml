// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import org.kde.layershell as Shell
import Backend

// The bar while drawing: its own window, which the drawing below makes room for.
Window {
    id: win
    property alias menu: bar.menu
    signal picked(string kind, string name)
    signal join(var net)
    signal leave(string kind)
    signal memo
    Shell.Window.layer: Shell.Window.LayerOverlay
    Shell.Window.anchors: Shell.Window.AnchorTop | Shell.Window.AnchorLeft | Shell.Window.AnchorRight
    Shell.Window.exclusionZone: 108
    Shell.Window.keyboardInteractivity: Lock.on ? Shell.Window.KeyboardInteractivityExclusive : Shell.Window.KeyboardInteractivityNone
    width: Screen.width; height: menus.visible || Tablet.asleep || Lock.on ? Screen.height : 108
    visible: true; color: "transparent"; title: "Quietpage drawing bar"

    Menus { id: menus; anchors.fill: parent; menu: bar.menu; onShut: bar.menu = ""; onPicked: (kind, name) => win.picked(kind, name); onJoin: net => win.join(net) }
    Mini { visible: bar.menu === "playing" && Player.active; bare: true; width: Math.min(560, parent.width - 16); anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: 8 } }
    Bar { id: bar; onDownload: menu = ""; width: parent.width; onHome: Drawings.done(); onBack: Drawings.done(); listening: menu === "playing"; onListen: menu = "playing"; onMemo: win.memo() }
    Rectangle {
        y: 54; z: -1; width: parent.width; height: 54; color: Look.paper
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1.5; color: Look.line }
        Row {
            x: 8; anchors.verticalCenter: parent.verticalCenter; spacing: 4; enabled: Drawings.ready; opacity: enabled ? 1 : 0.4
            IconButton { side: 46; icon: "pen"; label: qsTr("Pen"); on: Drawings.tool === "pen"; onTapped: Drawings.use("pen") }
            IconButton { side: 46; icon: "marker"; label: qsTr("Highlighter"); on: Drawings.tool === "highlighter"; onTapped: Drawings.use("highlighter") }
            IconButton { side: 46; icon: "eraser"; label: qsTr("Eraser"); on: Drawings.tool === "eraser"; onTapped: Drawings.use("eraser") }
            IconButton { side: 46; icon: "undo"; label: qsTr("Undo"); onTapped: Drawings.undo() }
            IconButton { side: 46; icon: "trash"; label: qsTr("Clear the page"); onTapped: Drawings.clear() }
        }
        Label { anchors.centerIn: parent; anchors.horizontalCenterOffset: 70; width: Math.min(implicitWidth, 160); color: Look.mute; text: Drawings.name }
        Btn { solid: true; label: qsTr("Done"); anchors { right: parent.right; rightMargin: 14; verticalCenter: parent.verticalCenter } onTapped: Drawings.done() }
    }
    Loader { anchors.fill: parent; active: Lock.on; sourceComponent: LockView { onLeave: kind => win.leave(kind) } } // the drawing stays open beneath it
    Rectangle { anchors.fill: parent; visible: Tablet.asleep; color: "black"; MouseArea { anchors.fill: parent } }
}
