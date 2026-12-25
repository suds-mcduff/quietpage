// SPDX-License-Identifier: AGPL-3.0-or-later
// Sound, Wi-Fi and Bluetooth, through the tablet's own PipeWire, NetworkManager and BlueZ.
#pragma once
#include <QDBusMessage>
#include <QObject>
#include <QTimer>
#include <QVariantList>
#include <functional>

class Devices : public QObject {
    Q_OBJECT
    Q_PROPERTY(int volume READ volume WRITE setVolume NOTIFY soundChanged) // percent
    Q_PROPERTY(QVariantList outputs READ outputs NOTIFY soundChanged)      // sink, port, name, on
    Q_PROPERTY(bool wifi READ wifi WRITE setWifi NOTIFY wifiChanged)
    Q_PROPERTY(QString network READ network NOTIFY wifiChanged)            // empty: not connected
    Q_PROPERTY(QVariantList networks READ networks NOTIFY wifiChanged)     // in range, strongest first: ssid, signal, secure, company, uuid (saved), on
    Q_PROPERTY(QVariantList saved READ saved NOTIFY wifiChanged)           // uuid, ssid, automatic, manual, address, gateway, dns, on, now (the address in use)
    Q_PROPERTY(QString joining READ joining NOTIFY wifiChanged)
    Q_PROPERTY(bool looking READ looking NOTIFY wifiChanged)
    Q_PROPERTY(bool bluetooth READ bluetooth WRITE setBluetooth NOTIFY bluetoothChanged)
    Q_PROPERTY(bool hasBluetooth READ hasBluetooth NOTIFY bluetoothChanged)
    Q_PROPERTY(QVariantList paired READ paired NOTIFY bluetoothChanged)    // path, name, icon, connected, automatic, battery (-1: unknown)
    Q_PROPERTY(QVariantList found READ found NOTIFY bluetoothChanged)      // near and not paired yet: path, name, icon
    Q_PROPERTY(bool searching READ searching NOTIFY bluetoothChanged)
    Q_PROPERTY(bool discoverable READ discoverable WRITE setDiscoverable NOTIFY bluetoothChanged)
    Q_PROPERTY(QString btName READ btName WRITE setBtName NOTIFY bluetoothChanged)
    Q_PROPERTY(QString pairing READ pairing NOTIFY bluetoothChanged)       // path of the one being paired
public:
    explicit Devices(QObject *parent = nullptr);
    int volume() const { return m_volume; }
    void setVolume(int percent);
    QVariantList outputs() const { return m_outputs; }
    bool wifi() const { return m_wifi; }
    void setWifi(bool on);
    QString network() const { return m_network; }
    bool bluetooth() const { return m_bt; }
    void setBluetooth(bool on);
    bool hasBluetooth() const { return !m_adapter.isEmpty(); }
    QVariantList paired() const { return m_paired; }
    Q_INVOKABLE void refreshSound();
    void step(int by); // louder or softer than it is now, whatever changed it last
    Q_INVOKABLE void useOutput(const QString &sink, const QString &port);
    Q_INVOKABLE void connectDevice(const QString &path, bool on);
    QVariantList networks() const { return m_networks; }
    QVariantList saved() const { return m_saved; }
    QString joining() const { return m_joining; }
    bool looking() const { return m_looking; }
    Q_INVOKABLE void look();                                  // for networks
    Q_INVOKABLE void useSaved(const QString &uuid);
    // kind: empty for a network in range, else open, wpa-psk or sae for one typed in by hand
    Q_INVOKABLE void join(const QString &ssid, const QString &password = {}, const QString &kind = {});
    static QMap<QString, QVariantMap> profile(const QString &ssid, const QString &password, const QString &kind, const QString &user);
    Q_INVOKABLE void forget(const QString &uuid);
    Q_INVOKABLE void leave();
    Q_INVOKABLE void setAutomatic(const QString &uuid, bool on);
    Q_INVOKABLE bool setAddress(const QString &uuid, const QString &address, const QString &gateway, const QString &dns); // all empty: automatic; false: that isn't an address
    static QVariantList readNetworks(const QString &nmcli);
    static QVariantList readSaved(const QString &nmcli);
    QVariantList found() const { return m_found; }
    bool searching() const { return m_searching; }
    bool discoverable() const { return m_discoverable; }
    void setDiscoverable(bool on);
    QString btName() const { return m_btName; }
    void setBtName(const QString &name);
    QString pairing() const { return m_pairing; }
    Q_INVOKABLE void search(bool on);                         // for Bluetooth devices
    Q_INVOKABLE void pair(const QString &path);
    Q_INVOKABLE void unpair(const QString &path);
    Q_INVOKABLE void trust(const QString &path, bool on);     // may connect by itself
    Q_INVOKABLE void answer(bool yes, const QString &code = {});
    static QVariantList readSinks(const QByteArray &json, const QString &current, int *volume);
    static QString readNetwork(const QString &nmcli);
signals:
    void soundChanged();
    void stepped(int volume); // by a button on the side
    void wifiChanged();
    void bluetoothChanged();
    void failed(const QString &what);
    void wrongPassword(const QString &ssid, const QString &kind);
    void question(const QString &kind, const QString &name, const QString &code); // from a device being paired. kind: confirm, show, code, number, or over
private slots:
    void changed(const QString &what = {}) { // NetworkManager says something is different. Signal strengths and counters change all the time.
        if (!m_soon.isActive() && !what.endsWith(".AccessPoint") && !what.endsWith(".Statistics") && !what.endsWith(".Wireless")) m_soon.start();
    }
    void btChanged() { if (!m_btSoon.isActive()) m_btSoon.start(); } // BlueZ does
    void joined(uint state, uint reason);
private:
    void run(const QString &program, const QStringList &args, std::function<void(bool, const QByteArray &)> then = {});
    void refreshWifi();
    void refreshBluetooth();
    void pushVolume();
    int m_volume = 0, m_wanted = -1;
    bool m_pushing = false, m_wifi = false, m_bt = false;
    QVariantList m_outputs, m_paired;
    QString m_network, m_adapter;
    friend class PairAgent;
    void refreshSaved();
    void readSound(std::function<void()> then);
    void set(const QString &path, const char *interface, const char *name, const QVariant &v, const QString &problem = {});
    void bluez(const QString &path, const char *interface, const char *method, const QVariantList &args, std::function<void(const QString &error)> then, int timeout = 30000);
    void readyToPair(std::function<void()> then);
    void endJoin();
    QString nameOf(const QString &path) const;
    QVariantList m_networks, m_saved, m_found;
    QStringList m_older; // what was saved for the network being joined
    QString m_joining, m_joinKind, m_joinPath, m_active, m_btName, m_pairing;
    bool m_looking = false, m_searching = false, m_discoverable = false, m_agent = false;
    QTimer m_soon, m_btSoon, m_giveUp;
    QDBusMessage m_asked; // a question BlueZ waits for
};
