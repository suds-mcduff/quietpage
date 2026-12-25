// SPDX-License-Identifier: AGPL-3.0-or-later
#include "tablet.h"
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QEvent>
#include <QGuiApplication>
#include <QHash>
#include <QKeyEvent>
#include <QRegularExpression>
#include <QScreen>
#include <QStandardPaths>
#include <QWindow>

static QString first(const QString &dir, const QString &file) { // the first device under dir that has this file
    for (const QString &d : QDir(dir).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (QFile::exists(dir + "/" + d + "/" + file)) return dir + "/" + d;
    return {};
}
static QString read(const QString &path) { QFile f(path); return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed() : QString(); }

QString Tablet::turn(int degrees) { degrees = (degrees % 360 + 360) / 90 % 4 * 90; return degrees ? QString::number(degrees) : QStringLiteral("normal"); }

Tablet::Tablet(bool session, int turned, QObject *parent) : QObject(parent), m_session(session), m_offset(turned) {
    m_backlight = first("/sys/class/backlight", "max_brightness");
    m_max = read(m_backlight + "/max_brightness");
    if (m_max.toInt() > 0) m_bright = qMax(5, 100 * read(m_backlight + "/brightness").toInt() / m_max.toInt());
    readBattery();
    connect(&m_tick, &QTimer::timeout, this, &Tablet::readBattery); m_tick.start(5000);

    if (!session) { m_auto = false; return; }
    m_idle.setSingleShot(true); m_lockIn.setSingleShot(true); connect(&m_lockIn, &QTimer::timeout, this, &Tablet::lockDue);
    m_suspendIn.setSingleShot(true); connect(&m_suspendIn, &QTimer::timeout, this, &Tablet::suspendDue);
    QDBusConnection::systemBus().connect("org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager", "PrepareForSleep", this, SLOT(onSleep(bool)));
    connect(&m_idle, &QTimer::timeout, this, [this] { if (m_elsewhere && !m_locked) emit wondering(); else sleep(true); });
    rest();
    qApp->installEventFilter(this);

    connect(&m_sensor, &QProcess::readyReadStandardOutput, this, [this] {
        // "    Accelerometer orientation changed: left-up"
        static const QRegularExpression re("orientation(?: changed)?: ([a-z-]+)");
        static const QHash<QString, int> to{{"normal", 0}, {"left-up", 90}, {"bottom-up", 180}, {"right-up", 270}};
        for (const QByteArray &l : m_sensor.readAllStandardOutput().split('\n')) {
            const auto m = re.match(QString::fromUtf8(l));
            if (m.hasMatch() && to.contains(m.captured(1))) rotate(turn(to[m.captured(1)] + m_offset));
        }
    });
    setAutoRotate(true);
}
Tablet::~Tablet() {
    if (m_asleep) light(m_bright);
    m_sensor.disconnect(); m_sensor.terminate();
    if (!m_sensor.waitForFinished(1000)) m_sensor.kill();
}

void Tablet::readBattery() {
    static const QString dev = first("/sys/class/power_supply", "capacity");
    if (dev.isEmpty()) return;
    bool ok; const int b = read(dev + "/capacity").toInt(&ok);
    const QString s = read(dev + "/status");
    m_battery = ok ? b : -1; m_charging = s == "Charging" || s == "Full";
    // Plugged in counts too: a weak charger can be connected while the battery still goes down.
    const QDir all("/sys/class/power_supply"); for (const QString &d : all.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) m_charging |= read(all.filePath(d) + "/online") == "1";
    emit batteryChanged();
}

// logind lets the user at the screen set the backlight without being root.
void Tablet::light(int percent) {
    if (m_max.toInt() <= 0) return;
    auto m = QDBusMessage::createMethodCall("org.freedesktop.login1", "/org/freedesktop/login1/session/auto", "org.freedesktop.login1.Session", "SetBrightness");
    m << "backlight" << QDir(m_backlight).dirName() << uint(qRound(m_max.toInt() * percent / 100.0));
    QDBusConnection::systemBus().asyncCall(m);
}
void Tablet::setBrightness(int p) {
    p = qBound(5, p, 100); // never fully dark by accident
    if (p == m_bright) return;
    m_bright = p; light(p); emit brightnessChanged();
}
void Tablet::sleep(bool on) {
    if (on == m_asleep || !m_session) return;
    m_asleep = on; light(on ? 0 : m_bright); emit asleepChanged();
    if (!on) { m_lockIn.stop(); m_suspendIn.stop(); return rest(); }
    if (!m_locked && m_lockAfter >= 0) m_lockIn.start(m_lockAfter * 1000);
    later();
}
void Tablet::suspend() {
    sleep(true); m_suspendIn.stop();
    QTimer::singleShot(800, this, [this] { if (m_asleep) login1("Suspend"); }); // the lock screen is drawn and a recording closed first
}
void Tablet::onSleep(bool going) { if (going) return; m_resumed.start(); wake(); }
void Tablet::rest() { if (!m_session) return; if (const int s = m_locked ? 30 : m_screenAfter; s > 0) m_idle.start(s * 1000); else m_idle.stop(); }
bool Tablet::eventFilter(QObject *, QEvent *e) {
    switch (e->type()) {
    case QEvent::TouchBegin: case QEvent::MouseButtonPress: case QEvent::KeyPress:
        if (m_asleep) { sleep(false); m_swallow = true; return true; }
        m_swallow = false; rest(); break;
    case QEvent::TouchUpdate: case QEvent::TouchEnd: case QEvent::MouseMove: case QEvent::MouseButtonRelease: case QEvent::KeyRelease:
        if (m_swallow) return true; // the rest of the touch that woke the screen
        break;
    default: break;
    }
    return false;
}

void Tablet::setAutoRotate(bool on) {
    if (!m_session) return;
    m_auto = on;
    if (on && m_sensor.state() == QProcess::NotRunning && !QStandardPaths::findExecutable("monitor-sensor").isEmpty()) m_sensor.start("monitor-sensor", {"--accel"});
    else if (!on) m_sensor.terminate();
    emit autoRotateChanged();
}
void Tablet::rotate(const QString &t) {
    if (!m_auto || t == m_turned || QGuiApplication::platformName() != "wayland") return;
    m_turned = t;
    QProcess::startDetached("wlr-randr", {"--output", QGuiApplication::primaryScreen()->name(), "--transform", t});
}

QString Tablet::home() const { return QDir::homePath(); }
QString Tablet::shell() const { return qEnvironmentVariable("SHELL", "/bin/bash"); }
void Tablet::type(int key, const QString &text, int modifiers) {
    QWindow *w = QGuiApplication::focusWindow();
    for (const auto t : {QEvent::KeyPress, QEvent::KeyRelease}) if (w) { QKeyEvent e(t, key, Qt::KeyboardModifiers(modifiers), text); QCoreApplication::sendEvent(w, &e); }
}
void Tablet::login1(const char *method) {
    if (!m_session) return;
    auto m = QDBusMessage::createMethodCall("org.freedesktop.login1", "/org/freedesktop/login1", "org.freedesktop.login1.Manager", method);
    m << false;
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        if (w->isError()) { wake(); emit failed(w->error().message()); }
        w->deleteLater();
    });
}
void Tablet::logOut() { qApp->quit(); } // the session ends when the app does
void Tablet::restart() { login1("Reboot"); }
void Tablet::shutDown() { login1("PowerOff"); }
