// SPDX-License-Identifier: AGPL-3.0-or-later
#include "drawings.h"
#include <QCryptographicHash>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QGuiApplication>
#include <QScreen>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <csignal>
#include <sys/prctl.h>
#include <zlib.h>

static const QString actions = QStringLiteral("org.gtk.Actions"), appPath = QStringLiteral("/com/github/xournalpp/xournalpp");

static bool pack(const QString &file, const QByteArray &b) {
    gzFile f = gzopen(QFile::encodeName(file).constData(), "wb");
    if (!f) return false;
    const bool ok = gzwrite(f, b.constData(), unsigned(b.size())) == b.size();
    return gzclose(f) == Z_OK && ok;
}
static QByteArray unpack(const QString &file) {
    QByteArray out; char b[65536]; int n;
    if (gzFile f = gzopen(QFile::encodeName(file).constData(), "rb")) { while ((n = gzread(f, b, sizeof b)) > 0) out.append(b, n); if (n < 0) out = "damaged"; gzclose(f); } else out = "unreadable";
    return out;
}
static bool blank(const QByteArray &b) { return b.contains("<xournal") && !b.contains("<stroke") && !b.contains("<text") && !b.contains("<image") && !b.contains("<teximage") && !b.contains("type=\"pdf\""); }

Drawings::Drawings(const QString &folder, const QString &share, const QString &cache, QObject *parent) : QObject(parent), m_folder(folder), m_share(share), m_cache(cache) {
    m_app.setChildProcessModifier([] { prctl(PR_SET_PDEATHSIG, SIGTERM); });
    for (QProcess *p : {&m_app, &m_draw}) { p->setStandardOutputFile(QProcess::nullDevice()); p->setStandardErrorFile(QProcess::nullDevice()); }
    connect(&m_app, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { emit failed(tr("Xournal++ isn't installed")); ended(); } });
    connect(&m_app, &QProcess::finished, this, &Drawings::ended);
    connect(&m_draw, &QProcess::finished, this, [this] {
        const QString out = m_cache + "/drawing";
        QImage i(out + ".png"); if (i.isNull()) i.load(out + "-1.png"); // several pages give one picture each
        for (const QString &f : QDir(m_cache).entryList({"drawing*.png"})) QFile::remove(m_cache + "/" + f);
        if (i.isNull() || !i.scaled(288, 384, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(m_cache + "/" + m_thumb + ".jpg", "JPG", 88)) m_bad << m_thumb;
        m_thumb.clear(); emit changed(); thumbs();
    });
    m_seek.setInterval(250); connect(&m_seek, &QTimer::timeout, this, &Drawings::find);
    // It fits the page to its window once, so do that again when the window has its size, and after turning the device.
    m_fit.setSingleShot(true); m_fit.setInterval(800); connect(&m_fit, &QTimer::timeout, this, [this] { act("zoom-fit"); act("zoom-fit"); });
    if (qGuiApp && qGuiApp->primaryScreen()) connect(qGuiApp->primaryScreen(), &QScreen::geometryChanged, &m_fit, qOverload<>(&QTimer::start));
    m_auto.setInterval(120000); connect(&m_auto, &QTimer::timeout, this, [this] { act("save"); });
    QTimer::singleShot(3000, this, &Drawings::thumbs);
}
Drawings::~Drawings() {
    disconnect(&m_app, nullptr, this, nullptr); disconnect(&m_draw, nullptr, this, nullptr); m_draw.kill(); m_draw.waitForFinished(500);
    if (!active()) return;
    const auto was = QFileInfo(path(m_open)).lastModified();
    act("save");
    for (int i = 0; i < 20 && QFileInfo(path(m_open)).lastModified() == was; i++) m_app.waitForFinished(100);
    m_app.terminate(); m_app.waitForFinished(1500);
}

QString Drawings::key(const QString &id) const { return QCryptographicHash::hash(QString("drawing|%1|%2").arg(id).arg(QFileInfo(path(id)).lastModified().toMSecsSinceEpoch()).toUtf8(), QCryptographicHash::Sha1).toHex(); }
QVariantList Drawings::list() const {
    QVariantList out;
    for (const QString &id : QDir(m_folder).entryList({"*.xopp"}, QDir::Files, QDir::Time)) { const QString k = key(id); out << QVariantMap{{"id", id}, {"title", id.chopped(5)}, {"cover", QFile::exists(m_cache + "/" + k + ".jpg") ? k : QString()}}; }
    return out;
}
void Drawings::thumbs() { // one at a time, and never while drawing
    if (active() || m_draw.state() != QProcess::NotRunning) return;
    for (const QVariant &v : list()) {
        const QString id = v.toMap()["id"].toString(), k = key(id);
        if (!v.toMap()["cover"].toString().isEmpty() || m_bad.contains(k)) continue;
        m_thumb = k; m_draw.start("xournalpp", {"--create-img=" + m_cache + "/drawing.png", "--export-png-width=288", path(id)});
        return;
    }
}

void Drawings::create(int w, int h) {
    if (active()) return;
    QDir().mkpath(m_folder);
    int n = 1; while (QFile::exists(path(tr("Drawing %1").arg(n) + ".xopp"))) n++;
    const QString id = tr("Drawing %1").arg(n) + ".xopp";
    const QString page = QString("<?xml version=\"1.0\" standalone=\"no\"?>\n<xournal creator=\"Quietpage\" fileversion=\"4\">\n<title>Xournal++ document</title>\n<page width=\"%1\" height=\"%2\">\n<background type=\"solid\" color=\"#ffffffff\" style=\"plain\"/>\n<layer/>\n</page>\n</xournal>\n").arg(w).arg(h);
    if (!pack(path(id), page.toUtf8())) { emit failed(tr("Couldn't make a new drawing")); return; }
    open(id);
}
void Drawings::open(const QString &id) {
    if (active() || id != QFileInfo(id).fileName() || !QFile::exists(path(id))) return;
    // Its own settings folder: your own Xournal++ settings stay as they are.
    const QString config = m_cache + "/xournalpp-config"; QDir().mkpath(config + "/xournalpp");
    QFile from(m_share + "/xournalpp/settings.xml"), to(config + "/xournalpp/settings.xml");
    if (from.open(QIODevice::ReadOnly) && to.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QByteArray s = from.readAll(); const bool dark = m_paper.lightnessF() < 0.5; // drawn black on white in the file, shown in the theme's colours
        s.replace("@RECOLOUR@", dark ? "true" : "false").replace("@INK@", QByteArray::number(m_ink.rgb())).replace("@PAPER@", QByteArray::number(m_paper.rgb())).replace("@AROUND@", dark ? "4294967295" : QByteArray::number(m_paper.rgb())); // what surrounds the page is recoloured too
        to.write(s); to.close();
    }
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment(); env.insert("XDG_CONFIG_HOME", config);
    m_app.setProcessEnvironment(env);
    m_draw.kill(); m_open = id; m_tool = "pen"; m_bus.clear(); m_tries = 0; m_seen = unpack(path(id));
    m_app.start("xournalpp", {"--disable-audio", path(id)});
    m_seek.start(); m_auto.start(); emit stateChanged();
}
bool Drawings::remove(const QString &id) {
    if (id != QFileInfo(id).fileName() || !id.endsWith(".xopp") || (active() && id == m_open)) return false;
    QFile::remove(m_cache + "/" + key(id) + ".jpg");
    const bool ok = QFile::remove(path(id)); emit changed(); return ok;
}
void Drawings::find() { // it has no fixed name on the bus, so look for its process
    if (!active() || ++m_tries > 120) return m_seek.stop();
    auto bus = QDBusConnection::sessionBus();
    for (const QString &n : bus.interface()->registeredServiceNames().value()) {
        if (!n.startsWith(':') || bus.interface()->servicePid(n).value() != uint(m_app.processId())) continue;
        auto m = QDBusMessage::createMethodCall(n, appPath + "/window/1", actions, "Describe"); m << "save";
        if (bus.call(m, QDBus::Block, 500).type() != QDBusMessage::ReplyMessage) continue;
        m_bus = n; m_seek.stop();
        use("pen"); act("tool-color", QVariant::fromValue(uint(0))); act("tool-pen-size", QVariant::fromValue(qulonglong(2))); act("zoom-fit"); m_fit.start();
        emit stateChanged(); return;
    }
}
void Drawings::act(const QString &action, const QVariant &value) {
    if (m_bus.isEmpty()) return;
    auto m = QDBusMessage::createMethodCall(m_bus, appPath + (action == "quit" ? "" : "/window/1"), actions, "Activate");
    m << action << (value.isValid() ? QVariantList{value} : QVariantList()) << QVariantMap();
    QDBusConnection::sessionBus().asyncCall(m);
}
void Drawings::use(const QString &tool) {
    const int n = tool == "pen" ? 1 : tool == "eraser" ? 2 : 3;
    act("select-tool", QVariant::fromValue(qulonglong(n))); m_tool = tool; emit stateChanged();
}
void Drawings::undo() { act("undo"); }
void Drawings::clear() { act("select-all"); act("delete"); use(m_tool); }
void Drawings::save(std::function<void()> then) {
    const auto was = QFileInfo(path(m_open)).lastModified(); act("save");
    auto *t = new QTimer(this); t->setInterval(100); auto n = std::make_shared<int>(0);
    connect(t, &QTimer::timeout, this, [=, this] {
        if (++*n < 30 && active() && QFileInfo(path(m_open)).lastModified() == was) return;
        t->stop(); t->deleteLater(); QTimer::singleShot(200, this, then);
    });
    t->start();
}
void Drawings::done() {
    if (!active()) { emit closed(); return; }
    if (m_bus.isEmpty()) { m_app.terminate(); return; } // still starting: nothing drawn yet
    save([this] { quit(); });
}
void Drawings::quit() {
    act("quit"); // if saving failed it asks what to do itself, so it is never killed here
    QTimer::singleShot(5000, this, [this, pid = m_app.processId()] { if (active() && m_app.processId() == pid) emit failed(tr("Xournal++ has a question. Answer it to go back.")); });
}
void Drawings::look() {
    save([this] { if (!active()) return; const QByteArray now = unpack(path(m_open)); emit idle(now == m_seen); m_seen = now; });
}
void Drawings::ended() {
    m_seek.stop(); m_auto.stop(); m_bus.clear();
    if (!m_open.isEmpty() && blank(unpack(path(m_open)))) QFile::remove(path(m_open)); // empty drawings aren't kept
    m_open.clear(); emit stateChanged(); emit changed(); emit closed(); thumbs();
}
