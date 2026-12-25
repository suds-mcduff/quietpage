// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QMLTermWidget
import Backend

Item {
    id: root
    signal ended
    onVisibleChanged: if (visible) term.forceActiveFocus()
    Rectangle { width: parent.width; height: 1; color: Look.rule }
    QMLTermWidget {
        id: term
        anchors { fill: parent; margins: 10; topMargin: 6; bottomMargin: keys.height + 4 }
        font: Qt.font({ family: Qt.fontFamilies().find(f => f.startsWith("JetBrainsMono Nerd Font")) ?? "monospace", pixelSize: 15 })
        session: QMLTermSession { initialWorkingDirectory: Tablet.home; onFinished: root.ended() }
        Component.onCompleted: {
            for (const t of Look.themes) Styles.terminal(t.c[0], t.c[2], t.c[3]) // it reads the schemes only once, so all of them have to be there first
            colorScheme = Qt.binding(() => Styles.terminal(Look.paper, Look.ink, Look.mute))
            session.setShellProgram(Tablet.shell); session.startShellProgram(); forceActiveFocus()
        }
    }
    MouseArea { // tap to type, drag to look back
        property real y0: 0
        anchors.fill: term
        onPressed: m => { y0 = m.y; term.forceActiveFocus() }
        onPositionChanged: m => { const d = m.y - y0; if (Math.abs(d) > 24) { y0 = m.y; term.simulateWheel(m.x, m.y, 0, 0, Qt.point(0, d > 0 ? 120 : -120)) } }
        onWheel: w => term.simulateWheel(w.x, w.y, 0, 0, w.angleDelta)
    }
    Keyboard { id: keys; terminal: true; anchors { left: parent.left; right: parent.right; bottom: parent.bottom } }
}
