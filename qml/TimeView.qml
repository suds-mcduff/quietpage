// SPDX-License-Identifier: AGPL-3.0-or-later
import QtQuick
import Backend

Flickable {
    id: root
    signal ask(var q)
    property var when: new Date() // being set by hand
    contentHeight: col.height + 30; clip: true; boundsBehavior: Flickable.StopAtBounds
    Component.onCompleted: Clock.refresh()
    function shift(part, by) {
        const d = new Date(when)
        if (part === "day") d.setDate(d.getDate() + by); else if (part === "minute") d.setMinutes(d.getMinutes() + by); else if (part === "hour") d.setHours(d.getHours() + by)
        else { const day = d.getDate(); d.setDate(1); if (part === "month") d.setMonth(d.getMonth() + by); else d.setFullYear(Math.max(2024, Math.min(2099, d.getFullYear() + by))); d.setDate(Math.min(day, new Date(d.getFullYear(), d.getMonth() + 1, 0).getDate())) }
        when = d
    }
    function theme(day) {
        const l = Look.themes
        ask({ title: day ? qsTr("Theme by day") : qsTr("Theme by night"), options: l.map(t => ({ name: t.name, note: t.from })), current: l.findIndex(t => t.id === (day ? Look.saved.dayTheme : Look.saved.nightTheme)), done: i => { if (day) Look.saved.dayTheme = l[i].id; else Look.saved.nightTheme = l[i].id } })
    }
    Column {
        id: col
        width: root.width
        Setting { width: parent.width; label: qsTr("Clock"); note: Look.clock(Look.now); Segments { width: 230; options: [qsTr("24-hour"), qsTr("12-hour")]; current: Look.saved.twelve ? 1 : 0; onPicked: i => Look.saved.twelve = i === 1 } }
        Setting { width: parent.width; label: qsTr("Set by a time server"); note: !Clock.automatic ? qsTr("Off: the clock is set by hand") : Clock.synced ? (Clock.server ? qsTr("In step with %1").arg(Clock.server) : qsTr("In step")) : qsTr("Waiting for the server"); Switch { on: Clock.automatic; label: qsTr("Set by a time server"); onTapped: { root.when = new Date(); Clock.setAutomatic(!Clock.automatic) } } }
        Column {
            visible: !Clock.automatic; width: parent.width; topPadding: 12; bottomPadding: 12; spacing: 8
            Flow {
                width: parent.width; spacing: 14
                Stepper { label: qsTr("Day"); room: 40; text: root.when.getDate(); onStep: by => root.shift("day", by) }
                Stepper { label: qsTr("Month"); room: 50; text: Qt.formatDate(root.when, "MMM"); onStep: by => root.shift("month", by) }
                Stepper { label: qsTr("Year"); room: 50; text: root.when.getFullYear(); onStep: by => root.shift("year", by) }
                Stepper { label: qsTr("Hour"); room: 60; text: Look.saved.twelve ? Qt.formatTime(root.when, "h ap") : Qt.formatTime(root.when, "HH"); onStep: by => root.shift("hour", by) }
                Stepper { label: qsTr("Minute"); room: 40; text: Qt.formatTime(root.when, "mm"); onStep: by => root.shift("minute", by) }
                Btn { solid: true; label: qsTr("Set the clock"); onTapped: Clock.set(root.when.getFullYear(), root.when.getMonth() + 1, root.when.getDate(), root.when.getHours(), root.when.getMinutes()) }
            }
            Rectangle { width: parent.width; height: 1; color: Look.rule }
        }
        Setting { width: parent.width; opens: true; label: qsTr("Time zone"); note: Clock.zone.replace(/_/g, " "); onTapped: root.ask({ title: qsTr("Time zone"), options: Clock.zones.map(z => ({ name: z.replace(/_/g, " ") })), current: Clock.zones.indexOf(Clock.zone), done: i => Clock.setZone(Clock.zones[i]) }); Icon { name: "right"; size: 20 } }
        Label { topPadding: 22; bottomPadding: 6; strong: true; color: Look.mute; text: qsTr("Light and dark") }
        Setting { width: parent.width; label: qsTr("Change the theme by day and night"); note: Look.saved.byDay ? (Look.day ? qsTr("It is day now") : qsTr("It is night now")) : ""; Switch { on: Look.saved.byDay; label: qsTr("Change the theme by day and night"); onTapped: Look.saved.byDay = !Look.saved.byDay } }
        Setting { visible: Look.saved.byDay; width: parent.width; label: qsTr("Light from"); note: qsTr("Sunrise, more or less"); Stepper { label: qsTr("Light from"); room: 84; text: Look.at(Look.saved.dayFrom); onStep: by => Look.saved.dayFrom = (Look.saved.dayFrom + by * 15 + 1440) % 1440 } }
        Setting { visible: Look.saved.byDay; width: parent.width; label: qsTr("Dark from"); note: qsTr("Sunset, more or less"); Stepper { label: qsTr("Dark from"); room: 84; text: Look.at(Look.saved.nightFrom); onStep: by => Look.saved.nightFrom = (Look.saved.nightFrom + by * 15 + 1440) % 1440 } }
        Setting { visible: Look.saved.byDay; width: parent.width; opens: true; label: qsTr("Theme by day"); note: Look.named(Look.saved.dayTheme); onTapped: root.theme(true); Icon { name: "right"; size: 20 } }
        Setting { visible: Look.saved.byDay; width: parent.width; opens: true; label: qsTr("Theme by night"); note: Look.named(Look.saved.nightTheme); onTapped: root.theme(false); Icon { name: "right"; size: 20 } }
    }
}
