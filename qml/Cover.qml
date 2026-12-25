// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick

Rectangle {
    id: root
    property var book: ({})
    property bool marks: true
    property bool whole: false // show all of the picture
    color: Look.paper; border { width: 1.5; color: Look.line }
    clip: true
    Image {
        anchors { fill: parent; margins: 1.5 }
        fillMode: root.whole ? Image.PreserveAspectFit : Image.PreserveAspectCrop; asynchronous: true
        source: root.book.cover ? "image://covers/" + root.book.cover + (Look.theme.grey ? "/grey" : "") : ""
    }
    Label {
        visible: !root.book.cover && root.width > 60
        anchors { fill: parent; margins: 10; bottomMargin: 30; topMargin: 26 }
        text: root.book.title ?? ""; font.family: Look.fonts[0].family; px: 14
        wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter; verticalAlignment: Text.AlignVCenter
    }
    Icon { visible: !root.book.cover && root.width <= 60; anchors.centerIn: parent; name: root.book.audio ? "phones" : "book"; size: 21 }
    Rectangle {
        visible: root.marks; anchors { top: parent.top; right: parent.right }
        width: tag.implicitWidth + 14; height: tag.implicitHeight + 3; color: Look.paper; border { width: 1.5; color: Look.line }
        Label { id: tag; anchors.centerIn: parent; px: 12; strong: true; text: root.book.tag ?? "" }
    }
    Rectangle {
        visible: root.marks; anchors { bottom: parent.bottom; left: parent.left; margins: 6 }
        width: fmt.implicitWidth + 14; height: 20; radius: 10; color: Look.paper; border { width: 1.5; color: Look.line }
        Label { id: fmt; anchors.centerIn: parent; px: 10.5; strong: true; text: root.book.format ?? "" }
    }
}
