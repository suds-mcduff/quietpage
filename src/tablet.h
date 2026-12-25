// SPDX-License-Identifier: AGPL-3.0-or-later
// The tablet itself: battery, brightness, rotation and power.
#pragma once
#include <QElapsedTimer>
#include <QObject>
#include <QProcess>
#include <QTimer>

class Tablet : public QObject {
    Q_OBJECT
    Q_PROPERTY(int battery READ battery NOTIFY batteryChanged) // percent, -1 if unknown
    Q_PROPERTY(bool charging READ charging NOTIFY batteryChanged)
    Q_PROPERTY(int brightness READ brightness WRITE setBrightness NOTIFY brightnessChanged) // percent
    Q_PROPERTY(bool autoRotate READ autoRotate WRITE setAutoRotate NOTIFY autoRotateChanged)
    Q_PROPERTY(bool asleep READ asleep NOTIFY asleepChanged)
public:
    static QString turn(int degrees); // as wlr-randr calls it
    // session: Quietpage is the whole login session. If not, it is a window among others, and the screen, lock, rotation and power are not its business.
    // turned: degrees to add when the sensor and the panel don't agree on which way is up.
    explicit Tablet(bool session = true, int turned = 0, QObject *parent = nullptr);
    Q_PROPERTY(bool session READ session CONSTANT)
    bool session() const { return m_session; }
    ~Tablet() override;
    int battery() const { return m_battery; }
    bool charging() const { return m_charging; }
    int brightness() const { return m_bright; }
    void setBrightness(int percent);
    bool autoRotate() const { return m_auto; }
    void setAutoRotate(bool on);
    bool asleep() const { return m_asleep; }
    Q_PROPERTY(bool elsewhere MEMBER m_elsewhere) // another program has the screen, so touches don't come past here
    Q_PROPERTY(bool locked READ locked WRITE setLocked NOTIFY asleepChanged) // the lock screen goes dark sooner
    bool locked() const { return m_locked; }
    void setLocked(bool on) { m_locked = on; if (on) m_lockIn.stop(); if (!m_asleep) rest(); emit asleepChanged(); }
    Q_PROPERTY(int screenAfter READ screenAfter WRITE setScreenAfter NOTIFY asleepChanged) // idle seconds until the screen goes off, 0: never
    Q_PROPERTY(int lockAfter MEMBER m_lockAfter) // seconds from then until lockDue, -1: never
    Q_PROPERTY(int suspendAfter READ suspendAfter WRITE setSuspendAfter NOTIFY asleepChanged) // the same, until suspendDue
    int suspendAfter() const { return m_suspendAfter; }
    void setSuspendAfter(int s) { if (s == m_suspendAfter) return; m_suspendAfter = s; m_suspendIn.stop(); if (m_asleep) later(); emit asleepChanged(); } // a charger can come or go in the dark
    Q_INVOKABLE void later() { if (m_suspendAfter >= 0) m_suspendIn.start(qMax(1, m_suspendAfter) * 1000); }
    Q_INVOKABLE void suspend();
    void press() { // the power button. Held down it repeats, first after 600 ms: still one press. And the one that ended a suspend must not lock again
        if (!m_session) return;
        const bool held = m_pressed.isValid() && m_pressed.elapsed() < 700; m_pressed.start();
        if (!held && (!m_resumed.isValid() || m_resumed.elapsed() > 2000)) emit powerKey();
    }
    int screenAfter() const { return m_screenAfter; }
    void setScreenAfter(int s) { if (s == m_screenAfter) return; m_screenAfter = s; if (!m_asleep) rest(); emit asleepChanged(); }
    Q_PROPERTY(QString home READ home CONSTANT)
    Q_PROPERTY(QString shell READ shell CONSTANT)
    QString home() const;
    QString shell() const;
    Q_INVOKABLE void type(int key, const QString &text, int modifiers); // what the on-screen keyboard presses
    Q_INVOKABLE void wake() { if (m_asleep) sleep(false); else rest(); }
    Q_INVOKABLE void darken() { sleep(true); }
    Q_INVOKABLE void logOut();
    Q_INVOKABLE void restart();
    Q_INVOKABLE void shutDown();
signals:
    void batteryChanged();
    void brightnessChanged();
    void autoRotateChanged();
    void asleepChanged();
    void failed(const QString &what);
    void wondering(); // idle, but elsewhere: is anything still happening there?
    void lockDue();
    void suspendDue();
    void powerKey();
    void volumeKey(int by);
protected:
    bool eventFilter(QObject *o, QEvent *e) override; // any touch restarts the idle timer, or wakes the screen
private slots:
    void onSleep(bool going); // from logind
private:
    void readBattery();
    void light(int percent);
    void sleep(bool on);
    void rest(); // starts counting idle time again
    void rotate(const QString &transform);
    void login1(const char *method);
    int m_battery = -1, m_bright = 100, m_screenAfter = 600, m_lockAfter = 0, m_suspendAfter = -1;
    bool m_charging = false, m_auto = true, m_asleep = false, m_swallow = false, m_elsewhere = false, m_locked = false;
    const bool m_session;
    const int m_offset;
    QString m_backlight, m_max, m_turned, m_output;
    QProcess m_sensor;
    QTimer m_idle, m_tick, m_lockIn, m_suspendIn;
    QElapsedTimer m_resumed, m_pressed;
};
