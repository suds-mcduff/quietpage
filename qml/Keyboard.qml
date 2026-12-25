// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

// The on-screen keyboard. Presses go to whatever has the focus. Several fingers at once work.
Rectangle {
    id: root
    property bool terminal: false // an extra row: esc, tab, ctrl, alt and arrows
    property int page: 0          // letters, digits, more signs
    property int shift: 0         // off, next letter, locked
    property bool ctrl: false
    property bool alt: false
    readonly property real row: parent && Window.height < Window.width ? 42 : 48
    readonly property var layout: [
        ["qwertyuiop", "asdfghjkl", ["shift", "zxcvbnm", "back"]],
        ["1234567890", "@#$_&-+()/", ["more", "*\"':;!?", "back"]],
        ["~`|^%=\\{}€", "[]<>£°§«»–", ["signs", "…“”‘’—·", "back"]]
    ][page]
    readonly property var names: ({ shift: "⇧", back: "⌫", enter: "↵", signs: "?123", letters: "abc", more: "#+=", left: "←", down: "↓", up: "↑", right: "→" })
    readonly property var keys: {
        const rows = [layout[0], layout[1], layout[2], [page ? "letters" : "signs", ",", "space", ".", "enter"]], out = []
        if (terminal) rows.unshift(["esc", "tab", "ctrl", "alt", "left", "down", "up", "right", "/", "-"])
        rows.forEach((r, y) => {
            const l = (typeof r === "string" ? [r] : r).reduce((all, p) => all.concat(names[p] || ["esc", "tab", "ctrl", "alt", "space"].includes(p) ? [p] : p.split("")), [])
            const size = k => k === "space" ? 5 : k === "enter" || (k === "signs" || k === "letters") && y === rows.length - 1 ? 1.5 : ["shift", "back", "more", "signs"].includes(k) ? 1.5 : 1
            let x = (10 - l.reduce((n, k) => n + size(k), 0)) / 2
            for (const k of l) { out.push({ k: k, x: x, y: y, w: size(k) }); x += size(k) }
        })
        return out
    }
    property var down: ({}) // finger -> key
    height: (terminal ? 5 : 4) * row + 16; color: Look.paper
    Rectangle { width: parent.width; height: 1.5; color: Look.line }

    function send(key, text) {
        const mods = (ctrl ? Qt.ControlModifier : 0) | (alt ? Qt.AltModifier : 0) | (shift && text.length === 1 && text !== text.toLowerCase() ? Qt.ShiftModifier : 0)
        Tablet.type(key, ctrl && text.length === 1 ? String.fromCharCode(text.toUpperCase().charCodeAt(0) & 31) : text, mods)
        ctrl = alt = false
    }
    function press(k) {
        switch (k) {
        case "shift": shift = (shift + 1) % 3; break
        case "signs": page = 1; break
        case "more": page = 2; break
        case "letters": page = 0; break
        case "ctrl": ctrl = !ctrl; break
        case "alt": alt = !alt; break
        case "back": send(Qt.Key_Backspace, "\b"); break
        case "enter": send(Qt.Key_Return, "\r"); break
        case "esc": send(Qt.Key_Escape, "\x1b"); break
        case "tab": send(Qt.Key_Tab, "\t"); break
        case "left": send(Qt.Key_Left, ""); break
        case "right": send(Qt.Key_Right, ""); break
        case "up": send(Qt.Key_Up, ""); break
        case "down": send(Qt.Key_Down, ""); break
        case "space": send(Qt.Key_Space, " "); break
        default: { const c = shift && !page ? k.toUpperCase() : k; send(c.toUpperCase().charCodeAt(0), c); if (shift === 1) shift = 0 }
        }
    }
    function at(x, y) { // the nearest key: there are no dead spots
        const unit = (width - 8) / 10, r = Math.max(0, Math.min(terminal ? 4 : 3, Math.floor((y - 8) / row))), u = (x - 4) / unit
        const l = keys.filter(k => k.y === r)
        return (l.find(k => u < k.x + k.w) ?? l[l.length - 1]).k
    }
    Timer {
        id: again
        property string key
        interval: 400; repeat: true; onTriggered: { interval = 60; root.press(key) }
    }
    MultiPointTouchArea {
        anchors.fill: parent
        onPressed: points => {
            const d = Object.assign({}, root.down)
            for (const p of points) {
                const k = root.at(p.x, p.y); d[p.pointId] = k
                if (["back", "left", "right", "up", "down"].includes(k)) { again.key = k; again.interval = 400; again.restart() } else again.stop()
                root.press(k)
            }
            root.down = d
        }
        onReleased: points => { again.stop(); const d = Object.assign({}, root.down); for (const p of points) delete d[p.pointId]; root.down = d }
        onCanceled: { again.stop(); root.down = {} }
    }
    Repeater {
        model: root.keys
        Item {
            id: key
            required property var modelData
            readonly property string k: modelData.k
            readonly property bool lit: Object.values(root.down).includes(k) || (k === "shift" && root.shift > 0) || (k === "ctrl" && root.ctrl) || (k === "alt" && root.alt)
            x: 4 + modelData.x * (root.width - 8) / 10; y: 8 + modelData.y * root.row; width: modelData.w * (root.width - 8) / 10; height: root.row
            Accessible.role: Accessible.Button; Accessible.name: k; Accessible.onPressAction: root.press(k)
            Rectangle { anchors { fill: parent; margins: 3 } radius: 5; color: key.lit ? Look.ink : Look.paper; border { width: 1.2; color: key.k === "shift" && root.shift === 2 ? Look.accent : Look.line } }
            Label {
                anchors.centerIn: parent; font.pixelSize: key.k.length > 1 && !(root.names[key.k]?.length === 1) ? 14 : 20; strong: key.k.length > 1; color: key.lit ? Look.paper : Look.ink
                text: key.k === "shift" && root.shift === 2 ? "⇪" : root.names[key.k] ?? (key.k.length === 1 && root.shift && !root.page ? key.k.toUpperCase() : key.k)
            }
        }
    }
}
