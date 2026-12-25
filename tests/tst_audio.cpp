// SPDX-License-Identifier: AGPL-3.0-or-later
// The player and the two servers. The server tests need SERVERS=<folder with a password file "pw">, ABS=<address> and JF=<address>; see tests/servers.sh.
#include "devices.h"
#include "library.h"
#include "player.h"
#include <QJsonDocument>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

QString safeName(QString s);

class TestAudio : public QObject {
    Q_OBJECT
    QTemporaryDir m_made; // audio made once: three 4 s files, and one 12 s file with chapters
    struct App {
        QTemporaryDir d; std::unique_ptr<Library> lib; std::unique_ptr<Sources> src; std::unique_ptr<Player> play;
        App() { QDir(d.path()).mkpath("books"); start(); }
        void start() { stop(); lib = std::make_unique<Library>(d.filePath("books"), d.filePath("data"), d.filePath("cache")); src = std::make_unique<Sources>(lib.get(), d.filePath("data"), d.filePath("cache")); play = std::make_unique<Player>(lib.get(), src.get()); settle(); }
        void stop() { play.reset(); src.reset(); lib.reset(); }
        void settle() { lib->rescan(); QTRY_VERIFY_WITH_TIMEOUT(!lib->scanning(), 20000); }
        QString keys() const { return d.filePath("data/sources.json"); }
        void change(const std::function<void(QJsonObject &)> &f) { stop(); auto o = readJson(keys()); f(o); QVERIFY(writeJson(keys(), o, true)); start(); }
        void changeSource(const QString &k, const QString &v) { change([&](QJsonObject &o) { auto a = o["sources"].toArray(); auto s = a[0].toObject(); s[k] = v; a[0] = s; o["sources"] = a; }); }
    };
    void book(App &a) {
        const QString dir = a.d.filePath("books/Shelf/Three"); QVERIFY(QDir().mkpath(dir)); QJsonArray files;
        for (const char *n : {"1.mp3", "2.mp3", "3.mp3"}) { QVERIFY(QFile::copy(m_made.filePath(n), dir + "/" + n)); files << QJsonObject{{"file", n}, {"length", 4}}; }
        QVERIFY(writeJson(dir + "/" + audiobookNote, {{"title", "Three"}, {"author", "Someone"}, {"files", files}})); a.settle();
    }
    static bool run(const QString &p, const QStringList &args) { QProcess q; q.start(p, args); return q.waitForFinished(30000) && q.exitCode() == 0; }
private slots:
    void initTestCase() {
        QVERIFY(QFile::exists("/usr/bin/mpv")); // no sound card here: a stand-in that plays to nowhere, in real time
        QFile f(m_made.filePath("mpv")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("#!/bin/sh\nexec /usr/bin/mpv --ao=null \"$@\"\n"); f.close(); f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
        qputenv("PATH", m_made.path().toUtf8() + ":" + qgetenv("PATH")); qputenv("XDG_RUNTIME_DIR", m_made.path().toUtf8());
        for (int i = 1; i <= 3; i++) QVERIFY(run("ffmpeg", {"-v", "error", "-f", "lavfi", "-i", QString("sine=frequency=%1:duration=4").arg(i * 200), m_made.filePath(QString::number(i) + ".mp3")}));
        QFile c(m_made.filePath("c")); QVERIFY(c.open(QIODevice::WriteOnly)); c.write(";FFMETADATA1\ntitle=Whole\nartist=Someone\n"); for (int i = 0; i < 3; i++) c.write(QString("[CHAPTER]\nTIMEBASE=1/1\nSTART=%1\nEND=%2\ntitle=C%3\n").arg(i * 4).arg(i * 4 + 4).arg(i + 1).toUtf8()); c.close();
        QVERIFY(run("ffmpeg", {"-v", "error", "-f", "lavfi", "-i", "sine=duration=12", "-i", c.fileName(), "-map_metadata", "1", "-map", "0:a", "-c:a", "aac", m_made.filePath("whole.m4b")}));
    }
    void namesStayInTheirFolder() {
        QCOMPARE(safeName("../../etc/passwd"), "etc passwd"); QCOMPARE(safeName("..") , "Untitled"); QCOMPARE(safeName("A/B: C?"), "A B C"); QCOMPARE(safeName(".hidden"), "hidden"); QVERIFY(safeName(QString(500, 'x')).size() <= 90);
    }
    void readsSoundAndWifi() {
        const QByteArray j = R"([{"name":"alsa_output.pci","description":"Built-in","mute":false,"volume":{"front-left":{"value_percent":"45%"},"front-right":{"value_percent":"40%"}},"active_port":"spk","ports":[{"name":"spk","description":"Speakers","type":"Speaker","availability":"availability unknown"},{"name":"hp","description":"Headphones","type":"Headphones","availability":"not available"}]},{"name":"bluez_output.AA.1","description":"My Buds","mute":false,"volume":{"mono":{"value_percent":"70%"}},"active_port":"x","ports":[]},{"name":"auto_null"}])";
        int v = -1; auto o = Devices::readSinks(j, "alsa_output.pci", &v); QCOMPARE(v, 45); QCOMPARE(o.size(), 2); QCOMPARE(o[0].toMap()["name"].toString(), "Speaker"); QVERIFY(o[0].toMap()["on"].toBool()); QCOMPARE(o[1].toMap()["name"].toString(), "My Buds"); QVERIFY(!o[1].toMap()["on"].toBool());
        QVERIFY(Devices::readSinks("nonsense", "x", &v).isEmpty()); QCOMPARE(Devices::readNetwork("loopback:connected (externally):lo\nwifi:connected:Home\\: up\n"), "Home: up"); QCOMPARE(Devices::readNetwork("wifi:disconnected:"), "");
    }
    void readsNetworks() {
        const auto n = Devices::readNetworks("*:40:WPA2:Home\\: up\n:80:WPA2 WPA3:Home\\: up\n:55::Cafe\n:90:WPA2:\n:60:WPA2 802.1X:Work\nbroken\n"); QCOMPARE(n.size(), 3); // the nameless one is hidden
        const auto a = n[0].toMap(), b = n[1].toMap(), c = n[2].toMap(); QCOMPARE(a["ssid"].toString(), "Home: up"); QVERIFY(a["on"].toBool()); QCOMPARE(a["signal"].toInt(), 80); QVERIFY(a["secure"].toBool());
        QCOMPARE(b["ssid"].toString(), "Work"); QVERIFY(b["company"].toBool()); QVERIFY(!c["secure"].toBool());
        const auto s = Devices::readSaved("connection.uuid:u1\nconnection.autoconnect:yes\n802-11-wireless.ssid:Home\\: up\nipv4.method:manual\nipv4.addresses:10.0.0.5/24\nipv4.gateway:10.0.0.1\nipv4.dns:1.1.1.1\nIP4.ADDRESS[1]:10.0.0.5/24\n\nconnection.uuid:u2\nconnection.autoconnect:no\n802-11-wireless.ssid:Cafe\nipv4.method:auto\n");
        QCOMPARE(s.size(), 2); const auto cafe = s[0].toMap(), home = s[1].toMap(); QCOMPARE(home["ssid"].toString(), "Home: up"); QVERIFY(home["on"].toBool() && home["manual"].toBool() && home["automatic"].toBool()); QCOMPARE(home["now"].toString(), "10.0.0.5"); QVERIFY(!cafe["on"].toBool() && !cafe["automatic"].toBool());
        auto p = Devices::profile("Net", "secret123", "sae", "me"); QCOMPARE(p["connection"]["permissions"].toStringList(), QStringList{"user:me:"}); QVERIFY(p["802-11-wireless"]["hidden"].toBool()); QCOMPARE(p["802-11-wireless-security"]["key-mgmt"].toString(), "sae"); QCOMPARE(p["802-11-wireless"]["ssid"].toByteArray(), QByteArray("Net"));
        QVERIFY(!Devices::profile("Open", {}, {}, "me").contains("802-11-wireless-security"));
        Devices d; for (const char *bad : {"10.0.0", "10.0.0.300", "x", "10.0.0.5/40"}) QVERIFY2(!d.setAddress("u", bad, {}, {}), bad); QVERIFY(!d.setAddress("u", "10.0.0.5", "router", {})); QVERIFY(!d.setAddress("u", "10.0.0.5", {}, "1.1.1.1 dns"));
    }
    void visitsKeepYourPlace() {
        App a; book(a); const QString id = "Shelf/Three"; a.lib->setHeard(id, 9, 1000, 0.75); Player &p = *a.play;
        p.visit(id, 2); QCOMPARE(p.from(), 9.0); QTRY_VERIFY_WITH_TIMEOUT(p.position() > 2.4, 8000); QVERIFY(p.position() < 6); p.close(); QCOMPARE(a.lib->heard(id).position, 9.0);
        p.visit(id, 2); QTRY_VERIFY_WITH_TIMEOUT(p.position() > 2.4, 8000); p.settle(true); QCOMPARE(p.from(), -1.0); QCOMPARE(a.lib->heard(id).position, 9.0); p.visit(id, 1); p.settle(false); QVERIFY(a.lib->heard(id).position < 3);
    }
    void playsAcrossFiles() {
        App a; book(a); const QString id = "Shelf/Three"; QCOMPARE(a.lib->books().size(), 1); QVERIFY(a.lib->book(id)["audio"].toBool());
        Player &p = *a.play; p.play(id); QCOMPARE(p.length(), 12.0); QCOMPARE(p.chapters().size(), 3);
        QTRY_VERIFY_WITH_TIMEOUT(p.position() > 0.5, 8000);
        p.seek(3); QCOMPARE(p.chapter(), 0); QTRY_VERIFY_WITH_TIMEOUT(p.position() > 4.8, 6000); QVERIFY(p.position() < 7); QCOMPARE(p.chapter(), 1); QVERIFY(p.playing());
        p.seek(9.5); QTRY_VERIFY_WITH_TIMEOUT(p.position() > 9.9, 4000); QVERIFY(p.position() < 11.9); p.seek(1); QTRY_VERIFY_WITH_TIMEOUT(p.position() > 1.5 && p.position() < 4, 4000);
        p.toggle(); QVERIFY(!p.playing()); const double here = p.position(); QTest::qWait(1500); QCOMPARE(p.position(), here);
        p.seek(6); p.close(); QVERIFY(!p.active()); QCOMPARE(a.lib->heard(id).position, 6.0);
        a.start(); a.play->play(id); QTRY_VERIFY_WITH_TIMEOUT(a.play->position() > 6.3, 8000); QVERIFY(a.play->position() < 9); // carries on where it was
        a.play->seek(11); QTRY_VERIFY_WITH_TIMEOUT(!a.play->playing(), 6000); QCOMPARE(a.play->position(), 12.0); QVERIFY(a.play->problem().isEmpty()); QCOMPARE(a.lib->book(id)["progress"].toDouble(), 1.0);
        a.play->toggle(); QTRY_VERIFY_WITH_TIMEOUT(a.play->position() > 0.3 && a.play->position() < 4, 6000); // and again from the start
    }
    void oneFileWithChapters() {
        App a; QVERIFY(QFile::copy(m_made.filePath("whole.m4b"), a.d.filePath("books/100% whole.m4b"))); a.settle();
        const auto b = a.lib->book("100% whole.m4b"); QCOMPARE(b["title"].toString(), "Whole"); QCOMPARE(b["author"].toString(), "Someone"); QVERIFY(qAbs(b["duration"].toDouble() - 12) < 0.2);
        Player &p = *a.play; p.setSpeed(2); p.play("100% whole.m4b"); QCOMPARE(p.chapters().size(), 3); p.seek(1); // before mpv is even up
        QTRY_VERIFY_WITH_TIMEOUT(p.position() > 1.5, 8000); QElapsedTimer t; t.start(); const double from = p.position(); p.sleepAfter(-1); QCOMPARE(p.sleepLeft(), -1);
        QTRY_VERIFY_WITH_TIMEOUT(!p.playing(), 6000); QVERIFY(p.position() >= 3.5 && p.position() < 7); QVERIFY((p.position() - from) / (t.elapsed() / 1000.0) > 1.3); QCOMPARE(p.sleepLeft(), 0);
        p.toggle(); p.sleepAfter(1); QTRY_VERIFY_WITH_TIMEOUT(!p.playing(), 5000);
    }
    void badFileSaysSo() {
        App a; QFile f(a.d.filePath("books/bad.mp3")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("junk"); f.close(); a.settle();
        a.play->play("bad.mp3"); QTRY_VERIFY_WITH_TIMEOUT(!a.play->problem().isEmpty(), 8000); QVERIFY(!a.play->playing());
    }
    void deletesOnlyTheAudiobook() {
        App a; book(a); const QString dir = a.d.filePath("books/Shelf/Three"); QFile n(dir + "/my notes.txt"); QVERIFY(n.open(QIODevice::WriteOnly)); n.close();
        QFile out(a.d.filePath("books/keep.epub")); QVERIFY(out.open(QIODevice::WriteOnly)); out.close();
        auto o = readJson(dir + "/" + audiobookNote); auto fs = o["files"].toArray(); fs << QJsonObject{{"file", "../../keep.epub"}, {"length", 1}}; o["files"] = fs; QVERIFY(writeJson(dir + "/" + audiobookNote, o)); a.settle();
        QVERIFY(a.lib->remove("Shelf/Three")); QVERIFY(QFile::exists(a.d.filePath("books/keep.epub"))); QCOMPARE(QDir(dir).entryList(QDir::Files), QStringList{"my notes.txt"});
    }

    void server_data() { QTest::addColumn<QString>("type"); QTest::addColumn<QString>("addr"); QTest::newRow("Audiobookshelf") << "audiobookshelf" << qEnvironmentVariable("ABS"); QTest::newRow("Jellyfin") << "jellyfin" << qEnvironmentVariable("JF"); }
    void server() {
        QFETCH(QString, type); QFETCH(QString, addr); if (addr.isEmpty()) QSKIP("no test servers");
        const bool jf = type == "jellyfin"; QFile f(qEnvironmentVariable("SERVERS") + "/pw"); QVERIFY(f.open(QIODevice::ReadOnly)); const QString pw = QString::fromUtf8(f.readAll()).trimmed();
        App a; QSignalSpy added(a.src.get(), &Sources::added);
        const auto refused = [&](const QString &where, const QString &user, const QString &pass) { a.src->signIn(type, where, user, pass); const bool ok = QTest::qWaitFor([&] { return !a.src->busy(); }, 25000); return ok && !a.src->problem().isEmpty(); };
        QVERIFY(refused("not an address", "x", "x")); QVERIFY(refused("http://127.0.0.1:1", "x", "x")); QVERIFY(refused(qEnvironmentVariable(jf ? "ABS" : "JF"), "x", "x"));
        bool code = false; // Jellyfin: sign in with Quick Connect
        const auto enter = [&](App &to) {
            QSignalSpy in(to.src.get(), &Sources::added);
            if (!std::exchange(code, false)) { to.src->signIn(type, addr + "/", "tester", pw); return in.wait(10000); }
            to.src->signIn(type, addr);
            if (!QTest::qWaitFor([&] { return !to.src->code().isEmpty(); }, 10000)) return false;
            QNetworkAccessManager n; const auto post = [&](const QString &path, const QString &key, const QJsonObject &b) { // your phone, approving the code
                QNetworkRequest r(QUrl(addr + path)); r.setRawHeader("Authorization", ("MediaBrowser Client=\"Phone\", Device=\"Phone\", DeviceId=\"phone\", Version=\"1\"" + key).toUtf8()); r.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
                QNetworkReply *p = n.post(r, QJsonDocument(b).toJson()); QSignalSpy s(p, &QNetworkReply::finished); s.wait(10000); p->deleteLater(); return QJsonDocument::fromJson(p->readAll()).object(); };
            const QString key = post("/Users/AuthenticateByName", {}, {{"Username", "tester"}, {"Pw", pw}})["AccessToken"].toString();
            post("/QuickConnect/Authorize?code=" + to.src->code(), ", Token=\"" + key + "\"", {});
            return in.wait(15000);
        };
        QVERIFY(refused(addr, "tester", "wrong")); QVERIFY(a.src->problem().contains("wrong"));
        QVERIFY(enter(a)); QCOMPARE(a.src->list().size(), 1); code = jf; const QString id = a.src->list()[0].toMap()["id"].toString();
        QVERIFY(enter(a)); QCOMPARE(a.src->list().size(), jf ? 2 : 1); if (jf) a.src->remove(a.src->list()[1].toMap()["id"].toString()); // same account again: no second entry where we can tell
        QCOMPARE(QFile::permissions(a.keys()) & (QFile::ReadGroup | QFile::ReadOther | QFile::WriteGroup | QFile::WriteOther), QFile::Permissions()); QFile k(a.keys()); QVERIFY(k.open(QIODevice::ReadOnly)); QVERIFY(!k.readAll().contains(pw.toUtf8()));

        const auto open = [&](App &w, const QString &library) { w.src->browse(id); if (!QTest::qWaitFor([&] { return !w.src->loading(); }, 15000)) return false; w.src->pick(int(w.src->libraries().indexOf(library))); return QTest::qWaitFor([&] { return !w.src->loading(); }, 15000); };
        const auto find = [&](App &w, const QString &t) { for (const auto &v : w.src->items()) if (v.toMap()["title"].toString().startsWith(t)) return v.toMap(); return QVariantMap(); };
        QVERIFY(open(a, "Books")); const auto moby = find(a, "Moby"); QVERIFY(!moby.isEmpty()); QVERIFY(!moby["audio"].toBool()); QCOMPARE(moby["format"].toString(), "EPUB");
        const QString mid = moby["id"].toString();
        if (!jf) { a.src->wantCover(mid); QTRY_VERIFY_WITH_TIMEOUT(a.src->covers().contains(mid), 8000); }
        a.src->download(mid); QTRY_VERIFY_WITH_TIMEOUT(!a.src->local(mid).isEmpty(), 20000); QTRY_VERIFY_WITH_TIMEOUT(!a.lib->book("Books/" + QFileInfo(a.src->local(mid)).fileName()).isEmpty(), 15000); QVERIFY(a.src->downloads().isEmpty());

        // Your place in the e-book: sent, and offered when this tablet is behind.
        const QString bid = a.src->local(mid); const auto found = [&] { QSignalSpy s(a.src.get(), &Sources::placeFound); a.src->checkPlace(bid); s.wait(3000); return s.isEmpty() ? QVariantList() : s.takeFirst(); };
        a.lib->setPlace(bid, {2, 0.5}, 0.4); a.src->leftOff(bid, 0.4, 2, 7, false); QTRY_VERIFY_WITH_TIMEOUT(!a.src->unsent(id, mid), 8000); QVERIFY(found().isEmpty());
        const auto behind = [&] { a.stop(); auto o = readJson(a.d.filePath("data/library.json")); auto b = o[bid].toObject(); b["at"] = 1000; b["progress"] = 0.1; o[bid] = b; QVERIFY(writeJson(a.d.filePath("data/library.json"), o)); a.start(); };
        behind(); auto at = found(); QCOMPARE(at.size(), 5); QCOMPARE(at[0].toString(), bid); QVERIFY(qAbs(at[1].toDouble() - 0.4) < 0.001); QCOMPARE(at[2].toInt(), jf ? -1 : 2); QVERIFY(qAbs(at[4].toDateTime().secsTo(QDateTime::currentDateTime())) < 60);
        a.lib->setPlace(bid, {6, 0.9}, 1); a.src->leftOff(bid, 1, 6, 7, false); QTRY_VERIFY_WITH_TIMEOUT(!a.src->unsent(id, mid), 8000); open(a, "Books"); if (!jf) QCOMPARE(find(a, "Moby")["progress"].toDouble(), 1.0); // finished

        QVERIFY(open(a, "Audiobooks")); QCOMPARE(a.src->items().size(), 2); const auto three = find(a, "Three"), one = find(a, "One"); const QString tid = three["id"].toString(), oid = one["id"].toString(); QVERIFY(qAbs(three["duration"].toDouble() - 360) < 0.5); QVERIFY(one["audio"].toBool());
        Player &p = *a.play; p.stream(tid); QTRY_VERIFY_WITH_TIMEOUT(p.position() > 0.3 && !p.waiting(), 15000); QCOMPARE(p.chapters().size(), 3);
        p.seek(200); QTRY_VERIFY_WITH_TIMEOUT(p.position() > 200.5, 10000); QCOMPARE(p.chapter(), 1); p.toggle(); p.seek(250); p.close(); QTRY_VERIFY_WITH_TIMEOUT(!a.src->unsent(id, tid), 8000);
        p.stream(oid); QTRY_COMPARE_WITH_TIMEOUT(p.chapters().size(), 4, 15000); p.toggle(); p.close();

        a.src->download(tid); QTRY_VERIFY_WITH_TIMEOUT(!a.src->local(tid).isEmpty(), 20000); const QString lid = a.src->local(tid); QCOMPARE(lid, "Audiobooks/Three Parts"); QTRY_VERIFY_WITH_TIMEOUT(!a.lib->book(lid).isEmpty(), 15000); QCOMPARE(a.lib->book(lid)["files"].toList().size(), 3);
        p.play(lid); QTRY_VERIFY_WITH_TIMEOUT(p.position() > 249 && p.position() < 256, 10000); p.toggle(); p.close(); // the downloaded copy starts where the stream stopped
        QTRY_VERIFY_WITH_TIMEOUT(!a.src->unsent(id, tid), 8000);

        // No connection: listening goes on, and is sent once the server is back.
        a.changeSource("addr", "http://127.0.0.1:1"); a.play->play(lid); QTRY_VERIFY_WITH_TIMEOUT(a.play->position() > 249, 10000); a.play->toggle(); a.play->seek(300); a.play->close(); QTest::qWait(300); QVERIFY(a.src->unsent(id, tid));
        a.changeSource("addr", addr); QVERIFY(a.src->unsent(id, tid)); QTRY_VERIFY_WITH_TIMEOUT(!a.src->unsent(id, tid), 12000);
        Listen l; l.id = lid; a.src->link(l); for (const auto &v : a.lib->book(lid)["files"].toList()) l.parts << Part{{}, v.toMap()["id"].toString(), v.toMap()["length"].toDouble()};
        const auto place = [&] { double at = -1; a.src->newest(l, [&](const Listen &n, const QString &) { at = n.position; }); return QTest::qWaitFor([&] { return at >= 0; }, 6000) ? at : -1; }; QCOMPARE(qRound(place()), 300);
        // Listened further elsewhere: an older place from this tablet must not win.
        a.change([&](QJsonObject &o) { QJsonArray parts; for (const Part &x : l.parts) parts << QJsonObject{{"id", x.id}, {"length", x.length}}; o["pending"] = QJsonObject{{id + "|" + tid, QJsonObject{{"position", 5}, {"length", 360}, {"at", double(QDateTime::currentMSecsSinceEpoch() - 3600000)}, {"parts", parts}}}}; });
        QTRY_VERIFY_WITH_TIMEOUT(!a.src->unsent(id, tid), 12000); QCOMPARE(qRound(place()), 300);

        // The key ran out: Audiobookshelf renews it by itself, otherwise you're asked to sign in.
        a.changeSource("token", "expired"); const bool renewed = open(a, "Books"); if (!jf) { QVERIFY(renewed); QCOMPARE(a.src->items().size(), 1); a.stop(); QVERIFY(readJson(a.keys())["sources"].toArray()[0].toObject()["token"].toString() != "expired"); a.start(); a.changeSource("refresh", "expired"); a.changeSource("token", "expired"); open(a, "Books"); }
        QCOMPARE(a.src->list()[0].toMap()["state"].toString(), "signin"); QVERIFY(!a.src->message().isEmpty());
        QVERIFY(enter(a)); QCOMPARE(a.src->list().size(), 1); QCOMPARE(a.src->list()[0].toMap()["id"].toString(), id); QCOMPARE(a.src->list()[0].toMap()["state"].toString(), "ok");
        a.src->remove(id); QCOMPARE(a.src->list().size(), 0); QVERIFY(!a.lib->book(lid).isEmpty());
    }
};
QTEST_GUILESS_MAIN(TestAudio)
#include "tst_audio.moc"
