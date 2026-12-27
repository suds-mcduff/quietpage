// SPDX-License-Identifier: AGPL-3.0-or-later
#include "devices.h"
#include <QDBusConnection>
#include <QDBusContext>
#include <QDBusInterface>
#include <QDBusMetaType>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>

using Interfaces = QMap<QString, QVariantMap>;
using Objects = QMap<QDBusObjectPath, Interfaces>;
Q_DECLARE_METATYPE(Interfaces)
Q_DECLARE_METATYPE(Objects)

Devices::Devices(QObject *parent) : QObject(parent) {
    qDBusRegisterMetaType<Interfaces>(); qDBusRegisterMetaType<Objects>();
    for (QTimer *t : {&m_soon, &m_btSoon}) { t->setSingleShot(true); t->setInterval(300); }
    connect(&m_soon, &QTimer::timeout, this, &Devices::refreshWifi); connect(&m_btSoon, &QTimer::timeout, this, &Devices::refreshBluetooth);
    m_giveUp.setSingleShot(true); m_giveUp.setInterval(60000); connect(&m_giveUp, &QTimer::timeout, this, [this] { joined(4, 0); });
    auto bus = QDBusConnection::systemBus();
    bus.connect("org.freedesktop.NetworkManager", {}, "org.freedesktop.DBus.Properties", "PropertiesChanged", this, SLOT(changed(QString)));
    bus.connect("org.bluez", {}, "org.freedesktop.DBus.Properties", "PropertiesChanged", this, SLOT(btChanged()));
    for (const char *what : {"InterfacesAdded", "InterfacesRemoved"}) bus.connect("org.bluez", "/", "org.freedesktop.DBus.ObjectManager", what, this, SLOT(btChanged()));
    m_soon.start(); m_btSoon.start(); refreshSound();
}
void Devices::run(const QString &program, const QStringList &args, std::function<void(bool, const QByteArray &)> then) {
    auto *p = new QProcess(this);
    p->setStandardErrorFile(QProcess::nullDevice());
    const auto done = [p, then](bool ok) { if (then) then(ok, p->readAllStandardOutput()); p->deleteLater(); };
    connect(p, &QProcess::finished, this, [done](int code, QProcess::ExitStatus s) { done(!code && s == QProcess::NormalExit); });
    connect(p, &QProcess::errorOccurred, this, [done](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) done(false); });
    p->start(program, args);
}

// ---- sound

QVariantList Devices::readSinks(const QByteArray &json, const QString &current, int *volume) {
    QVariantList out;
    for (const auto &v : QJsonDocument::fromJson(json).array()) {
        const auto s = v.toObject(); const QString name = s["name"].toString(), active = s["active_port"].toString(); const bool on = name == current;
        if (on && volume) { const auto ch = s["volume"].toObject(); int n = 0; for (const auto &c : ch) n = qMax(n, c.toObject()["value_percent"].toString().chopped(1).toInt()); *volume = s["mute"].toBool() ? 0 : n; }
        if (name == "auto_null") continue;
        const auto add = [&](const QString &port, const QString &what, bool used) { out << QVariantMap{{"sink", name}, {"port", port}, {"name", what}, {"on", on && used}}; };
        if (name.startsWith("bluez")) { add({}, s["description"].toString(), true); continue; }
        for (const auto &w : s["ports"].toArray()) {
            const auto p = w.toObject(); const QString type = p["type"].toString();
            if (p["availability"].toString() == "not available") continue; // nothing plugged in
            add(p["name"].toString(), type == "Speaker" ? tr("Speaker") : type == "Headphones" ? tr("Headphones") : type == "HDMI" ? tr("HDMI") : p["description"].toString(), p["name"].toString() == active);
        }
    }
    return out;
}
void Devices::refreshSound() { readSound({}); }
void Devices::step(int by) { readSound([this, by] { setVolume(m_volume + by); emit stepped(m_volume); }); }
void Devices::readSound(std::function<void()> then) {
    run("pactl", {"get-default-sink"}, [this, then](bool ok, const QByteArray &sink) {
        if (!ok) return;
        run("pactl", {"-f", "json", "list", "sinks"}, [this, sink, then](bool ok, const QByteArray &json) {
            if (!ok) return;
            int v = m_volume; m_outputs = readSinks(json, QString::fromUtf8(sink).trimmed(), &v);
            if (!m_pushing) m_volume = qMin(v, 100);
            emit soundChanged(); if (then) then();
        });
    });
}
void Devices::setVolume(int p) { m_volume = m_wanted = qBound(0, p, 100); emit soundChanged(); if (!m_pushing) pushVolume(); }
void Devices::pushVolume() { // while a finger slides, only the latest value is sent
    if (m_wanted < 0) return;
    m_pushing = true; const QString v = QString::number(std::exchange(m_wanted, -1)) + "%";
    run("pactl", {"set-sink-volume", "@DEFAULT_SINK@", v}, [this](bool, const QByteArray &) { run("pactl", {"set-sink-mute", "@DEFAULT_SINK@", "0"}, [this](bool, const QByteArray &) { m_pushing = false; pushVolume(); }); });
}
void Devices::useOutput(const QString &sink, const QString &port) {
    run("pactl", {"set-default-sink", sink}, [=, this](bool ok, const QByteArray &) {
        if (!ok) { emit failed(tr("Couldn't switch the sound output")); return; }
        if (port.isEmpty()) return refreshSound();
        run("pactl", {"set-sink-port", sink, port}, [this](bool, const QByteArray &) { refreshSound(); });
    });
}

// ---- Wi-Fi

QString Devices::readNetwork(const QString &t) { // lines like wifi:connected:Home\: upstairs
    for (const QString &l : t.split('\n')) if (l.startsWith("wifi:connected:")) return l.mid(15).replace(QRegularExpression("\\\\(.)"), "\\1");
    return {};
}
static QStringList fields(const QString &line) { // nmcli -t puts a \ before a : or \ that isn't a separator
    QStringList out{QString()};
    for (int i = 0; i < line.size(); i++) { if (line[i] == '\\' && i + 1 < line.size()) out.last() += line[++i]; else if (line[i] == ':') out << QString(); else out.last() += line[i]; }
    return out;
}
QVariantList Devices::readNetworks(const QString &t) { // IN-USE,SIGNAL,SECURITY,SSID
    QMap<QString, QVariantMap> best;
    for (const QString &l : t.split('\n')) {
        const QStringList f = fields(l); if (f.size() != 4 || f[3].isEmpty()) continue; // no name: a hidden one
        const bool on = f[0] == "*" || best.value(f[3])["on"].toBool(); const int signal = qMax(f[1].toInt(), best.value(f[3])["signal"].toInt()); // one name can be several access points
        best[f[3]] = {{"ssid", f[3]}, {"signal", signal}, {"secure", !f[2].isEmpty() && f[2] != "--" && f[2] != "OWE"}, {"company", f[2].contains("802.1X")}, {"on", on}, {"uuid", ""}};
    }
    QVariantList out; for (const auto &n : std::as_const(best)) out << n;
    std::stable_sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) { const auto k = [](const QVariant &v) { return std::pair(!v.toMap()["on"].toBool(), -v.toMap()["signal"].toInt()); }; return k(a) < k(b); });
    return out;
}
QVariantList Devices::readSaved(const QString &t) { // "name:value" lines, an empty line between networks
    QVariantList out;
    for (const QString &block : t.split("\n\n", Qt::SkipEmptyParts)) {
        QMap<QString, QString> v;
        for (const QString &l : block.split('\n')) { const int i = int(l.indexOf(':')); if (i > 0) v.insert(l.left(i), fields(l.mid(i + 1)).join(':')); }
        if (v["connection.uuid"].isEmpty() || v["802-11-wireless.ssid"].isEmpty()) continue;
        out << QVariantMap{{"uuid", v["connection.uuid"]}, {"ssid", v["802-11-wireless.ssid"]}, {"automatic", v["connection.autoconnect"] == "yes"}, {"manual", v["ipv4.method"] == "manual"}, {"address", v["ipv4.addresses"]}, {"gateway", v["ipv4.gateway"]}, {"dns", v["ipv4.dns"]}, {"on", v.contains("IP4.ADDRESS[1]")}, {"now", v["IP4.ADDRESS[1]"].section('/', 0, 0)}};
    }
    std::sort(out.begin(), out.end(), [](const QVariant &a, const QVariant &b) { return a.toMap()["ssid"].toString().localeAwareCompare(b.toMap()["ssid"].toString()) < 0; });
    return out;
}
void Devices::refreshWifi() {
    run("nmcli", {"-t", "-f", "WIFI", "general"}, [this](bool ok, const QByteArray &on) {
        if (!ok) return;
        run("nmcli", {"-t", "-f", "TYPE,STATE,CONNECTION", "device"}, [this, on](bool, const QByteArray &d) { const bool was = m_wifi; const QString before = m_network; m_wifi = on.trimmed() == "enabled"; m_network = readNetwork(QString::fromUtf8(d)); if (was != m_wifi || before != m_network) emit wifiChanged(); refreshSaved(); });
    });
}
void Devices::refreshSaved() {
    run("nmcli", {"-t", "-f", "UUID,TYPE", "connection", "show"}, [this](bool, const QByteArray &all) {
        QStringList ids; for (const QString &l : QString::fromUtf8(all).split('\n')) if (l.endsWith(":802-11-wireless")) ids << l.section(':', 0, 0);
        const auto show = [this](const QByteArray &details) {
            const QVariantList before = std::exchange(m_saved, readSaved(QString::fromUtf8(details)));
            run("nmcli", {"-t", "-f", "IN-USE,SIGNAL,SECURITY,SSID", "device", "wifi", "list", "--rescan", "no"}, [this, before](bool, const QByteArray &near) {
                const QVariantList had = m_networks; m_networks = m_wifi ? readNetworks(QString::fromUtf8(near)) : QVariantList();
                for (QVariant &n : m_networks) for (const QVariant &s : std::as_const(m_saved)) if (auto m = n.toMap(); s.toMap()["ssid"] == m["ssid"]) { m["uuid"] = s.toMap()["uuid"]; n = m; }
                if (had != m_networks || before != m_saved) emit wifiChanged(); // or a list being scrolled jumps back
            });
        };
        if (ids.isEmpty()) show({});
        else run("nmcli", QStringList{"-t", "-f", "connection.uuid,connection.autoconnect,802-11-wireless.ssid,ipv4.method,ipv4.addresses,ipv4.gateway,ipv4.dns,IP4.ADDRESS", "connection", "show"} + ids, [show](bool, const QByteArray &d) { show(d); });
    });
}
void Devices::look() {
    if (m_looking || !m_wifi) return;
    m_looking = true; emit wifiChanged();
    run("nmcli", {"-t", "-f", "SSID", "device", "wifi", "list", "--rescan", "yes"}, [this](bool, const QByteArray &) { m_looking = false; emit wifiChanged(); refreshSaved(); });
}
void Devices::endJoin() { m_giveUp.stop(); m_joining.clear(); m_joinPath.clear(); m_active.clear(); emit wifiChanged(); changed(); }
void Devices::useSaved(const QString &uuid) {
    if (!m_joining.isEmpty()) return;
    for (const QVariant &s : std::as_const(m_saved)) if (s.toMap()["uuid"] == uuid) m_joining = s.toMap()["ssid"].toString();
    emit wifiChanged();
    run("nmcli", {"-w", "45", "connection", "up", "uuid", uuid}, [this, ssid = m_joining](bool ok, const QByteArray &) { endJoin(); if (!ok) emit wrongPassword(ssid, {}); });
}
QMap<QString, QVariantMap> Devices::profile(const QString &ssid, const QString &password, const QString &kind, const QString &user) {
    // Yours only, so it needs no administrator. NetworkManager fills in the rest from what the network says about itself.
    Interfaces p{{"connection", {{"id", ssid}, {"type", "802-11-wireless"}, {"permissions", QStringList{"user:" + user + ":"}}}}, {"802-11-wireless", {{"ssid", ssid.toUtf8()}}}};
    if (!kind.isEmpty()) p["802-11-wireless"]["hidden"] = true;
    if (!password.isEmpty()) { p["802-11-wireless-security"]["psk"] = password; if (!kind.isEmpty()) p["802-11-wireless-security"]["key-mgmt"] = kind; }
    return p;
}
void Devices::join(const QString &ssid, const QString &password, const QString &kind) {
    if (ssid.isEmpty() || !m_joining.isEmpty()) return;
    m_joining = ssid; m_joinKind = kind; m_older.clear(); emit wifiChanged();
    for (const QVariant &s : std::as_const(m_saved)) if (s.toMap()["ssid"] == ssid) m_older << s.toMap()["uuid"].toString();
    // Over the bus and not with nmcli: a password on a command line can be read by every program.
    run("nmcli", {"-t", "-f", "DBUS-PATH,TYPE", "device"}, [=, this](bool, const QByteArray &d) {
        QString device; for (const QString &l : QString::fromUtf8(d).split('\n')) if (l.endsWith(":wifi")) device = l.section(':', 0, 0);
        if (device.isEmpty()) { endJoin(); emit failed(tr("This device's Wi-Fi isn't available")); return; }
        run("nmcli", {"-t", "-f", "DBUS-PATH,SIGNAL,SSID", "device", "wifi", "list", "--rescan", "no"}, [=, this](bool, const QByteArray &near) {
            // NetworkManager reads the kind of security from the access point, but only when told which one. Not found: a hidden network
            QString ap = "/"; int best = -1;
            for (const QString &l : QString::fromUtf8(near).split('\n')) if (const QStringList f = fields(l); f.size() == 3 && f[2] == ssid && f[1].toInt() > best) { ap = f[0]; best = f[1].toInt(); }
            auto m = QDBusMessage::createMethodCall("org.freedesktop.NetworkManager", "/org/freedesktop/NetworkManager", "org.freedesktop.NetworkManager", "AddAndActivateConnection");
            m << QVariant::fromValue(profile(ssid, password, kind == "open" ? QString("none") : kind, qEnvironmentVariable("USER"))) << QVariant::fromValue(QDBusObjectPath(device)) << QVariant::fromValue(QDBusObjectPath(ap));
            auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, 60000), this);
            connect(w, &QDBusPendingCallWatcher::finished, this, [=, this] {
                w->deleteLater();
                const QDBusPendingReply<QDBusObjectPath, QDBusObjectPath> r = *w;
                if (r.isError()) { endJoin(); if (r.error().name().endsWith("InvalidProperty")) emit wrongPassword(ssid, kind); else emit failed(tr("Couldn't connect to %1").arg(ssid)); return; } // too short, for example
                m_joinPath = r.argumentAt<0>().path(); m_active = r.argumentAt<1>().path(); m_giveUp.start();
                QDBusConnection::systemBus().connect("org.freedesktop.NetworkManager", m_active, "org.freedesktop.NetworkManager.Connection.Active", "StateChanged", this, SLOT(joined(uint, uint)));
            });
        });
    });
}
void Devices::joined(uint state, uint reason) {
    if (m_joining.isEmpty() || (state != 2 && state != 4)) return; // 2: connected, 4: ended
    const QString ssid = m_joining, kind = m_joinKind, path = m_joinPath;
    QDBusConnection::systemBus().disconnect("org.freedesktop.NetworkManager", m_active, "org.freedesktop.NetworkManager.Connection.Active", "StateChanged", this, SLOT(joined(uint, uint)));
    endJoin();
    if (state == 2) { // an older entry for this network, with the old password, is no longer needed
        for (const QString &uuid : std::as_const(m_older)) run("nmcli", {"connection", "delete", "uuid", uuid}, {});
        return;
    }
    QDBusConnection::systemBus().asyncCall(QDBusMessage::createMethodCall("org.freedesktop.NetworkManager", path, "org.freedesktop.NetworkManager.Settings.Connection", "Delete")); // don't keep one that never worked
    if (reason == 9 || reason == 10) emit wrongPassword(ssid, kind); // no secrets, or login failed
    else emit failed(tr("Couldn't connect to %1").arg(ssid));
}
void Devices::leave() { for (const QVariant &s : std::as_const(m_saved)) if (s.toMap()["on"].toBool()) run("nmcli", {"connection", "down", "uuid", s.toMap()["uuid"].toString()}, [this](bool, const QByteArray &) { refreshWifi(); }); }
void Devices::forget(const QString &uuid) { run("nmcli", {"connection", "delete", "uuid", uuid}, [this](bool ok, const QByteArray &) { if (!ok) emit failed(tr("Couldn't forget that network")); refreshWifi(); }); }
void Devices::setAutomatic(const QString &uuid, bool on) { run("nmcli", {"connection", "modify", "uuid", uuid, "connection.autoconnect", on ? "yes" : "no"}, [this](bool ok, const QByteArray &) { if (!ok) emit failed(tr("Couldn't change that network")); refreshWifi(); }); }
bool Devices::setAddress(const QString &uuid, const QString &address, const QString &gateway, const QString &dns) {
    const QStringList servers = QString(dns).replace(',', ' ').split(' ', Qt::SkipEmptyParts); QString a = address.trimmed();
    const auto v4 = [](const QString &s) { return s.count('.') == 3 && QHostAddress(s).protocol() == QAbstractSocket::IPv4Protocol; };
    if (!a.isEmpty()) {
        const int bits = a.contains('/') ? a.section('/', 1).toInt() : 24; a = a.section('/', 0, 0);
        if (!v4(a) || bits < 1 || bits > 32 || (!gateway.trimmed().isEmpty() && !v4(gateway.trimmed()))) return false;
        for (const QString &s : servers) if (!v4(s)) return false;
        a += "/" + QString::number(bits);
    }
    const bool on = std::any_of(m_saved.begin(), m_saved.end(), [&](const QVariant &s) { return s.toMap()["uuid"] == uuid && s.toMap()["on"].toBool(); });
    run("nmcli", {"connection", "modify", "uuid", uuid, "ipv4.method", a.isEmpty() ? "auto" : "manual", "ipv4.addresses", a, "ipv4.gateway", a.isEmpty() ? QString() : gateway.trimmed(), "ipv4.dns", a.isEmpty() ? QString() : servers.join(' ')}, [=, this](bool ok, const QByteArray &) {
        if (!ok) emit failed(tr("Couldn't change that network"));
        else if (on) return useSaved(uuid); // so it takes effect now
        refreshWifi();
    });
    return true;
}
void Devices::setWifi(bool on) {
    m_wifi = on; m_network.clear(); emit wifiChanged();
    run("nmcli", {"radio", "wifi", on ? "on" : "off"}, [this](bool ok, const QByteArray &) { if (!ok) emit failed(tr("Couldn't switch Wi-Fi")); refreshWifi(); });
}

// ---- Bluetooth

// Answers BlueZ while a device is being paired. The user decides; the reply waits for that.
class PairAgent : public QObject, protected QDBusContext {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.bluez.Agent1")
public:
    explicit PairAgent(Devices *d) : QObject(d), m_d(d) {}
public slots:
    void Release() {}
    void Cancel() { m_d->m_asked = {}; emit m_d->question("over", {}, {}); }
    QString RequestPinCode(const QDBusObjectPath &p) { ask("code", p, {}); return {}; }
    uint RequestPasskey(const QDBusObjectPath &p) { ask("number", p, {}); return 0; }
    void RequestConfirmation(const QDBusObjectPath &p, uint code) { ask("confirm", p, digits(code)); }
    void RequestAuthorization(const QDBusObjectPath &p) { ask("confirm", p, {}); }
    void DisplayPinCode(const QDBusObjectPath &p, const QString &code) { emit m_d->question("show", m_d->nameOf(p.path()), code); }
    void DisplayPasskey(const QDBusObjectPath &p, uint code, ushort typed) { if (!typed) emit m_d->question("show", m_d->nameOf(p.path()), digits(code)); }
    void AuthorizeService(const QDBusObjectPath &p, const QString &) { // only what you paired may use the device
        for (const QVariant &v : m_d->paired()) if (v.toMap()["path"] == p.path()) return;
        sendErrorReply("org.bluez.Error.Rejected", "not paired");
    }
private:
    static QString digits(uint code) { return QString("%1").arg(code, 6, 10, QChar('0')); }
    void ask(const char *kind, const QDBusObjectPath &p, const QString &code) { setDelayedReply(true); m_d->m_asked = message(); emit m_d->question(kind, m_d->nameOf(p.path()), code); }
    Devices *m_d;
};
void Devices::answer(bool yes, const QString &code) {
    if (m_asked.type() != QDBusMessage::MethodCallMessage) return;
    const QDBusMessage q = std::exchange(m_asked, {}); const QString what = q.member();
    QDBusMessage r = q.createReply(); if (what == "RequestPinCode") r << code.trimmed(); else if (what == "RequestPasskey") r << code.trimmed().toUInt();
    QDBusConnection::systemBus().send(yes ? r : q.createErrorReply("org.bluez.Error.Rejected", "no"));
}
QString Devices::nameOf(const QString &path) const { for (const auto *l : {&m_found, &m_paired}) for (const QVariant &v : *l) if (v.toMap()["path"] == path) return v.toMap()["name"].toString(); return tr("A device"); }
void Devices::bluez(const QString &path, const char *interface, const char *method, const QVariantList &args, std::function<void(const QString &)> then, int timeout) {
    auto m = QDBusMessage::createMethodCall("org.bluez", path, interface, method); m.setArguments(args);
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(m, timeout), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, then] { w->deleteLater(); if (then) then(w->isError() ? w->error().name() : QString()); });
}
void Devices::set(const QString &path, const char *interface, const char *name, const QVariant &v, const QString &problem) {
    if (path.isEmpty()) return;
    bluez(path, "org.freedesktop.DBus.Properties", "Set", {interface, name, QVariant::fromValue(QDBusVariant(v))}, [this, problem](const QString &e) { if (!e.isEmpty() && !problem.isEmpty()) emit failed(problem); refreshBluetooth(); });
}
void Devices::readyToPair(std::function<void()> then) { // BlueZ asks its questions here from now on
    if (m_agent) return then();
    const auto path = QVariant::fromValue(QDBusObjectPath("/quietpage/agent"));
    QDBusConnection::systemBus().registerObject("/quietpage/agent", new PairAgent(this), QDBusConnection::ExportAllSlots);
    m_agent = true;
    bluez("/org/bluez", "org.bluez.AgentManager1", "RegisterAgent", {path, "KeyboardDisplay"}, [=, this](const QString &) { bluez("/org/bluez", "org.bluez.AgentManager1", "RequestDefaultAgent", {path}, [then](const QString &) { then(); }); });
}
void Devices::search(bool on) {
    if (m_adapter.isEmpty() || on == m_searching || (on && !m_bt)) return;
    m_searching = on; emit bluetoothChanged();
    bluez(m_adapter, "org.bluez.Adapter1", on ? "StartDiscovery" : "StopDiscovery", {}, [this](const QString &) { refreshBluetooth(); });
}
void Devices::pair(const QString &path) {
    if (!m_pairing.isEmpty()) return;
    m_pairing = path; const QString name = nameOf(path); emit bluetoothChanged();
    readyToPair([=, this] {
        search(false); // looking and pairing at once is unreliable
        bluez(path, "org.bluez.Device1", "Pair", {}, [=, this](const QString &e) {
            m_pairing.clear(); m_asked = {}; emit question("over", {}, {});
            if (!e.isEmpty() && !e.endsWith("AlreadyExists")) { emit failed(e.endsWith("AuthenticationCanceled") || e.endsWith("AuthenticationRejected") ? tr("Not paired") : tr("Couldn't pair %1. Is it in pairing mode and close by?").arg(name)); return refreshBluetooth(); }
            trust(path, true); connectDevice(path, true);
        }, 90000);
    });
}
void Devices::unpair(const QString &path) { bluez(m_adapter, "org.bluez.Adapter1", "RemoveDevice", {QVariant::fromValue(QDBusObjectPath(path))}, [this](const QString &e) { if (!e.isEmpty()) emit failed(tr("Couldn't forget that device")); refreshBluetooth(); }); }
void Devices::trust(const QString &path, bool on) { set(path, "org.bluez.Device1", "Trusted", on); }
void Devices::setBtName(const QString &name) { if (!name.trimmed().isEmpty()) set(m_adapter, "org.bluez.Adapter1", "Alias", name.trimmed(), tr("Couldn't change the name")); }
void Devices::setDiscoverable(bool on) { // for three minutes, then BlueZ hides the device again
    if (!on) return set(m_adapter, "org.bluez.Adapter1", "Discoverable", false);
    readyToPair([this] { set(m_adapter, "org.bluez.Adapter1", "DiscoverableTimeout", 180u); set(m_adapter, "org.bluez.Adapter1", "Pairable", true); set(m_adapter, "org.bluez.Adapter1", "Discoverable", true, tr("Couldn't make the device visible")); });
}
void Devices::refreshBluetooth() {
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(QDBusMessage::createMethodCall("org.bluez", "/", "org.freedesktop.DBus.ObjectManager", "GetManagedObjects")), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w] {
        w->deleteLater();
        const QDBusPendingReply<Objects> r = *w;
        const auto all = [this] { return std::tuple(m_adapter, m_bt, m_searching, m_discoverable, m_btName, m_paired, m_found); }; const auto before = all();
        m_adapter.clear(); m_bt = m_searching = m_discoverable = false; m_paired.clear(); m_found.clear(); QList<std::pair<int, QVariantMap>> near;
        if (!r.isError()) { const Objects objects = r.value(); for (auto o = objects.begin(); o != objects.end(); ++o) {
            if (o->contains("org.bluez.Adapter1")) { const QVariantMap a = o->value("org.bluez.Adapter1"); m_adapter = o.key().path(); m_bt = a["Powered"].toBool(); m_searching = a["Discovering"].toBool(); m_discoverable = a["Discoverable"].toBool(); m_btName = a["Alias"].toString(); }
            const QVariantMap d = o->value("org.bluez.Device1");
            const QString type = d["Icon"].toString(); const QVariantMap v{{"path", o.key().path()}, {"name", d["Alias"].toString()}, {"icon", type.startsWith("audio") ? "phones" : type.startsWith("input") ? "keys" : "bt"}, {"connected", d["Connected"].toBool()}, {"automatic", d["Trusted"].toBool()}, {"battery", o->contains("org.bluez.Battery1") ? o->value("org.bluez.Battery1")["Percentage"].toInt() : -1}};
            if (d["Paired"].toBool()) m_paired << v;
            else if (d.contains("Name") && d.contains("RSSI")) near << std::pair(-d["RSSI"].toInt(), v); // nameless ones are beacons and passing phones
        } }
        std::stable_sort(near.begin(), near.end(), [](const auto &a, const auto &b) { return a.first / 10 < b.first / 10; }); // in steps, so the list doesn't jump about
        for (const auto &n : std::as_const(near)) m_found << n.second;
        if (before != all()) emit bluetoothChanged(); // or a list being scrolled jumps back
    });
}
void Devices::setBluetooth(bool on) {
    if (m_adapter.isEmpty()) return;
    m_bt = on; emit bluetoothChanged();
    set(m_adapter, "org.bluez.Adapter1", "Powered", on, tr("Couldn't switch Bluetooth"));
}
void Devices::connectDevice(const QString &path, bool on) {
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(QDBusMessage::createMethodCall("org.bluez", path, "org.bluez.Device1", on ? "Connect" : "Disconnect"), 30000), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [this, w, on] { if (w->isError() && on) emit failed(tr("Couldn't connect. Is it switched on and close by?")); w->deleteLater(); refreshBluetooth(); refreshSound(); });
}
#include "devices.moc"
