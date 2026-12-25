// SPDX-License-Identifier: AGPL-3.0-or-later
#include "clock.h"
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QTimeZone>
#include <ctime>

static const QString who = QStringLiteral("org.freedesktop.timedate1"), where = QStringLiteral("/org/freedesktop/timedate1");

Clock::Clock(QObject *parent) : QObject(parent) {
    QDBusConnection::systemBus().connect(who, where, "org.freedesktop.DBus.Properties", "PropertiesChanged", this, SLOT(refresh()));
    refresh();
}
QStringList Clock::zones() const {
    QStringList out;
    for (const QByteArray &z : QTimeZone::availableTimeZoneIds()) if (z == "UTC" || (z.contains('/') && !z.startsWith("Etc/") && !z.startsWith("posix") && !z.startsWith("right"))) out << QString::fromUtf8(z);
    return out;
}
void Clock::refresh() {
    const auto all = [this](const QString &name, const QString &path, const QString &interface, auto then) {
        auto m = QDBusMessage::createMethodCall(name, path, "org.freedesktop.DBus.Properties", "GetAll"); m << interface;
        auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m), this);
        connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, then] { w->deleteLater(); const QDBusPendingReply<QVariantMap> r = *w; if (!r.isError()) { then(r.value()); emit changed(); } });
    };
    all(who, where, who, [this](const QVariantMap &p) {
        m_auto = p["NTP"].toBool(); m_synced = p["NTPSynchronized"].toBool(); const QString z = p["Timezone"].toString();
        if (std::exchange(m_zone, z) != z) { tzset(); emit zoneChanged(); }
    });
    all("org.freedesktop.timesync1", "/org/freedesktop/timesync1", "org.freedesktop.timesync1.Manager", [this](const QVariantMap &p) { m_server = p["ServerName"].toString(); });
}
void Clock::call(const char *method, const QVariantList &args) {
    auto m = QDBusMessage::createMethodCall(who, where, who, method); m.setArguments(args + QVariantList{true}); // true: ask for a password if that's needed
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 180000), this); // you may take a while to type it
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        if (w->isError()) { const QString n = w->error().name(); emit failed(n.contains("AccessDenied") || n.contains("Interactive") || n.contains("NotAuthorized") ? tr("The clock wasn't changed") : tr("Couldn't change the clock: %1").arg(w->error().message())); }
        refresh();
    });
}
void Clock::setAutomatic(bool on) { call("SetNTP", {on}); }
void Clock::setZone(const QString &z) { if (QTimeZone(z.toUtf8()).isValid()) call("SetTimezone", {z}); }
void Clock::set(int y, int mo, int d, int h, int mi) {
    const QDateTime t(QDate(y, mo, d), QTime(h, mi)); if (!t.isValid()) { emit failed(tr("That date doesn't exist")); return; }
    call("SetTime", {t.toMSecsSinceEpoch() * 1000, false});
}
