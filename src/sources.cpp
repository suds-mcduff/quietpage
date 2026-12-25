// SPDX-License-Identifier: AGPL-3.0-or-later
#include "sources.h"
#include "library.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QStorageInfo>
#include <QThread>
#include <QUrl>
#include <QUuid>

static QString esc(const QString &s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); }
static qint64 now() { return QDateTime::currentMSecsSinceEpoch(); }
static const double tick = 1e7; // Jellyfin counts in 100 ns

QString safeName(QString s) { // a server's titles and file names must stay inside their folder
    static const QRegularExpression bad("[\\x00-\\x1f/\\\\:*?\"<>|]+"), edge("^[. ]+|[. ]+$");
    s = s.replace(bad, " ").simplified().left(90).remove(edge);
    return s.isEmpty() ? QStringLiteral("Untitled") : s;
}

Sources::Sources(Library *lib, const QString &data, const QString &cache, QObject *parent)
    : QObject(parent), m_lib(lib), m_file(data + "/sources.json"), m_cache(cache), m_share(data) {
    m_state = readJson(m_file);
    if (!m_state.contains("device")) m_state["device"] = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_net.setTransferTimeout(20000);
    QDir(m_lib->folder() + "/.incoming").removeRecursively(); // a download that was cut off
    m_flush.setInterval(60000);
    connect(&m_flush, &QTimer::timeout, this, &Sources::flush);
    if (!m_state["pending"].toObject().isEmpty()) { m_flush.start(); QTimer::singleShot(3000, this, &Sources::flush); }
}
Sources::~Sources() { if (m_copy) { m_copy->disconnect(); m_copy->kill(); m_copy->waitForFinished(1000); } if (m_get) { m_get->disconnect(this); m_get->abort(); } QDir(m_lib->folder() + "/.incoming").removeRecursively(); }

// ---- what is remembered. The file holds sign-in keys, so only you can read it. Passwords are never kept,
// except for network shares: those have no keys, so the password itself is what signs in.

void Sources::save() { if (!writeJson(m_file, m_state, true)) qWarning("could not save %s", qPrintable(m_file)); }
QJsonObject Sources::source(const QString &id) const {
    for (const auto &v : m_state["sources"].toArray()) if (v.toObject()["id"].toString() == id) return v.toObject();
    return {};
}
void Sources::keep(const QJsonObject &s) {
    QJsonArray a = m_state["sources"].toArray(); bool had = false;
    for (qsizetype i = 0; i < a.size(); i++) if (a[i].toObject()["id"] == s["id"]) { a[i] = s; had = true; }
    if (!had) a << s;
    m_state["sources"] = a; save();
}
QVariantList Sources::list() const {
    QVariantList out;
    for (const auto &v : m_state["sources"].toArray()) {
        const auto s = v.toObject(); const QString id = s["id"].toString();
        out << QVariantMap{{"id", id}, {"type", s["type"].toString()}, {"name", s["name"].toString()}, {"addr", s["addr"].toString()}, {"state", m_states.value(id)}};
    }
    return out;
}
void Sources::setState(const QString &src, const QString &state) {
    if (m_states.value(src) == state) return;
    m_states[src] = state; emit listChanged();
}

// ---- talking to a server

QNetworkRequest Sources::request(const QJsonObject &s, const QString &path) const {
    QNetworkRequest r(QUrl(s["addr"].toString() + path));
    // Never carry a sign-in key to another host.
    r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::SameOriginRedirectPolicy);
    const QString key = s["token"].toString();
    if (s["type"] == "jellyfin") r.setRawHeader("Authorization", (QString("MediaBrowser Client=\"Quietpage\", Device=\"Quietpage\", DeviceId=\"%1-%2\", Version=\"1\"").arg(m_state["device"].toString(), s["id"].toString()) + (key.isEmpty() ? QString() : ", Token=\"" + key + "\"")).toUtf8());
    else if (!key.isEmpty()) r.setRawHeader("Authorization", "Bearer " + key.toUtf8());
    return r;
}
void Sources::send(QNetworkRequest r, const QByteArray &method, const QJsonObject &body, Done done) {
    const bool sends = method != "GET";
    if (sends) r.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply *p = m_net.sendCustomRequest(r, method, sends ? QJsonDocument(body).toJson(QJsonDocument::Compact) : QByteArray());
    connect(p, &QNetworkReply::finished, this, [p, done] {
        p->deleteLater();
        const int status = p->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        const QJsonDocument d = QJsonDocument::fromJson(p->readAll());
        QJsonObject o = d.isArray() ? QJsonObject{{"list", d.array()}} : d.object();
        if (!status) o["error"] = p->errorString();
        else if (p->error() != QNetworkReply::NoError && status < 400) o["error"] = p->errorString();
        o["from"] = p->url().toString();
        done(o.contains("error") && status < 400 ? 0 : status, o);
    });
}
void Sources::call(const QString &src, const QByteArray &method, const QString &path, const QJsonObject &body, Done done, bool again) {
    const QJsonObject s = source(src);
    if (s.isEmpty()) return done(401, {});
    const QString key = s["token"].toString();
    send(request(s, path), method, body, [=, this](int status, const QJsonObject &o) {
        if (status == 401 && again && s["type"] == "audiobookshelf") {
            if (source(src)["token"].toString() != key) return call(src, method, path, body, done, false); // renewed meanwhile
            return refresh(src, [=, this](bool ok) { if (ok) call(src, method, path, body, done, false); else done(m_states.value(src) == "signin" ? 401 : 0, {}); });
        }
        setState(src, status == 401 ? "signin" : status ? "ok" : "offline");
        done(status, o);
    });
}
void Sources::refresh(const QString &src, std::function<void(bool)> then) { // Audiobookshelf keys last an hour
    m_refreshing[src] << then;
    if (m_refreshing[src].size() > 1) return;
    QJsonObject s = source(src);
    QNetworkRequest r = request(s, "/auth/refresh");
    r.setRawHeader("Authorization", QByteArray()); r.setRawHeader("x-refresh-token", s["refresh"].toString().toUtf8());
    send(r, "POST", {}, [=, this](int status, const QJsonObject &o) {
        const QJsonObject u = o["user"].toObject(); QJsonObject t = source(src);
        const bool ok = status == 200 && !u["accessToken"].toString().isEmpty() && !t.isEmpty();
        if (ok) { t["token"] = u["accessToken"]; if (!u["refreshToken"].toString().isEmpty()) t["refresh"] = u["refreshToken"]; keep(t); }
        else setState(src, status == 401 || status == 403 ? "signin" : "offline");
        for (const auto &f : m_refreshing.take(src)) f(ok);
    });
}

// ---- signing in

void Sources::fail(const QString &why) { m_busy = false; m_code.clear(); m_problem = why; emit signInChanged(); }
void Sources::cancelSignIn() { m_try++; fail({}); }
void Sources::signIn(const QString &type, const QString &address, const QString &user, const QString &password) {
    const int turn = ++m_try;
    QString a = address.trimmed();
    if (!a.contains("://")) a.prepend("https://");
    QUrl url(a, QUrl::StrictMode);
    if (!url.isValid() || url.host().isEmpty() || (url.scheme() != "https" && url.scheme() != "http")) return fail(tr("That address doesn't look right."));
    url.setUserInfo({}); url.setQuery(QString()); url.setFragment({});
    a = url.toString();
    while (a.endsWith('/')) a.chop(1);
    m_busy = true; m_code.clear(); m_problem.clear(); emit signInChanged();
    const QString hello = type == "jellyfin" ? "/System/Info/Public" : "/status";
    QNetworkRequest probe{QUrl(a + hello)};
    send(probe, "GET", {}, [=, this](int status, const QJsonObject &o) {
        if (turn != m_try) return;
        const bool right = type == "jellyfin" ? o.contains("ProductName") || o.contains("StartupWizardCompleted") : o["app"].toString() == "audiobookshelf";
        if (!status) return fail(tr("Can't reach that address: %1").arg(o["error"].toString()));
        if (!right) return fail(type == "jellyfin" ? tr("There's no Jellyfin at that address.") : tr("There's no Audiobookshelf at that address."));
        // The server may have sent us on, from http to https for example.
        QString base = o["from"].toString().section('?', 0, 0);
        base = base.endsWith(hello) ? base.chopped(hello.size()) : a;
        QJsonObject s{{"id", QUuid::createUuid().toString(QUuid::Id128).left(8)}, {"type", type}, {"addr", base}, {"name", type == "jellyfin" ? "Jellyfin" : "Audiobookshelf"}};
        for (const auto &v : m_state["sources"].toArray()) { // signing in again keeps the source, and so its links
            const auto had = v.toObject();
            if (had["addr"] == s["addr"] && had["type"] == s["type"] && (type == "jellyfin" && user.isEmpty() ? m_states.value(had["id"].toString()) == "signin" : had["user"].toString() == user.trimmed())) { s["id"] = had["id"]; s["name"] = had["name"]; }
        }
        if (type == "jellyfin" && !user.isEmpty()) {
            send(request(s, "/Users/AuthenticateByName"), "POST", {{"Username", user.trimmed()}, {"Pw", password}}, [=, this](int st, const QJsonObject &l) {
                if (turn != m_try) return;
                if (st == 401) return fail(tr("The username or password is wrong."));
                QJsonObject t = s; t["token"] = l["AccessToken"]; t["user"] = l["User"].toObject()["Name"];
                if (st != 200 || t["token"].toString().isEmpty()) return fail(st == 403 ? tr("Jellyfin has blocked this user. An administrator can unblock it.") : tr("Signing in didn't work. Try again."));
                finishSignIn(t);
            });
            return;
        }
        if (type == "jellyfin") {
            send(request(s, "/QuickConnect/Initiate"), "POST", {}, [=, this](int st, const QJsonObject &q) {
                if (turn != m_try) return;
                if (st != 200 || q["Code"].toString().isEmpty()) return fail(st == 401 ? tr("Quick Connect is turned off on that server. An administrator can turn it on in the Jellyfin dashboard.") : tr("Jellyfin didn't give a code. Try again."));
                m_code = q["Code"].toString(); emit signInChanged();
                poll(s, q["Secret"].toString(), turn);
            });
            return;
        }
        const QJsonArray ways = o["authMethods"].toArray();
        if (!ways.isEmpty() && !ways.contains("local")) return fail(tr("That server only signs in through a web page, which Quietpage can't do."));
        QNetworkRequest r = request(s, "/login"); r.setRawHeader("x-return-tokens", "true");
        send(r, "POST", {{"username", user.trimmed()}, {"password", password}}, [=, this](int st, const QJsonObject &l) {
            if (turn != m_try) return;
            const QJsonObject u = l["user"].toObject();
            if (st == 401) return fail(tr("The username or password is wrong."));
            if (st == 429) return fail(tr("Too many tries. Wait a few minutes."));
            QJsonObject t = s; t["user"] = u["username"]; t["refresh"] = u["refreshToken"];
            t["token"] = u["accessToken"].toString(u["token"].toString()); // before 2.26 there was one key that never ended
            if (st != 200 || t["token"].toString().isEmpty()) return fail(tr("Signing in didn't work. Try again."));
            finishSignIn(t);
        });
    });
}
void Sources::addShare(const QString &address, const QString &user, const QString &password) {
    const int turn = ++m_try; QString why;
    QJsonObject s = Share::parse(address, user, &why);
    if (s.isEmpty()) return fail(why);
    s["id"] = QUuid::createUuid().toString(QUuid::Id128).left(8);
    for (const auto &v : m_state["sources"].toArray()) if (v.toObject()["url"] == s["url"]) { s["id"] = v.toObject()["id"]; s["name"] = v.toObject()["name"]; }
    m_busy = true; m_code.clear(); m_problem.clear(); emit signInChanged();
    m_share.prepare(s, password, [=, this](const QString &why, const QJsonObject &s) {
        if (turn != m_try) return;
        if (!why.isEmpty()) return fail(why);
        m_share.list(s, true, [=, this](const QString &why, const QList<ShareFile> &) { if (turn != m_try) return; if (why.isEmpty()) finishSignIn(s); else fail(why); });
    });
}
void Sources::poll(const QJsonObject &s, const QString &secret, int turn) {
    QTimer::singleShot(2000, this, [=, this] {
        if (turn != m_try) return;
        send(request(s, "/QuickConnect/Connect?secret=" + esc(secret)), "GET", {}, [=, this](int st, const QJsonObject &o) {
            if (turn != m_try) return;
            if (st >= 400) return fail(tr("The code ran out. Try again."));
            if (!o["Authenticated"].toBool()) return poll(s, secret, turn);
            send(request(s, "/Users/AuthenticateWithQuickConnect"), "POST", {{"Secret", secret}}, [=, this](int st, const QJsonObject &l) {
                if (turn != m_try) return;
                QJsonObject t = s; t["token"] = l["AccessToken"]; t["user"] = l["User"].toObject()["Name"];
                if (st != 200 || t["token"].toString().isEmpty()) return fail(tr("Signing in didn't work. Try again."));
                finishSignIn(t);
            });
        });
    });
}
void Sources::finishSignIn(QJsonObject s) {
    int same = 0;
    for (const auto &v : m_state["sources"].toArray()) if (v.toObject()["type"] == s["type"] && v.toObject()["id"] != s["id"]) same++;
    if (s["type"] == "share") { same = 0; for (const auto &v : m_state["sources"].toArray()) if (v.toObject()["name"] == s["name"]) same++; }
    if (same && source(s["id"].toString()).isEmpty()) s["name"] = s["name"].toString() + " " + QString::number(same + 1);
    keep(s); m_try++; m_states[s["id"].toString()] = "ok"; fail({});
    emit listChanged(); emit added(s["id"].toString());
    flush();
}
void Sources::remove(const QString &src) { // downloaded books stay
    const QJsonObject s = source(src);
    if (s.isEmpty()) return;
    if (s["type"] == "share") QFile::remove(QFileInfo(m_file).path() + "/known-" + src);
    else {
    QNetworkRequest r = request(s, s["type"] == "jellyfin" ? "/Sessions/Logout" : "/logout"); // so the key stops working; best effort
    if (s["type"] != "jellyfin") r.setRawHeader("x-refresh-token", s["refresh"].toString().toUtf8());
    send(r, "POST", {}, [](int, const QJsonObject &) {});
    }
    QJsonArray left; for (const auto &v : m_state["sources"].toArray()) if (v.toObject()["id"].toString() != src) left << v;
    QJsonObject wait = m_state["pending"].toObject(); for (const QString &k : wait.keys()) if (k.startsWith(src + "|")) wait.remove(k);
    m_state["sources"] = left; m_state["pending"] = wait; save();
    m_queue.removeIf([&](const Download &d) { return d.src == src; });
    if (m_now && m_now->src == src) stopDownload({});
    if (m_open == src) { m_open.clear(); m_libs.clear(); m_items.clear(); m_turn++; m_loading = false; emit browsed(); }
    emit listChanged();
}

// ---- browsing

QStringList Sources::libraries() const { QStringList l; for (const auto &p : m_libs) l << p.second; return l; }
void Sources::browse(const QString &src) {
    const int turn = ++m_turn;
    if (src != m_open) { m_libs.clear(); m_items.clear(); m_raw.clear(); m_library = 0; }
    m_open = src; m_message.clear(); m_loading = true; emit browsed();
    if (source(src)["type"] == "share") {
        m_share.list(source(src), false, [=, this](const QString &why, const QList<ShareFile> &files) {
            if (source(src).isEmpty()) return;
            setState(src, why.isEmpty() ? "ok" : "offline");
            if (turn != m_turn) return;
            m_loading = false;
            if (!why.isEmpty()) { m_message = why; emit browsed(); return; }
            m_files = files; const QString was = m_libs.value(m_library).first; m_libs = {{"", tr("All")}}; m_library = 0; QSet<QString> top;
            for (const ShareFile &f : files) if (f.path.contains('/')) top << f.path.section('/', 0, 0);
            QStringList names(top.begin(), top.end()); names.sort(Qt::CaseInsensitive);
            for (const QString &n : names) { if (n == was) m_library = int(m_libs.size()); m_libs.append({n, n}); }
            showShare();
        });
        return;
    }
    const bool jf = source(src)["type"] == "jellyfin";
    call(src, "GET", jf ? "/UserViews" : "/api/libraries", {}, [=, this](int status, const QJsonObject &o) {
        if (turn != m_turn) return;
        if (status != 200) { m_loading = false; m_message = status == 401 ? tr("Sign in again in Settings.") : tr("Can't reach this server. Books on the device still work."); emit browsed(); return; }
        m_libs.clear();
        for (const auto &v : o[jf ? "Items" : "libraries"].toArray()) {
            const auto l = v.toObject();
            if (jf ? l["CollectionType"].toString() == "books" : l["mediaType"].toString() == "book") m_libs.append({l[jf ? "Id" : "id"].toString(), l[jf ? "Name" : "name"].toString()});
        }
        if (m_libs.isEmpty()) { m_loading = false; m_items.clear(); m_message = tr("There are no book libraries on this server."); emit browsed(); return; }
        pick(qMin(m_library, int(m_libs.size()) - 1));
    });
}
void Sources::pick(int i) {
    if (i < 0 || i >= m_libs.size()) return;
    if (source(m_open)["type"] == "share") { m_library = i; return showShare(); }
    if (i != m_library) m_items.clear();
    m_library = i; m_message.clear(); m_loading = true; emit browsed();
    fetchItems(m_open, m_libs[i].first, 0, {}, ++m_turn);
}
void Sources::fetchItems(const QString &src, const QString &library, int from, QJsonArray sofar, int turn) {
    const bool jf = source(src)["type"] == "jellyfin"; const int page = 500;
    const QString path = jf ? QString("/Items?parentId=%1&recursive=true&includeItemTypes=Book,AudioBook&fields=Path,ParentId,MediaSources,People&sortBy=SortName&startIndex=%2&limit=%3").arg(esc(library)).arg(from).arg(page)
                            : QString("/api/libraries/%1/items?minified=1&sort=media.metadata.title&page=%2&limit=%3").arg(esc(library)).arg(from / page).arg(page);
    call(src, "GET", path, {}, [=, this](int status, const QJsonObject &o) mutable {
        if (turn != m_turn) return;
        const QJsonArray got = o[jf ? "Items" : "results"].toArray();
        for (const auto &v : got) sofar << v;
        if (status == 200 && !got.isEmpty() && sofar.size() < o[jf ? "TotalRecordCount" : "total"].toInt()) return fetchItems(src, library, from + page, sofar, turn);
        if (status != 200) { m_loading = false; m_message = tr("Can't reach this server. Books on the device still work."); emit browsed(); return; }
        if (jf) return show(src, sofar, {});
        call(src, "GET", "/api/me", {}, [=, this](int, const QJsonObject &me) {
            if (turn != m_turn) return;
            QHash<QString, double> done;
            for (const auto &v : me["mediaProgress"].toArray()) { const auto p = v.toObject(); done[p["libraryItemId"].toString()] = p["isFinished"].toBool() ? 1 : qMax(p["progress"].toDouble(), p["ebookProgress"].toDouble()); }
            show(src, sofar, done);
        });
    });
}
static double partsDone(const QJsonArray &parts, qint64 *at = nullptr) { // Jellyfin keeps a place per file: turn them into one
    double before = 0, pos = 0;
    for (const auto &v : parts) {
        const auto p = v.toObject(), u = p["UserData"].toObject(); const double len = p["RunTimeTicks"].toDouble() / tick, here = u["PlaybackPositionTicks"].toDouble() / tick;
        if (here > 0) pos = before + here; else if (u["Played"].toBool()) pos = before + len;
        if (at) *at = qMax(*at, QDateTime::fromString(u["LastPlayedDate"].toString(), Qt::ISODateWithMs).toMSecsSinceEpoch());
        before += len;
    }
    return pos;
}
void Sources::show(const QString &src, const QJsonArray &raw, const QHash<QString, double> &progress) {
    m_items.clear(); m_raw.clear();
    const auto add = [&](const QString &id, const QString &title, const QString &author, bool audio, const QString &format, double size, double length, double done, const QString &year) {
        m_items << QVariantMap{{"id", id}, {"src", src}, {"title", title}, {"author", author}, {"audio", audio}, {"format", format}, {"size", size}, {"duration", length}, {"progress", done}, {"tag", done > 0 ? tr("%1%").arg(int(done * 100)) : QString()}, {"date", year}};
    };
    if (source(src)["type"] == "jellyfin") {
        QList<QJsonObject> books; QHash<QString, int> album; // files of one audiobook share a folder and an album name
        for (const auto &v : raw) {
            const auto o = v.toObject(); const QString key = o["ParentId"].toString() + "|" + o["Album"].toString();
            if (o["Type"] == "AudioBook" && !o["Album"].toString().isEmpty()) {
                if (album.contains(key)) { auto &b = books[album[key]]; auto p = b["parts"].toArray(); p << o; b["parts"] = p; continue; }
                album[key] = int(books.size());
            }
            books << QJsonObject{{"parts", QJsonArray{o}}};
        }
        for (const auto &b : books) {
            const auto p = b["parts"].toArray(); const auto o = p[0].toObject(); const bool audio = o["Type"] == "AudioBook"; double size = 0, len = 0;
            for (const auto &v : p) { size += v.toObject()["MediaSources"].toArray().at(0).toObject()["Size"].toDouble(); len += v.toObject()["RunTimeTicks"].toDouble() / tick; }
            const QString id = o["Id"].toString();
            m_raw[id] = b;
            add(id, p.size() > 1 ? o["Album"].toString() : o["Name"].toString(), o["AlbumArtist"].toString(o["People"].toArray().at(0).toObject()["Name"].toString()), audio, audio ? tr("Audio") : QFileInfo(o["Path"].toString()).suffix().toUpper(), size, len, audio && len > 0 ? partsDone(p) / len : o["UserData"].toObject()["PlayedPercentage"].toDouble() / 100, o["ProductionYear"].toInt() ? QString::number(o["ProductionYear"].toInt()) : QString());
        }
    } else for (const auto &v : raw) {
        const auto o = v.toObject(), m = o["media"].toObject(), d = m["metadata"].toObject(); const QString id = o["id"].toString(), book = m["ebookFormat"].toString(); const bool audio = m["numTracks"].toInt() > 0;
        if (o["isMissing"].toBool() || (!audio && book.isEmpty())) continue;
        m_raw[id] = o;
        add(id, d["title"].toString(), d["authorName"].toString(), audio, audio ? tr("Audio") : book.toUpper(), m["size"].toDouble(), m["duration"].toDouble(), progress.value(id), d["publishedYear"].toString());
    }
    m_loading = false; m_message = m_items.isEmpty() ? tr("This library is empty.") : QString();
    emit browsed();
}
void Sources::showShare() {
    m_items.clear(); m_raw.clear();
    QMap<QString, QList<ShareFile>> books; QHash<QString, int> tracks; const QString in = m_libs.value(m_library).first; // several audio files in one folder are one audiobook
    const auto dir = [](const QString &p) { return p.contains('/') ? p.section('/', 0, -2) : QString(); };
    for (const ShareFile &f : std::as_const(m_files)) if (Library::reads(f.path, true)) tracks[dir(f.path)]++;
    for (const ShareFile &f : std::as_const(m_files)) if (in.isEmpty() || f.path.startsWith(in + "/")) books[Library::reads(f.path, true) && tracks[dir(f.path)] > 1 && f.path.contains('/') ? dir(f.path) + "/" : f.path] << f;
    const auto order = [](const QString &s) { // 2 before 10, whatever the system's language
        static const QRegularExpression digits("\\d+"); QString out; qsizetype from = 0;
        for (auto i = digits.globalMatch(s); i.hasNext();) { const auto m = i.next(); out += s.mid(from, m.capturedStart() - from).toCaseFolded() + m.captured().rightJustified(12, '0'); from = m.capturedEnd(); }
        return out + s.mid(from).toCaseFolded();
    };
    for (auto it = books.begin(); it != books.end(); ++it) {
        auto files = it.value(); std::sort(files.begin(), files.end(), [&](const ShareFile &a, const ShareFile &b) { return order(a.path) < order(b.path); });
        const bool folder = it.key().endsWith('/'), audio = Library::reads(files[0].path, true); const QString id = m_open + ":" + it.key(), where = dir(folder ? it.key().chopped(1) : it.key()); double size = 0; QJsonArray list;
        for (const ShareFile &f : files) { size += double(f.size); list << QJsonObject{{"path", f.path}, {"size", f.size}}; }
        m_raw[id] = QJsonObject{{"share", list}};
        m_items << QVariantMap{{"id", id}, {"src", m_open}, {"share", true}, {"title", folder ? it.key().chopped(1).section('/', -1) : QFileInfo(it.key()).completeBaseName()}, {"author", where}, {"audio", audio}, {"format", audio ? tr("Audio") : QFileInfo(it.key()).suffix().toUpper()}, {"size", size}, {"duration", 0.0}, {"progress", 0.0}, {"tag", ""}, {"date", ""}};
    }
    std::stable_sort(m_items.begin(), m_items.end(), [&](const QVariant &a, const QVariant &b) { return order(a.toMap()["title"].toString()) < order(b.toMap()["title"].toString()); });
    m_message = m_items.isEmpty() ? tr("There are no books in this folder.") : QString();
    emit browsed();
}
void Sources::wantCover(const QString &item) {
    if (m_covers.contains(item) || m_asked.contains(item) || m_asked.size() - m_covers.size() > 40) return;
    const QJsonObject raw = m_raw[item], s = source(m_open); const bool jf = s["type"] == "jellyfin";
    if (jf ? raw["parts"].toArray().at(0).toObject()["ImageTags"].toObject()["Primary"].toString().isEmpty() : raw["media"].toObject()["coverPath"].toString().isEmpty()) return;
    m_asked << item;
    const QString key = QCryptographicHash::hash((m_open + "|" + item).toUtf8(), QCryptographicHash::Sha1).toHex(), file = m_cache + "/" + key + ".jpg";
    const auto have = [=, this] { m_covers[item] = key; emit coversChanged(); };
    if (QFile::exists(file)) return have();
    QNetworkReply *p = m_net.get(request(s, jf ? "/Items/" + esc(item) + "/Images/Primary?fillWidth=288&format=Jpg&quality=88" : "/api/items/" + esc(item) + "/cover?width=288&format=jpeg"));
    connect(p, &QNetworkReply::finished, this, [=, this] {
        p->deleteLater();
        const QImage i = p->error() ? QImage() : QImage::fromData(p->read(8 << 20));
        if (!i.isNull() && i.scaled(288, 384, Qt::KeepAspectRatio, Qt::SmoothTransformation).save(file, "JPG", 88)) have(); else m_asked.remove(item);
    });
}

// ---- downloading, one book at a time. Files land in a hidden folder and move into place when complete.

QString Sources::local(const QString &item) const {
    const QJsonObject l = m_state["links"].toObject();
    for (auto it = l.begin(); it != l.end(); ++it)
        if (it.value().toObject()["item"].toString() == item && QFileInfo::exists(m_lib->path(it.key()))) return it.key();
    return {};
}
QVariantMap Sources::downloads() const {
    QVariantMap m;
    if (m_now) m[m_now->item] = m_now->total > 0 ? int(qMin<qint64>(99, 100 * m_now->done / m_now->total)) : 0;
    for (const Download &d : m_queue) m[d.item] = 0;
    return m;
}
QString Sources::fetching() const { return m_now ? m_now->about["title"].toString() : QString(); }
void Sources::details(const QString &src, const QString &item, std::function<void(const QJsonObject &)> then) {
    if (source(src)["type"] != "audiobookshelf") return then(m_raw[item]);
    call(src, "GET", "/api/items/" + esc(item) + "?expanded=1", {}, [=](int status, const QJsonObject &o) { then(status == 200 ? o["media"].toObject() : QJsonObject()); });
}
static QJsonArray chaptersOf(const QJsonArray &from) {
    QJsonArray c; for (const auto &v : from) c << QJsonObject{{"title", v.toObject()["title"]}, {"start", v.toObject()["start"]}};
    return c;
}
void Sources::download(const QString &item) {
    QVariantMap about;
    for (const QVariant &v : m_items) if (v.toMap()["id"] == item) about = v.toMap();
    if (about.isEmpty() || downloads().contains(item) || !local(item).isEmpty()) return;
    const bool share = about["share"].toBool(); const QString src = m_open, top = item.section(':', 1).section('/', 0, 0);
    const QString folder = safeName(!share ? m_libs.value(m_library).second : item.contains('/') && !item.endsWith(":" + top + "/") ? top : source(src)["name"].toString());
    details(src, item, [=, this](const QJsonObject &m) {
        Download d{src, item, folder, about, {}, {}, {}, 0, 0, 0, share};
        if (share) for (const auto &v : m["share"].toArray()) { const auto o = v.toObject(); const QString p = o["path"].toString(); d.files << Fetch{p, p.section('/', -1), 0, o["size"].toInteger()}; }
        else if (m.contains("parts")) for (const auto &v : m["parts"].toArray()) {
            const auto o = v.toObject();
            d.files << Fetch{"/Items/" + esc(o["Id"].toString()) + "/Download", QFileInfo(o["Path"].toString()).fileName(), o["RunTimeTicks"].toDouble() / tick, o["MediaSources"].toArray().at(0).toObject()["Size"].toInteger()};
            d.ids << o["Id"];
        } else if (about["audio"].toBool()) {
            for (const auto &v : m["tracks"].toArray()) {
                const auto o = v.toObject(), f = o["metadata"].toObject();
                d.files << Fetch{"/api/items/" + esc(item) + "/file/" + esc(o["ino"].toString()) + "/download", f["filename"].toString(), o["duration"].toDouble(), f["size"].toInteger()};
            }
            d.chapters = chaptersOf(m["chapters"].toArray());
        } else if (const auto f = m["ebookFile"].toObject()["metadata"].toObject(); !f.isEmpty()) d.files << Fetch{"/api/items/" + esc(item) + "/ebook", f["filename"].toString(), 0, f["size"].toInteger()};
        for (const Fetch &f : d.files) d.total += f.size;
        QString why;
        if (d.files.isEmpty()) why = tr("Couldn't get %1 from the server").arg(about["title"].toString());
        for (const Fetch &f : d.files) if (!Library::reads(f.name, about["audio"].toBool())) why = tr("Quietpage can't open %1 files").arg(QFileInfo(f.name).suffix().toUpper());
        if (QStorageInfo(m_lib->folder()).bytesAvailable() < d.total + (qint64(500) << 20)) why = tr("Not enough free space on the device");
        if (!why.isEmpty()) { emit say(why); return; }
        m_queue << d; next();
    });
}
void Sources::next() {
    if (!m_now && !m_queue.isEmpty()) { m_now = std::make_unique<Download>(m_queue.takeFirst()); QDir().mkpath(m_lib->folder() + "/.incoming"); fetch(); }
    emit downloadsChanged();
}
void Sources::fetch() {
    const Fetch f = m_now->files[m_now->at]; const QString src = m_now->src;
    if (m_now->share) {
        const QString to = QString("%1/.incoming/%2").arg(m_lib->folder()).arg(m_now->at); const qint64 before = m_now->done;
        m_copied.disconnect(); m_copied.start(1000);
        connect(&m_copied, &QTimer::timeout, this, [=, this] { m_now->done = before + QFileInfo(to).size(); emit downloadsChanged(); });
        m_copy = m_share.copy(source(src), f.path, to, [=, this](const QString &why) {
            m_copy = nullptr; m_copied.stop();
            if (!why.isEmpty()) return stopDownload(why);
            if (QFileInfo(to).size() != f.size || !f.size) return stopDownload(tr("The file arrived incomplete"));
            m_now->done = before + f.size;
            if (++m_now->at < m_now->files.size()) return fetch();
            if (!m_now->about["audio"].toBool()) return finishDownload();
            // A share doesn't say how long each file plays, and measuring takes a moment.
            QStringList files; for (int i = 0; i < m_now->files.size(); i++) files << QString("%1/.incoming/%2").arg(m_lib->folder()).arg(i);
            auto lengths = std::make_shared<QList<double>>(); auto *t = QThread::create([files, lengths] { for (const QString &f : files) *lengths << audioLength(f); });
            connect(t, &QThread::finished, this, [=, this, item = m_now->item] {
                t->deleteLater();
                if (!m_now || m_now->item != item) return;
                for (int i = 0; i < lengths->size(); i++) { if (lengths->at(i) <= 0) return stopDownload(tr("%1 isn't playable").arg(m_now->files[i].name)); m_now->files[i].length = lengths->at(i); }
                finishDownload();
            });
            t->start();
        });
        return;
    }
    // Long books outlast an Audiobookshelf key, so a small call first renews it if needed.
    call(src, "GET", source(src)["type"] == "jellyfin" ? "/System/Info/Public" : "/api/me", {}, [=, this, item = m_now->item](int status, const QJsonObject &) {
        if (!m_now || m_now->item != item) return;
        if (status != 200) return stopDownload(tr("Couldn't reach the server"));
        m_out.setFileName(QString("%1/.incoming/%2").arg(m_lib->folder()).arg(m_now->at));
        if (!m_out.open(QIODevice::WriteOnly | QIODevice::Truncate)) return stopDownload(m_out.errorString());
        QNetworkReply *p = m_get = m_net.get(request(source(src), f.path)); const qint64 before = m_now->done;
        // shortcut: a download that breaks starts again from the beginning; use Range requests if that gets annoying
        connect(p, &QNetworkReply::readyRead, this, [=, this] {
            if (p->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200) return;
            const QByteArray b = p->readAll();
            if (m_out.write(b) != b.size()) { stopDownload(m_out.errorString()); return; }
            const int was = downloads()[m_now->item].toInt(); m_now->done += b.size();
            if (downloads()[m_now->item].toInt() != was) emit downloadsChanged();
        });
        connect(p, &QNetworkReply::finished, this, [=, this] {
            p->deleteLater(); m_get = nullptr;
            const int st = p->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(); const qint64 got = m_now->done - before;
            if (p->error() || st != 200) return stopDownload(st == 403 ? tr("Your account on this server isn't allowed to download") : p->errorString());
            if (!m_out.flush() || got == 0 || (f.size > 0 && got != f.size)) return stopDownload(tr("The file arrived incomplete"));
            m_out.close();
            if (++m_now->at < m_now->files.size()) fetch(); else finishDownload();
        });
    });
}
void Sources::stopDownload(const QString &why) {
    if (!m_now) return;
    const QString title = m_now->about["title"].toString();
    if (QProcess *p = std::exchange(m_copy, nullptr)) { p->disconnect(); connect(p, &QProcess::finished, p, &QObject::deleteLater); p->kill(); } m_copied.stop();
    if (QNetworkReply *p = std::exchange(m_get, nullptr)) { p->disconnect(this); p->abort(); p->deleteLater(); }
    m_out.close(); QDir(m_lib->folder() + "/.incoming").removeRecursively(); m_now.reset();
    if (!why.isEmpty()) emit say(tr("%1 didn't download. %2").arg(title, why));
    next();
}
void Sources::cancelDownload(const QString &item) {
    m_queue.removeIf([&](const Download &d) { return d.item == item; });
    if (m_now && m_now->item == item) stopDownload({}); else emit downloadsChanged();
}
void Sources::finishDownload() {
    const Download d = *m_now; const QString in = m_lib->folder() + "/.incoming/", title = safeName(d.about["title"].toString()); const bool audio = d.about["audio"].toBool();
    const QString suffix = audio ? QString() : "." + QFileInfo(d.files[0].name).suffix().toLower(); QString id = d.folder + "/" + title + suffix;
    for (int i = 2; QFileInfo::exists(m_lib->path(id)); i++) id = QString("%1/%2 (%3)%4").arg(d.folder, title).arg(i).arg(suffix);
    bool ok = QDir().mkpath(m_lib->path(d.folder));
    if (audio) { // a folder with its files and a note of what they are
        const QString dir = in + "book"; QJsonArray files;
        ok = ok && QDir().mkpath(dir);
        for (int i = 0; ok && i < d.files.size(); i++) {
            const QString name = QString("%1 %2").arg(i + 1, 3, 10, QChar('0')).arg(safeName(d.files[i].name));
            ok = QFile::rename(in + QString::number(i), dir + "/" + name); files << QJsonObject{{"file", name}, {"length", d.files[i].length}, {"id", d.ids[i]}};
        }
        if (const QString key = m_covers.value(d.item).toString(); !key.isEmpty()) QFile::copy(m_cache + "/" + key + ".jpg", dir + "/cover.jpg");
        ok = ok && writeJson(dir + "/" + audiobookNote, {{"title", d.about["title"].toString()}, {"author", d.about["author"].toString()}, {"date", d.about["date"].toString()}, {"files", files}, {"chapters", d.chapters}}) && QDir().rename(dir, m_lib->path(id));
    } else ok = ok && QFile::rename(in + "0", m_lib->path(id));
    if (!ok) return stopDownload(tr("Couldn't save it to %1").arg(d.folder));
    QJsonObject links = m_state["links"].toObject(); links[id] = QJsonObject{{"src", d.src}, {"item", d.item}}; m_state["links"] = links; save();
    m_now.reset(); m_lib->rescan(); emit say(tr("%1 is on the device").arg(d.about["title"].toString()));
    next();
}

// ---- listening

void Sources::stream(const QString &item, Ready ready) {
    QVariantMap about; for (const QVariant &v : m_items) if (v.toMap()["id"] == item) about = v.toMap();
    const QString src = m_open; const QJsonObject s = source(src);
    Listen l; l.src = src; l.item = l.id = item; l.title = about["title"].toString(); l.author = about["author"].toString(); l.cover = m_covers.value(item).toString(); l.where = tr("Streaming from %1").arg(s["name"].toString());
    if (s["type"] == "jellyfin") {
        for (const auto &v : m_raw[item]["parts"].toArray()) { const QString id = v.toObject()["Id"].toString(); l.parts << Part{s["addr"].toString() + "/Audio/" + esc(id) + "/stream?static=true", id, v.toObject()["RunTimeTicks"].toDouble() / tick}; }
        l.header = "Authorization: " + QString::fromUtf8(request(s, "/").rawHeader("Authorization"));
        return newest(l, ready);
    }
    const QJsonObject body{{"deviceInfo", QJsonObject{{"deviceId", m_state["device"]}, {"clientName", "Quietpage"}}}, {"forceDirectPlay", true}, {"mediaPlayer", "mpv"}, {"supportedMimeTypes", QJsonArray()}};
    call(src, "POST", "/api/items/" + esc(item) + "/play", body, [=, this](int status, const QJsonObject &o) mutable {
        for (const auto &v : o["audioTracks"].toArray()) l.parts << Part{s["addr"].toString() + "/public/session/" + esc(o["id"].toString()) + "/track/" + QString::number(v.toObject()["index"].toInt()), {}, v.toObject()["duration"].toDouble()};
        if (status != 200 || l.parts.isEmpty()) return ready(l, status ? tr("The server can't play this one") : tr("Can't reach the server"));
        l.chapters = chaptersOf(o["chapters"].toArray()).toVariantList();
        newest(l, ready);
    });
}
void Sources::link(Listen &l) const {
    const QJsonObject k = m_state["links"].toObject()[l.id].toObject();
    if (const auto s = source(k["src"].toString()); !s.isEmpty() && s["type"] != "share") { l.src = k["src"].toString(); l.item = k["item"].toString(); }
}
void Sources::moved(const QString &id, const QString &to) { QJsonObject links = m_state["links"].toObject(); if (!links.contains(id)) return; links[to] = links.take(id); m_state["links"] = links; save(); }
void Sources::newest(Listen l, Ready ready) {
    if (l.src.isEmpty()) return ready(l, {}); // not from a server
    const QJsonObject wait = m_state["pending"].toObject()[l.src + "|" + l.item].toObject(); // not sent yet
    if (qint64(wait["at"].toDouble()) > l.at) { l.at = qint64(wait["at"].toDouble()); l.position = wait["position"].toDouble(); }
    auto once = std::make_shared<bool>(false); const Listen mine = l;
    const auto use = [=](double position, qint64 at) {
        if (std::exchange(*once, true)) return;
        Listen l = mine;
        if (at > l.at && position >= 0) { l.position = position; l.at = at; }
        if (l.length() > 0 && l.position > l.length() - 10) l.position = 0; // finished: start again
        ready(l, {});
    };
    QTimer::singleShot(4000, this, [=] { use(-1, 0); }); // no answer: play from the place on the device
    if (source(l.src)["type"] == "jellyfin") {
        QStringList ids; for (const Part &p : l.parts) ids << esc(p.id);
        call(l.src, "GET", "/Items?enableUserData=true&ids=" + ids.join(','), {}, [=](int status, const QJsonObject &o) {
            QJsonArray in; for (const QString &id : ids) for (const auto &v : o["Items"].toArray()) if (v.toObject()["Id"].toString() == id) in << v;
            qint64 at = 0; const double pos = partsDone(in, &at); use(status == 200 ? pos : -1, at);
        });
    } else call(l.src, "GET", "/api/me/progress/" + esc(l.item), {}, [=](int status, const QJsonObject &o) { use(status == 200 ? o["currentTime"].toDouble() : -1, qint64(o["lastUpdate"].toDouble())); });
}
void Sources::report(const Listen &l, double position, qint64 at) {
    if (l.src.isEmpty() || source(l.src).isEmpty()) return;
    QJsonArray parts; for (const Part &p : l.parts) parts << QJsonObject{{"id", p.id}, {"length", p.length}};
    queue(l.src + "|" + l.item, {{"position", position}, {"length", l.length()}, {"at", double(at)}, {"parts", parts}});
}
void Sources::queue(const QString &key, const QJsonObject &place) {
    QJsonObject wait = m_state["pending"].toObject(); wait[key] = place;
    m_state["pending"] = wait; save();
    if (!m_flush.isActive()) m_flush.start();
    flush();
}

// ---- reading. Servers know a chapter, a page or a percentage, never the exact words.

void Sources::leftOff(const QString &id, double progress, int chapter, int page, bool fixed) {
    Listen l; l.id = id; link(l);
    if (!l.src.isEmpty()) queue(l.src + "|" + l.item, {{"book", true}, {"progress", progress}, {"chapter", chapter}, {"page", page}, {"fixed", fixed}, {"at", double(m_lib->readAt(id))}, {"parts", QJsonArray{QJsonObject{{"id", l.item}}}}});
}
void Sources::checkPlace(const QString &id) {
    Listen l; l.id = id; link(l);
    if (l.src.isEmpty()) return;
    const bool jf = source(l.src)["type"] == "jellyfin", fixed = id.endsWith(".pdf", Qt::CaseInsensitive) || id.endsWith(".cbz", Qt::CaseInsensitive);
    call(l.src, "GET", jf ? "/Items?enableUserData=true&ids=" + esc(l.item) : "/api/me/progress/" + esc(l.item), {}, [=, this](int status, const QJsonObject &o) {
        if (status != 200) return;
        double f = -1; int ch = -1, page = -1; qint64 at = 0;
        if (jf) {
            const auto u = o["Items"].toArray().at(0).toObject()["UserData"].toObject(); const double ticks = u["PlaybackPositionTicks"].toDouble();
            at = QDateTime::fromString(u["LastPlayedDate"].toString(), Qt::ISODateWithMs).toMSecsSinceEpoch();
            if (ticks > 0) { if (fixed) page = int(ticks / 1e4); else f = ticks / tick; } // its PDF and comic pages count in ms, its other books in parts of 1
        } else {
            static const QRegularExpression cfi("^epubcfi\\(/6/(\\d+)"); const QString where = o["ebookLocation"].toString(); const auto m = cfi.match(where);
            at = qint64(o["lastUpdate"].toDouble()); f = o["ebookProgress"].toDouble(-1);
            if (m.hasMatch()) ch = m.captured(1).toInt() / 2 - 1; else if (fixed && where.toInt() > 0) page = where.toInt() - 1;
        }
        const double mine = m_lib->book(id)["progress"].toDouble(), theirs = f;
        if (at <= m_lib->readAt(id) + 5000 || (f <= 0 && page <= 0)) return;
        if (theirs > 0 && qAbs(theirs - mine) < 0.005) return;
        emit placeFound(id, f, ch, page, QDateTime::fromMSecsSinceEpoch(at));
    });
}

void Sources::flush() {
    const QJsonObject wait = m_state["pending"].toObject();
    if (wait.isEmpty()) return m_flush.stop();
    for (auto it = wait.begin(); it != wait.end(); ++it) {
        const QString key = it.key(), src = key.section('|', 0, 0), item = key.section('|', 1); const QJsonObject p = it.value().toObject();
        if (m_sending.contains(key) || m_states.value(src) == "signin") continue;
        m_sending << key;
        if (now() - p["at"].toDouble() < 60000) { push(key, p); continue; }
        // An old place: only send it if you haven't listened further somewhere else since.
        Listen l; l.src = src; l.item = item; const bool jf = source(src)["type"] == "jellyfin"; QStringList ids; for (const auto &v : p["parts"].toArray()) ids << esc(v.toObject()["id"].toString());
        call(src, "GET", jf ? "/Items?enableUserData=true&ids=" + ids.join(',') : "/api/me/progress/" + esc(item), {}, [=, this](int status, const QJsonObject &o) {
            qint64 at = qint64(o["lastUpdate"].toDouble()); if (jf) partsDone(o["Items"].toArray(), &at);
            if (status != 200 && status != 404) { m_sending.remove(key); return; }
            if (at <= qint64(p["at"].toDouble())) return push(key, p);
            m_sending.remove(key); QJsonObject w = m_state["pending"].toObject(); if (w[key] == p) { w.remove(key); m_state["pending"] = w; save(); }
        });
    }
}
void Sources::push(const QString &key, const QJsonObject &p) {
    const QString src = key.section('|', 0, 0), item = key.section('|', 1); const double pos = p["position"].toDouble(), len = p["length"].toDouble();
    const auto sent = [=, this](int status, const QJsonObject &) {
        m_sending.remove(key);
        if (status == 0 || status == 401 || status >= 500) return; // try again later
        QJsonObject w = m_state["pending"].toObject();
        if (w[key] == p) { w.remove(key); m_state["pending"] = w; save(); } else flush(); // a newer place came in meanwhile
    };
    if (p["book"].toBool()) {
        const double f = p["progress"].toDouble(); const bool fixed = p["fixed"].toBool(), end = f > 0.999;
        if (source(src)["type"] == "jellyfin") return call(src, "POST", "/UserItems/" + esc(item) + "/UserData", {{"PlaybackPositionTicks", end ? 0 : qint64(fixed ? p["page"].toInt() * 1e4 : f * tick)}, {"Played", end}, {"LastPlayedDate", QDateTime::fromMSecsSinceEpoch(qint64(p["at"].toDouble()), QTimeZone::UTC).toString(Qt::ISODateWithMs)}}, sent);
        QJsonObject b{{"ebookProgress", f}, {"ebookLocation", fixed ? QString::number(p["page"].toInt() + 1) : QString("epubcfi(/6/%1!/4/1:0)").arg(2 * (p["chapter"].toInt() + 1))}, {"lastUpdate", p["at"]}};
        if (end) b["isFinished"] = true;
        return call(src, "PATCH", "/api/me/progress/" + esc(item), b, sent);
    }
    if (source(src)["type"] != "jellyfin")
        return call(src, "PATCH", "/api/me/progress/" + esc(item), {{"currentTime", pos}, {"duration", len}, {"progress", len > 0 ? pos / len : 0}, {"lastUpdate", p["at"]}}, sent);
    const QJsonArray parts = p["parts"].toArray(); int here = 0; double before = 0;
    while (here + 1 < parts.size() && pos >= before + parts[here].toObject()["length"].toDouble()) before += parts[here++].toObject()["length"].toDouble();
    const QString when = QDateTime::fromMSecsSinceEpoch(qint64(p["at"].toDouble()), QTimeZone::UTC).toString(Qt::ISODateWithMs);
    const auto put = [=, this](int i, double ticks, bool played, Done done) { call(src, "POST", "/UserItems/" + esc(parts[i].toObject()["id"].toString()) + "/UserData", {{"PlaybackPositionTicks", qint64(ticks)}, {"Played", played}, {"LastPlayedDate", when}}, done); };
    if (m_sentPart.value(key, -1) != here) for (int i = 0; i < parts.size(); i++) if (i != here) put(i, 0, i < here, [](int, const QJsonObject &) {}); // the other files: heard or not yet
    m_sentPart[key] = here;
    const bool end = pos > len - 10;
    put(here, end ? 0 : (pos - before) * tick, end, sent);
}
