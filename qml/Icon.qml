// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import QtQuick.Shapes

Item {
    id: root
    property string name
    property color color: Look.ink
    property real size: 26
    property string extra: ""
    property bool filled: false
    readonly property var paths: ({
        home: "M3 11 12 3l9 8M5 10v10h5v-6h4v6h5V10", back: "M20 12H5M11 6l-6 6 6 6",
        rotate: "M4 12a8 8 0 0 1 13.7-5.6L20 9M20 4v5h-5M20 12a8 8 0 0 1-13.7 5.6L4 15M4 20v-5h5",
        bulb: "M9 18h6M10 21h4M12 3a6 6 0 0 0-3.5 10.9c.6.5 1 1.2 1 2.1h5c0-.9.4-1.6 1-2.1A6 6 0 0 0 12 3z",
        lock: "M6 11h12v9H6zM8.5 11V8a3.5 3.5 0 0 1 7 0v3", undo: "M9 14L4 9l5-5M4 9h10a6 6 0 0 1 0 12h-3",
        pen: "M4 20l1-4L16 5l3 3L8 19zM14 7l3 3", marker: "M4 20h16M7 16l-1-3 9-9 4 4-9 9zM7 16l3 1", eraser: "M9 19h11M4 14l9-9 6 6-8 8H8zM8.5 9.5l6 6",
        suspend: "M19.5 14.2A8 8 0 1 1 9.8 4.5a6.5 6.5 0 0 0 9.7 9.7z",
        power: "M12 3v8M6.4 6.6a8 8 0 1 0 11.2 0",
        folder: "M3 7a2 2 0 0 1 2-2h4l2 2h8a2 2 0 0 1 2 2v8a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z",
        expand: "M14 4h6v6M20 4l-7 7M10 20H4v-6M4 20l7-7", shrink: "M20 10h-6V4M14 10l6-6M4 14h6v6M10 14l-6 6",
        star: "M12 4l2.4 5 5.4.7-4 3.8 1 5.4-4.8-2.6-4.8 2.6 1-5.4-4-3.8 5.4-.7z", check: "M5 12.5l4.5 4.5L19 7",
        menu: "M4 7h16M4 12h16M4 17h16",
        grid: "M4 4h7v7H4zM13 4h7v7h-7zM4 13h7v7H4zM13 13h7v7h-7z",
        list: "M8 6h12M8 12h12M8 18h12M4 6h.01M4 12h.01M4 18h.01",
        book: "M12 6c-2-1.5-5-2-8-2v14c3 0 6 .5 8 2 2-1.5 5-2 8-2V4c-3 0-6 .5-8 2zM12 6v14",
        books: "M4 20V5M9 20V5M4 5h5M4 9h5M4 20h5M13 20l-1-14 4-1 3 14z",
        right: "M9 5l7 7-7 7", left: "M15 5l-7 7 7 7", restart: "M4 12a8 8 0 1 0 3-6.2M4 4v4h4",
        logout: "M9 4H5a1 1 0 0 0-1 1v14a1 1 0 0 0 1 1h4M16 8l4 4-4 4M20 12H9",
        trash: "M5 7h14M10 7V4h4v3M7 7l1 13h8l1-13M10.5 11v5M13.5 11v5",
        info: "M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18zM12 11v5M12 8h.01",
        bt: "M7 7l10 10-5 4V3l5 4L7 17", vol: "M4 9v6h4l5 4V5L8 9H4zM16.5 8.5a5 5 0 0 1 0 7M19 6a8.5 8.5 0 0 1 0 12",
        wifi: "M2.5 9a14 14 0 0 1 19 0M5.5 12.5a9.5 9.5 0 0 1 13 0M8.6 16a5 5 0 0 1 6.8 0M12 19.3h.01",
        phones: "M4 14v-2a8 8 0 0 1 16 0v2M4 14h3v6H5a1 1 0 0 1-1-1zM20 14h-3v6h2a1 1 0 0 0 1-1z",
        play: "M8 5l11 7-11 7z", pause: "M7 5h3.5v14H7zM13.5 5H17v14h-3.5z", plus: "M12 5v14M5 12h14",
        server: "M4 5h16v6H4zM4 13h16v6H4zM8 8h.01M8 16h.01",
        wifi2: "M5.5 12.5a9.5 9.5 0 0 1 13 0M8.6 16a5 5 0 0 1 6.8 0M12 19.3h.01", wifi1: "M8.6 16a5 5 0 0 1 6.8 0M12 19.3h.01",
        down: "M5 9l7 7 7-7", close: "M6 6l12 12M18 6L6 18", bolt: "M13 3L6 13h5l-1 8 7-10h-5z",
        keys: "M3 6h18v12H3zM7 10h.01M11 10h.01M15 10h.01M8 14h8", mic: "M12 3a3 3 0 0 0-3 3v5a3 3 0 0 0 6 0V6a3 3 0 0 0-3-3zM6 11a6 6 0 0 0 12 0M12 17v4M9 21h6",
        search: "M10.5 4a6.5 6.5 0 1 0 0 13 6.5 6.5 0 0 0 0-13zM15.5 15.5L20 20", picture: "M4 5h16v14H4zM4 16l5-5 4 4 2-2 5 5M15.5 9h.01", download: "M5 20h14",
        gear: "M4 7h9M17 7h3M4 17h3M11 17h9M15 5v4M9 15v4"
    })
    implicitWidth: size; implicitHeight: size
    Shape {
        width: 24; height: 24; scale: root.size / 24; transformOrigin: Item.TopLeft
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: root.color; strokeWidth: 1.8; fillColor: root.filled ? root.color : "transparent"
            capStyle: ShapePath.RoundCap; joinStyle: ShapePath.RoundJoin
            PathSvg { path: (root.paths[root.name] ?? "") + root.extra }
        }
    }
}
