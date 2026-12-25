// SPDX-License-Identifier: AGPL-3.0-or-later
#include "library.h"
#include "engine.h"
#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QEventLoop>
#include <QImageReader>
#include <QJsonDocument>
#include <QProcess>
#include <QSaveFile>
#include <QSet>
#include <QStorageInfo>
#include <QUrl>
#include <QXmlStreamReader>

static const QStringList bookKinds{"*.epub", "*.pdf", "*.cbz", "*.fb2", "*.mobi"}, audioKinds{"*.m4b", "*.m4a", "*.mp3", "*.opus", "*.ogg", "*.flac"}, kinds = bookKinds + audioKinds;
bool Library::reads(const QString &file, bool audio) { return QDir::match(audio ? audioKinds : bookKinds, QFileInfo(file).fileName().toLower()); }
QString safeName(QString s);
static const QSize coverBox(288, 384); // twice the on-screen size, for the 2x display

// ---- titles and covers

static QByteArray entry(fz_context *c, fz_archive *z, const QString &name) {
    const QByteArray n = name.toUtf8();
    fz_buffer *b = nullptr; unsigned char *d = nullptr; size_t len = 0;
    fz_var(b);
    fz_try(c) { b = fz_try_read_archive_entry(c, z, n.constData()); if (b) len = fz_buffer_storage(c, b, &d); }
    fz_catch(c) { fz_ignore_error(c); len = 0; }
    const QByteArray out(reinterpret_cast<const char *>(d), qsizetype(len));
    fz_drop_buffer(c, b);
    return out;
}
static QImage shrink(const QByteArray &bytes) {
    QBuffer b; b.setData(bytes); b.open(QIODevice::ReadOnly);
    QImageReader r(&b);
    const QSize s = r.size();
    if (s.isValid()) r.setScaledSize(s.scaled(coverBox, Qt::KeepAspectRatio).expandedTo({1, 1}));
    return r.read();
}
static void readEpub(fz_context *c, fz_archive *z, Info &info) {
    QString opf;
    for (QXmlStreamReader x(entry(c, z, "META-INF/container.xml")); !x.atEnd() && opf.isEmpty();)
        if (x.readNext() == QXmlStreamReader::StartElement && x.name() == u"rootfile") opf = x.attributes().value("full-path").toString();
    if (opf.isEmpty()) return;
    QString coverId, coverHref, byName; QHash<QString, QString> images;
    for (QXmlStreamReader x(entry(c, z, opf)); !x.atEnd();) {
        if (x.readNext() != QXmlStreamReader::StartElement) continue;
        const auto a = x.attributes(); const auto n = x.name();
        const auto text = [&] { return x.readElementText(QXmlStreamReader::IncludeChildElements).simplified(); };
        if (n == u"title") { const QString t = text(); if (info.title.isEmpty()) info.title = t; }
        else if (n == u"creator") { const QString t = text(); if (!t.isEmpty()) info.author += (info.author.isEmpty() ? "" : ", ") + t; }
        else if (n == u"language" && info.language.isEmpty()) info.language = text();
        else if (n == u"date" && info.date.isEmpty()) info.date = text().left(10);
        else if (n == u"meta" && a.value("name") == u"cover") coverId = a.value("content").toString();
        else if (n == u"item" && a.value("media-type").startsWith(u"image/")) {
            const QString href = a.value("href").toString(), id = a.value("id").toString();
            images[id] = href;
            if (a.value("properties").contains(u"cover-image")) coverHref = href;
            if (byName.isEmpty() && (id + href).contains("cover", Qt::CaseInsensitive)) byName = href;
        }
    }
    if (coverHref.isEmpty()) coverHref = images.value(coverId, byName);
    if (coverHref.isEmpty()) return;
    const QString dir = opf.contains('/') ? opf.section('/', 0, -2) + "/" : QString();
    info.cover = shrink(entry(c, z, QDir::cleanPath(dir + QUrl::fromPercentEncoding(coverHref.toUtf8()))));
}
static QString meta(fz_context *c, fz_document *d, const char *key) {
    char b[512] = "";
    fz_try(c) fz_lookup_metadata(c, d, key, b, sizeof b);
    fz_catch(c) fz_ignore_error(c);
    return QString::fromUtf8(b).simplified();
}
static QByteArray output(const QString &program, const QStringList &args) {
    QEventLoop needed; // gives this plain thread what QProcess relies on
    QProcess p; p.setStandardErrorFile(QProcess::nullDevice()); p.setStandardInputFile(QProcess::nullDevice()); p.start(program, args);
    if (!p.waitForFinished(20000)) { p.kill(); p.waitForFinished(1000); return {}; }
    return p.readAllStandardOutput();
}
double audioLength(const QString &path) { return output("ffprobe", {"-v", "quiet", "-show_entries", "format=duration", "-of", "default=nk=1:nw=1", "file:" + path}).trimmed().toDouble(); }
static void readAudio(const QString &path, Info &info) {
    const QJsonObject o = QJsonDocument::fromJson(output("ffprobe", {"-v", "quiet", "-print_format", "json", "-show_format", "-show_chapters", "file:" + path})).object(), f = o["format"].toObject();
    QHash<QString, QString> t; const auto tags = f["tags"].toObject();
    for (auto i = tags.begin(); i != tags.end(); ++i) t[i.key().toLower()] = i.value().toString().simplified();
    info.title = t["title"]; info.author = t.value("artist", t["album_artist"]); info.date = t["date"].left(10); info.duration = f["duration"].toString().toDouble();
    for (const auto &v : o["chapters"].toArray()) info.chapters << QJsonObject{{"title", v.toObject()["tags"].toObject()["title"]}, {"start", v.toObject()["start_time"].toString().toDouble()}};
    info.files << QJsonObject{{"file", ""}, {"length", info.duration}};
    info.cover = shrink(output("ffmpeg", {"-v", "quiet", "-i", "file:" + path, "-an", "-frames:v", "1", "-f", "image2pipe", "-c:v", "mjpeg", "-"}));
}
static void readAudiobook(const QString &dir, Info &info) { // one we downloaded
    const QJsonObject o = readJson(dir + "/" + audiobookNote);
    info.title = o["title"].toString(); info.author = o["author"].toString(); info.date = o["date"].toString(); info.chapters = o["chapters"].toArray();
    for (const auto &v : o["files"].toArray()) { // names only: a note must not point outside its folder
        QJsonObject f = v.toObject(); f["file"] = QFileInfo(f["file"].toString()).fileName(); info.files << f; info.duration += f["length"].toDouble();
    }
    QFile c(dir + "/cover.jpg"); if (c.open(QIODevice::ReadOnly)) info.cover = shrink(c.readAll());
}
Info readInfo(const QString &path) {
    Info info;
    if (QFileInfo(path).isDir()) readAudiobook(path, info);
    else if (Library::reads(path, true)) readAudio(path, info);
    if (!info.files.isEmpty()) { if (info.title.isEmpty()) info.title = QFileInfo(path).completeBaseName(); return info; }
    const QByteArray p = QFile::encodeName(path);
    if (fz_context *c = fz_new_context(nullptr, nullptr, 4 << 20)) {
        fz_set_warning_callback(c, [](void *, const char *) {}, nullptr);
        fz_set_error_callback(c, [](void *, const char *) {}, nullptr);
        if (path.endsWith(".epub", Qt::CaseInsensitive)) {
            fz_archive *z = nullptr; fz_var(z);
            fz_try(c) z = fz_open_zip_archive(c, p.constData());
            fz_catch(c) fz_ignore_error(c);
            if (z) readEpub(c, z, info);
            fz_drop_archive(c, z);
        } else {
            fz_document *d = nullptr; fz_var(d);
            fz_try(c) { fz_register_document_handlers(c); d = fz_open_document(c, p.constData()); }
            fz_catch(c) fz_ignore_error(c);
            if (d) { info.title = meta(c, d, FZ_META_INFO_TITLE); info.author = meta(c, d, FZ_META_INFO_AUTHOR); }
            fz_drop_document(c, d);
            info.cover = Engine::thumbnail(path, coverBox);
        }
        fz_drop_context(c);
    }
    if (info.title.isEmpty()) info.title = QFileInfo(path).completeBaseName().replace('_', ' ');
    return info;
}

// ---- the library

QJsonObject readJson(const QString &path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QJsonDocument d = QJsonDocument::fromJson(f.readAll());
    if (!d.isObject()) { f.close(); QFile::remove(path + ".damaged"); QFile::rename(path, path + ".damaged"); }
    return d.object();
}
bool writeJson(const QString &path, const QJsonObject &o, bool secret) {
    QSaveFile f(path);
    return f.open(QIODevice::WriteOnly) && (!secret || f.setPermissions(QFile::ReadOwner | QFile::WriteOwner)) && f.write(QJsonDocument(o).toJson(QJsonDocument::Compact)) >= 0 && f.commit();
}

Library::Library(const QString &books, const QString &data, const QString &cache, QObject *parent)
    : QObject(parent), m_books(QDir(books).absolutePath()), m_file(data + "/library.json"), m_cache(cache), m_data(data) {
    for (const QString &d : {m_books, data, cache}) QDir().mkpath(d);
    m_state = readJson(m_file); m_dress = readJson(m_data + "/shelves.json");
    m_later.setSingleShot(true); m_later.setInterval(1500);
    connect(&m_later, &QTimer::timeout, this, &Library::save);
    m_settle.setSingleShot(true); m_settle.setInterval(1200); // a book being copied in changes the folder many times
    connect(&m_settle, &QTimer::timeout, this, &Library::rescan);
    connect(&m_watch, &QFileSystemWatcher::directoryChanged, &m_settle, qOverload<>(&QTimer::start));
    rescan();
}
Library::~Library() { m_quit = true; if (m_scan.joinable()) m_scan.join(); save(); }

void Library::rescan() {
    if (m_busy) { m_again = true; return; }
    if (m_scan.joinable()) m_scan.join();
    m_busy = true; emit changed();
    m_scan = std::thread([this] {
        const QString index = m_cache + "/index.json";
        const QJsonObject old = readJson(index); QJsonObject now;
        QVariantList list; QStringList folders{m_books};
        for (QDirIterator d(m_books, QDir::Dirs | QDir::NoDotAndDotDot, QDirIterator::Subdirectories); d.hasNext();) folders << d.next();
        QFileInfoList all; QSet<QString> whole; // folders that are one audiobook
        for (const QString &d : std::as_const(folders)) if (QFile::exists(d + "/" + audiobookNote)) { whole << d; all << QFileInfo(d); }
        for (QDirIterator it(m_books, kinds, QDir::Files | QDir::Readable, QDirIterator::Subdirectories); it.hasNext();) { const QFileInfo f(it.next()); if (!whole.contains(f.absolutePath())) all << f; }
        for (const QFileInfo &f : std::as_const(all)) {
            if (m_quit) break;
            const QString id = f.absoluteFilePath().mid(m_books.size() + 1);
            const QString key = QCryptographicHash::hash(QString("%1|%2|%3").arg(id).arg(f.size()).arg(f.lastModified().toMSecsSinceEpoch()).toUtf8(), QCryptographicHash::Sha1).toHex();
            QJsonObject o = old[key].toObject();
            if (o.isEmpty()) {
                const Info i = readInfo(f.absoluteFilePath());
                const bool cover = !i.cover.isNull() && i.cover.save(m_cache + "/" + key + ".jpg", "JPG", 88);
                o = {{"title", i.title}, {"author", i.author}, {"language", i.language}, {"date", i.date}, {"cover", cover}, {"duration", i.duration}, {"files", i.files}, {"chapters", i.chapters}};
            }
            now[key] = o;
            QVariantMap b = o.toVariantMap();
            b["id"] = id; b["file"] = f.fileName(); b["shelf"] = id.contains('/') ? id.section('/', 0, 0) : QString();
            b["audio"] = !o["files"].toArray().isEmpty(); b["format"] = f.isDir() ? tr("Audio") : f.suffix().toUpper(); b["size"] = f.size();
            if (f.isDir()) { qint64 n = 0; for (const auto &x : QDir(f.absoluteFilePath()).entryInfoList(QDir::Files)) n += x.size(); b["size"] = n; } b["added"] = f.lastModified().toMSecsSinceEpoch();
            b["cover"] = o["cover"].toBool() ? key : QString();
            list << b;
        }
        if (!m_quit && now != old) {
            for (auto o = old.begin(); o != old.end(); ++o) if (!now.contains(o.key())) QFile::remove(m_cache + "/" + o.key() + ".jpg");
            writeJson(index, now);
        }
        QStringList shelves; for (const QString &d : std::as_const(folders)) if (d != m_books && QFileInfo(d).path() == m_books && !whole.contains(d)) shelves << QFileInfo(d).fileName();
        if (!m_quit) QMetaObject::invokeMethod(this, [this, list, folders, shelves] { m_shelves = shelves; found(list, folders); });
    });
}
void Library::found(const QVariantList &list, const QStringList &folders) {
    m_all.clear();
    for (const QVariant &v : list) { const auto b = v.toMap(); m_all[b["id"].toString()] = b; }
    if (!m_watch.directories().isEmpty()) m_watch.removePaths(m_watch.directories());
    m_watch.addPaths(folders);
    m_busy = false;
    emit changed();
    if (std::exchange(m_again, false)) rescan();
}

QVariantMap Library::book(const QString &id) const {
    QVariantMap b = m_all.value(id);
    if (b.isEmpty()) return b;
    const QJsonObject s = m_state[id].toObject();
    b["opened"] = s["opened"].toDouble(); b["progress"] = s["progress"].toDouble();
    b["tag"] = s.contains("opened") ? tr("%1%").arg(int(s["progress"].toDouble() * 100)) : tr("New");
    return b;
}
QVariantList Library::books() const {
    QList<QVariantMap> l;
    for (auto it = m_all.begin(); it != m_all.end(); ++it) l << book(it.key());
    std::sort(l.begin(), l.end(), [](const QVariantMap &a, const QVariantMap &b) {
        const auto k = [](const QVariantMap &m) { return std::tuple(-m["opened"].toDouble(), -m["added"].toDouble(), m["title"].toString()); };
        return k(a) < k(b);
    });
    QVariantList out;
    for (const auto &b : l) out << b;
    return out;
}
QVariantList Library::shelves() const {
    QMap<QString, int> n; int loose = 0;
    for (const QString &s : m_shelves) n[s] = 0;
    for (const auto &b : m_all) { const QString s = b["shelf"].toString(); if (s.isEmpty()) loose++; else n[s]++; }
    QVariantList out;
    for (auto it = n.begin(); it != n.end(); ++it) {
        const QJsonObject d = m_dress[it.key()].toObject(); const QVariantMap b = m_all.value(d["book"].toString()); QString cover;
        if (d.contains("picture")) cover = "shelf-" + d["picture"].toString(); else if (b["shelf"] == it.key()) cover = b["cover"].toString();
        out << QVariantMap{{"name", it.key()}, {"shelf", it.key()}, {"count", it.value()}, {"cover", cover}, {"coverBook", d["book"].toString()}};
    }
    if (loose) out << QVariantMap{{"name", tr("Not on a shelf")}, {"shelf", ""}, {"count", loose}};
    return out;
}
void Library::dress(const QString &shelf, const QJsonObject &with) {
    if (m_dress[shelf].toObject() == with) return;
    const QString old = m_dress[shelf].toObject()["picture"].toString();
    if (with.isEmpty()) m_dress.remove(shelf); else m_dress[shelf] = with;
    bool used = old.isEmpty(); for (const auto &d : std::as_const(m_dress)) used |= d.toObject()["picture"].toString() == old;
    if (!used) QFile::remove(m_data + "/shelves/" + old + ".jpg");
    writeJson(m_data + "/shelves.json", m_dress); emit changed();
}
void Library::setShelfCover(const QString &shelf, const QString &id) { if (m_shelves.contains(shelf)) dress(shelf, id.isEmpty() ? QJsonObject() : QJsonObject{{"book", id}}); }
QString Library::setShelfPicture(const QString &shelf, const QString &file) {
    QString p = file.trimmed(); if (p.startsWith("~/")) p = QDir::homePath() + p.mid(1);
    QFile f(p);
    if (!m_shelves.contains(shelf) || !QFileInfo(p).isFile() || !f.open(QIODevice::ReadOnly)) return tr("There is no file there.");
    if (f.size() > 50 << 20) return tr("That picture is too big.");
    const QImage i = shrink(f.readAll()); if (i.isNull()) return tr("That isn't a picture Quietpage can show.");
    QBuffer b; b.open(QIODevice::WriteOnly); i.convertToFormat(QImage::Format_RGB32).save(&b, "JPG", 88);
    const QString key = QCryptographicHash::hash(b.data(), QCryptographicHash::Sha1).toHex(); QDir().mkpath(m_data + "/shelves");
    QSaveFile out(m_data + "/shelves/" + key + ".jpg"); if (!out.open(QIODevice::WriteOnly) || out.write(b.data()) != b.data().size() || !out.commit()) return tr("Couldn't keep a copy of it.");
    dress(shelf, {{"picture", key}}); return {};
}
QVariantList Library::pictures() const {
    QVariantList l;
    for (const char *in : {"Pictures", "Downloads"}) for (const QFileInfo &f : QDir(QDir::homePath() + "/" + in).entryInfoList({"*.jpg", "*.jpeg", "*.png", "*.webp"}, QDir::Files, QDir::Time)) if (l.size() < 200) l << QVariantMap{{"name", f.fileName()}, {"note", in}, {"path", f.filePath()}};
    return l;
}
bool Library::remove(const QString &id) {
    if (!m_all.contains(id)) return false; // only files the scan found inside the books folder
    if (QDir dir(path(id)); QFileInfo(dir.path()).isDir()) { // an audiobook: only the files we put there
        for (const QVariant &f : m_all[id]["files"].toList()) dir.remove(f.toMap()["file"].toString());
        dir.remove("cover.jpg");
        if (!dir.remove(audiobookNote)) return false;
        QDir().rmdir(dir.path()); // stays if you put something else in it
    } else if (!QFile::remove(path(id))) return false;
    m_all.remove(id);
    emit changed();
    return true;
}
void Library::renamed(const QString &id, const QString &to) { // everything known about it follows
    if (m_state.contains(id)) { m_state[to] = m_state.take(id); m_dirty = true; if (!m_later.isActive()) m_later.start(); }
    for (const QString &s : m_dress.keys()) if (m_dress[s].toObject()["book"] == id) dress(s, {{"book", to}});
    QVariantMap b = m_all.take(id); b["id"] = to; b["file"] = QFileInfo(to).fileName(); b["shelf"] = to.contains('/') ? to.section('/', 0, 0) : QString(); m_all[to] = b;
    emit moved(id, to);
}
bool Library::moveTo(const QString &id, const QString &shelf) {
    if (!m_all.contains(id) || (!shelf.isEmpty() && !m_shelves.contains(shelf))) return false;
    if (m_all[id]["shelf"] == shelf) return true;
    const QFileInfo f(path(id)); const QString in = shelf.isEmpty() ? QString() : shelf + "/", end = f.isDir() || f.suffix().isEmpty() ? QString() : "." + f.suffix(), base = f.fileName().chopped(end.size());
    QString to = in + base + end;
    for (int i = 2; QFileInfo::exists(path(to)); i++) to = QString("%1%2 (%3)%4").arg(in, base).arg(i).arg(end);
    emit moving(id);
    if (!QFile::rename(f.filePath(), path(to))) return false;
    for (QString d = f.path(); QFileInfo(d).path().startsWith(m_books + "/") && QDir().rmdir(d);) d = QFileInfo(d).path(); // an author's folder that is empty now; never the shelf
    renamed(id, to); emit changed(); rescan();
    return true;
}
bool Library::addShelf(const QString &name) {
    const QString n = safeName(name);
    if (name.trimmed().isEmpty() || QFileInfo::exists(path(n)) || !QDir().mkdir(path(n))) return false;
    m_shelves << n; emit changed(); rescan(); return true;
}
bool Library::renameShelf(const QString &shelf, const QString &name) {
    const QString n = safeName(name);
    if (!m_shelves.contains(shelf) || name.trimmed().isEmpty() || QFileInfo::exists(path(n))) return false;
    QStringList ids; for (auto it = m_all.begin(); it != m_all.end(); ++it) if (it.value()["shelf"] == shelf) ids << it.key();
    for (const QString &id : ids) emit moving(id);
    if (!QDir().rename(path(shelf), path(n))) return false;
    for (const QString &id : ids) renamed(id, n + id.mid(shelf.size()));
    m_shelves.replace(m_shelves.indexOf(shelf), n); if (const auto d = m_dress[shelf].toObject(); !d.isEmpty()) { dress(n, d); dress(shelf, {}); } emit changed(); rescan(); return true;
}
bool Library::removeShelf(const QString &shelf) {
    if (!m_shelves.contains(shelf)) return false;
    QStringList ids; for (auto it = m_all.begin(); it != m_all.end(); ++it) if (it.value()["shelf"] == shelf) ids << it.key();
    for (const QString &id : ids) if (!moveTo(id, {})) return false;
    QStringList inside; for (QDirIterator d(path(shelf), QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories); d.hasNext();) inside.prepend(d.next());
    std::sort(inside.begin(), inside.end(), [](const QString &a, const QString &b) { return a.size() > b.size(); });
    for (const QString &d : inside) QDir().rmdir(d); // only empty ones go
    if (!QDir().rmdir(path(shelf))) { rescan(); return false; }
    m_shelves.removeAll(shelf); dress(shelf, {}); emit changed(); rescan(); return true;
}
QVariantMap Library::storage() const {
    const QStorageInfo s(m_books);
    return {{"free", double(s.bytesAvailable())}, {"total", double(s.bytesTotal())}};
}

// ---- your place in each book

void Library::edit(const QString &id, const std::function<void(QJsonObject &)> &f) {
    QJsonObject o = m_state[id].toObject();
    f(o);
    m_state[id] = o; m_dirty = true;
    if (!m_later.isActive()) m_later.start();
}
void Library::save() {
    if (!m_dirty) return;
    if (writeJson(m_file, m_state)) m_dirty = false;
    else qWarning("could not save your place to %s", qPrintable(m_file));
}
Library::Heard Library::heard(const QString &id) const { const QJsonObject s = m_state[id].toObject(); return {s["position"].toDouble(), qint64(s["at"].toDouble())}; }
void Library::setHeard(const QString &id, double position, qint64 at, double progress) {
    edit(id, [&](QJsonObject &o) { o["position"] = position; o["at"] = double(at); o["progress"] = progress; });
}
Place Library::place(const QString &id) const {
    const QJsonObject s = m_state[id].toObject();
    return {s["chapter"].toInt(), s["anchor"].toDouble()};
}
void Library::setPlace(const QString &id, Place p, double progress, bool read) {
    edit(id, [&](QJsonObject &o) { if (read) o["at"] = double(QDateTime::currentMSecsSinceEpoch()); o["chapter"] = p.chapter; o["anchor"] = p.anchor; o["progress"] = progress; });
}
void Library::touch(const QString &id) {
    edit(id, [](QJsonObject &o) { o["opened"] = double(QDateTime::currentMSecsSinceEpoch()); });
    emit changed();
}
static QString countKey(const QVariantMap &b, const QString &layout) { return b["size"].toString() + "/" + layout; }
std::vector<int> Library::counts(const QString &id, const QString &layout) const {
    std::vector<int> n;
    for (const auto &v : m_state[id].toObject()["counts"].toObject()[countKey(m_all.value(id), layout)].toArray()) n.push_back(v.toInt());
    return n;
}
void Library::setCounts(const QString &id, const QString &layout, const std::vector<int> &n) {
    edit(id, [&](QJsonObject &o) {
        QJsonObject c = o["counts"].toObject();
        if (c.size() >= 8) c = {}; // old sizes and fonts
        QJsonArray a; for (int i : n) a << i;
        c[countKey(m_all.value(id), layout)] = a; o["counts"] = c;
    });
}

QImage Covers::requestImage(const QString &id, QSize *size, const QSize &) {
    const QString key = id.section('/', 0, 0);
    static const QRegularExpression hex("^[0-9a-f]{40}$");
    QImage i;
    if (hex.match(key).hasMatch()) i.load(m_cache + "/" + key + ".jpg");
    else if (key.startsWith("shelf-") && hex.match(key.mid(6)).hasMatch()) i.load(m_data + "/shelves/" + key.mid(6) + ".jpg");
    if (id.endsWith("/grey")) i = i.convertToFormat(QImage::Format_Grayscale8);
    if (size) *size = i.size();
    return i;
}
