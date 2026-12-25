// SPDX-License-Identifier: AGPL-3.0-or-later
pragma Singleton
import QtQuick
import QtCore
import Backend

// Colours, fonts and sizes. Sizes are in the mockup's units: the screen is 600x960 of them.
QtObject {
    id: look
    // paper, fill, ink, mute, line, rule, accent; grey: covers without colour
    readonly property var themes: [
        { id: "eink", name: "E-ink", from: "Modus Operandi", grey: true, c: ["#ffffff", "#f2f2f2", "#000000", "#595959", "#000000", "#c4c4c4", "#000000"] },
        { id: "einkt", name: "E-ink tinted", from: "Modus Operandi Tinted", grey: true, c: ["#fbf7f0", "#efe9dd", "#000000", "#595959", "#000000", "#c9b9b0", "#000000"] },
        { id: "dark", name: "Dark e-ink", from: "Modus Vivendi", grey: true, c: ["#000000", "#1e1e1e", "#ffffff", "#989898", "#ffffff", "#535353", "#ffffff"] },
        { id: "darkt", name: "Dark e-ink tinted", from: "Modus Vivendi Tinted", grey: true, c: ["#0d0e1c", "#1d2235", "#ffffff", "#989898", "#ffffff", "#4a4f69", "#ffffff"] },
        { id: "mid", name: "Midnight", from: "Tokyo Night", grey: false, c: ["#1a1b26", "#16161e", "#c0caf5", "#a9b1d6", "#a9b1d6", "#3b4261", "#7aa2f7"] },
        { id: "light", name: "Light", from: "Catppuccin Latte", grey: false, c: ["#eff1f5", "#e6e9ef", "#4c4f69", "#5c5f77", "#4c4f69", "#ccd0da", "#1e66f5"] }
    ].concat(Styles.themes)
    readonly property var fonts: Styles.fonts
    readonly property var theme: themes.find(t => t.id === (!saved.byDay ? saved.theme : day ? saved.dayTheme : saved.nightTheme)) ?? themes[0]
    readonly property var font: fonts.find(f => f.id === saved.font) ?? fonts[0]
    readonly property color paper: theme.c[0]
    readonly property color fill: theme.c[1]
    readonly property color ink: theme.c[2]
    readonly property color mute: theme.c[3]
    readonly property color line: theme.c[4]
    readonly property color rule: theme.c[5]
    readonly property color accent: theme.c[6]
    readonly property string ui: fonts.find(f => f.id === "atkinson")?.family ?? "sans-serif"
    readonly property real k: saved.menu
    property alias saved: saved

    property Settings store: Settings {
        id: saved
        property string theme: "eink"
        property string font: "literata"
        property int size: 22
        property real menu: 1
        property bool covers: true
        property real speed: 1
        property bool twelve: false
        property bool byDay: false
        property int offBattery: 600 // idle seconds until the screen goes off, 0: never
        property int offPlugged: 600
        property int lockBattery: 60 // seconds from then until it locks, -1: never
        property int lockPlugged: 60
        property int suspendBattery: -1 // the same, until it suspends
        property int suspendPlugged: -1
        property int dayFrom: 7 * 60 // minutes after midnight
        property int nightFrom: 19 * 60
        property string dayTheme: "eink"
        property string nightTheme: "dark"
        property string starredThemes: "eink,einkt,dark,darkt,mid,light"
        property string starredFonts: "literata,sourceserif,atkinson,own"
    }
    property var now: new Date()
    property Timer beat: Timer { interval: 5000; repeat: true; running: !Tablet.asleep; triggeredOnStart: true; onTriggered: look.now = new Date() }
    readonly property bool day: { const m = now.getHours() * 60 + now.getMinutes(), a = saved.dayFrom, b = saved.nightFrom; return a <= b ? m >= a && m < b : m >= a || m < b }
    function use(theme) { if (!saved.byDay) saved.theme = theme; else if (day) saved.dayTheme = theme; else saved.nightTheme = theme }
    function named(theme) { return themes.find(t => t.id === theme)?.name ?? "" }
    function clock(d) { return Qt.formatTime(d, saved.twelve ? "h:mm ap" : "HH:mm") }
    function at(minutes) { return clock(new Date(2000, 0, 1, Math.floor(minutes / 60), minutes % 60)) }
    function stamp(d) { return d.toLocaleDateString(Qt.locale(), "d MMM yyyy") + ", " + clock(d) }
    // The starred ones show in Settings, which has room for 6 themes and 4 fonts.
    function starred(theme) { return (theme ? saved.starredThemes : saved.starredFonts).split(",").filter(x => x) }
    function star(theme, id) { // false when there is no room
        let l = starred(theme)
        if (l.includes(id)) l = l.filter(x => x !== id)
        else if (l.length < (theme ? 6 : 4)) l.push(id)
        else return false
        if (theme) saved.starredThemes = l.join(","); else saved.starredFonts = l.join(",")
        return true
    }
    function isDark(t) { return Qt.color(t.c[0]).hslLightness < 0.5 }
    function hms(s) { s = Math.floor(s); const p = n => String(n).padStart(2, "0"); return Math.floor(s / 3600) + ":" + p(Math.floor(s % 3600 / 60)) + ":" + p(s % 60) }
    function span(s) { if (s < 59.5) return qsTr("%1 s").arg(Math.max(0, Math.round(s))); const m = Math.max(1, Math.round(s / 60)); return m < 60 ? qsTr("%1 min").arg(m) : qsTr("%1 h %2 min").arg(Math.floor(m / 60)).arg(m % 60) }
    function bytes(n) {
        return n >= 1e9 ? (n / 1e9).toFixed(1) + " GB" : n >= 1e6 ? (n / 1e6).toFixed(1) + " MB" : Math.max(1, Math.round(n / 1e3)) + " KB"
    }
}
