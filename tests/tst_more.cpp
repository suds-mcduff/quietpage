// SPDX-License-Identifier: AGPL-3.0-or-later
// Notes, drawings, quotes from a page, network shares and the lock. Started by run.sh; needs BOOK, SHARE, and for the lock LOCK_PW.
#include "book.h"
#include "drawings.h"
#include "library.h"
#include "lock.h"
#include "memos.h"
#include "notes.h"
#include "tablet.h"
#include "share.h"
#include "sources.h"
#include "styles.h"
#include <QSignalSpy>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

class TestMore : public QObject {
    Q_OBJECT
    QString src = qEnvironmentVariable("BOOK");
    static bool put(const QString &file, const QByteArray &b) { QDir().mkpath(QFileInfo(file).path()); QFile f(file); return f.open(QIODevice::WriteOnly) && f.write(b) == b.size(); }
private slots:
    void notes() {
        QTemporaryDir d; const QString dir = d.filePath("Notes"); Notes n(dir); QSignalSpy changed(&n, &Notes::changed);
        const QString empty = n.add(); QVERIFY(!empty.isEmpty()); QVERIFY(n.write(empty, "  \n")); QCOMPARE(n.list().size(), 0); // nothing typed: nothing kept
        const QString typed = n.add(); QVERIFY(n.write(typed, "Milk\n\n> not a quote\nEggs")); QCOMPARE(n.note(typed)["text"].toString(), "Milk\n\n> not a quote\nEggs"); QCOMPARE(n.note(typed)["quote"].toString(), "");
        const QString q = n.add("Call me Ishmael.", "Moby-Dick, 1%"); QVERIFY(q != typed); auto v = n.note(q); QCOMPARE(v["quote"].toString(), "Call me Ishmael."); QCOMPARE(v["source"].toString(), "Moby-Dick, 1%"); QCOMPARE(v["text"].toString(), "");
        QVERIFY(n.write(q, "Opening line\n")); v = n.note(q); QCOMPARE(v["quote"].toString(), "Call me Ishmael."); QCOMPARE(v["source"].toString(), "Moby-Dick, 1%"); QCOMPARE(v["text"].toString(), "Opening line\n");
        QVERIFY(n.write(q, "")); QCOMPARE(n.list().size(), 2); // the quote is still worth keeping
        QVERIFY(put(d.filePath("secret.md"), "x")); QVERIFY(!n.remove("../secret.md")); QVERIFY(!n.write("../secret.md", "y")); QVERIFY(QFile::exists(d.filePath("secret.md")));
        QVERIFY(n.write(typed, "")); QCOMPARE(n.list().size(), 1); QVERIFY(n.remove(q)); QCOMPARE(QDir(dir).entryList(QDir::Files).size(), 0); QVERIFY(changed.count() >= 5);
    }
    void notesKnowTheirBook() {
        QTemporaryDir d; const QString dir = d.filePath("Notes"); Notes n(dir); const QVariantMap at{{"book", "A/x.epub"}, {"title", "A: \"B\" é"}, {"chapter", 12}, {"within", 0.37}};
        const QString q = n.add("Line one\nline two", "A, 3%, 1 Jan 2026", at); QVERIFY(n.write(q, "---\nmine")); QVariantMap v = n.note(q);
        QCOMPARE(v["title"], at["title"]); QCOMPARE(v["chapter"].toInt(), 12); QCOMPARE(v["within"].toDouble(), 0.37); QCOMPARE(v["quote"].toString(), "Line one\nline two"); QCOMPARE(v["source"].toString(), "A, 3%, 1 Jan 2026"); QCOMPARE(v["text"].toString(), "---\nmine");
        // heard, not read: no quote, and nothing is kept until there is a word or a memo
        const QString h = n.add("", "B, 1:00:05", {{"book", "b"}, {"title", "B"}, {"time", 3605.5}, {"audio", true}}); QCOMPARE(n.list().size(), 1); QVERIFY(n.write(h, "x")); QVERIFY(n.write(h, "")); QCOMPARE(n.list().size(), 1); QVERIFY(n.link(h, "Memo 1.opus")); QCOMPARE(n.list().size(), 2);
        v = n.note(h); QCOMPARE(v["time"].toDouble(), 3605.5); QCOMPARE(v["source"].toString(), "B, 1:00:05"); QCOMPARE(v["memo"].toString(), "Memo 1.opus");
        const auto when = v["when"]; QTest::qWait(30); n.relink("Memo 1.opus", "Idea.opus"); QCOMPARE(n.note(h)["memo"].toString(), "Idea.opus"); QCOMPARE(n.note(h)["when"], when); n.relink("Idea.opus", ""); QCOMPARE(n.list().size(), 1); // nothing left of it
        QVERIFY(put(dir + "/old.md", "> Words\n>\n> — Moby Dick; Or, The Whale, 0%, 25 Dec 2026\n\n")); QCOMPARE(n.note("old.md")["title"].toString(), "Moby Dick; Or, The Whale"); // from before
        QVERIFY(put(dir + "/theirs.md", "---\ntags: [a]\n---\nHello\n")); QCOMPARE(n.note("theirs.md")["text"].toString(), "---\ntags: [a]\n---\nHello"); // another app's: shown as it is
        // notebooks
        QVERIFY(n.addNotebook("Ideas")); QVERIFY(!n.addNotebook("Ideas")); QVERIFY(!n.addNotebook(" ")); QVERIFY(n.file(q, "Nope").isEmpty()); const QString in = n.file(q, "Ideas"); QCOMPARE(in, "Ideas/" + q); QCOMPARE(n.note(in)["notebook"].toString(), "Ideas"); QCOMPARE(n.list().size(), 3);
        const QString fresh = n.add("", "", {}, "Ideas"), out = n.file(fresh, ""); QVERIFY(!out.contains('/')); QVERIFY(n.write(out, "moved before it was written")); QCOMPARE(n.list().size(), 4);
        QVERIFY(n.renameNotebook("Ideas", "Thoughts")); QCOMPARE(n.note("Thoughts/" + q)["text"].toString(), "---\nmine"); QVERIFY(n.removeNotebook("Thoughts")); QCOMPARE(n.notebooks().size(), 0); QCOMPARE(n.list().size(), 4); QCOMPARE(n.note(q)["chapter"].toInt(), 12);
        QVERIFY(!n.write("../x.md", "y")); QVERIFY(!n.write("a/b/c.md", "y")); QVERIFY(!n.write(".hid/c.md", "y"));
    }
    void aWindowLeavesTheDeviceAlone() {
        Tablet t(false); QVERIFY(!t.autoRotate()); t.setScreenAfter(1); t.setSuspendAfter(1); QSignalSpy key(&t, &Tablet::powerKey), due(&t, &Tablet::suspendDue); t.press(); t.darken(); QTest::qWait(1300);
        QVERIFY(!t.asleep()); QCOMPARE(key.size() + due.size(), 0); t.setAutoRotate(true); QVERIFY(!t.autoRotate());
        QCOMPARE(Tablet::turn(0), "normal"); QCOMPARE(Tablet::turn(90 + 270), "normal"); QCOMPARE(Tablet::turn(270 + 270), "180"); QCOMPARE(Tablet::turn(-90), "270");
    }
    void screenAndLockTimes() {
        Tablet t; QSignalSpy due(&t, &Tablet::lockDue); t.setScreenAfter(0); QTest::qWait(300); QVERIFY(!t.asleep());
        t.setProperty("lockAfter", 1); t.setScreenAfter(1); QTRY_VERIFY_WITH_TIMEOUT(t.asleep(), 2000); QCOMPARE(due.size(), 0); t.wake(); QTest::qWait(700); QCOMPARE(due.size(), 0); // back in time
        QTRY_COMPARE_WITH_TIMEOUT(due.size(), 1, 3000); t.setLocked(true); t.wake(); QTest::qWait(1500); QVERIFY(!t.asleep()); // the lock screen has its own time
        t.setLocked(false); t.setProperty("lockAfter", -1); QTRY_VERIFY_WITH_TIMEOUT(t.asleep(), 2000); QTest::qWait(300); QCOMPARE(due.size(), 1);
        QSignalSpy sus(&t, &Tablet::suspendDue); QTest::qWait(1200); QCOMPARE(sus.size(), 0); t.setSuspendAfter(1); QTRY_COMPARE_WITH_TIMEOUT(sus.size(), 1, 2000); t.later(); QTRY_COMPARE_WITH_TIMEOUT(sus.size(), 2, 2000); // set in the dark, and put off
        t.later(); t.wake(); t.setScreenAfter(0); QTest::qWait(1300); QCOMPARE(sus.size(), 2);
        QSignalSpy key(&t, &Tablet::powerKey); t.press(); QCOMPARE(key.size(), 1);
        for (int i = 0; i < 20; i++) { QTest::qWait(i ? 40 : 600); t.press(); } QCOMPARE(key.size(), 1); QTest::qWait(750); t.press(); QCOMPARE(key.size(), 2); QTest::qWait(750); // held down, then let go and pressed again
        QMetaObject::invokeMethod(&t, "onSleep", Q_ARG(bool, false)); t.press(); QCOMPARE(key.size(), 2); // that press only woke it
    }
    void quotesFromAPage() {
        for (const bool wide : {false, true}) {
            Engine e; Layout l; l.path = src; l.size = wide ? QSize(1920, 1200) : QSize(1200, 1920); e.open(l); const Loc at{6, 0};
            const int top = wide ? 700 : 900; const Picked p = e.pick(at, {200, double(top)}, {600, double(top + 150)});
            QVERIFY2(p.text.split(' ').size() > 5, qPrintable(p.text)); QVERIFY(p.rects.size() >= 2); QVERIFY(!p.text.contains('\n'));
            QCOMPARE(e.pick(at, {600, double(top + 150)}, {200, double(top)}).text, p.text); // backwards too
            const Picked one = e.pick(at, {400, double(top)}, {401, double(top)}); QVERIFY2(!one.text.isEmpty() && !one.text.contains(' '), qPrintable(one.text)); QVERIFY(p.text.contains(one.text) || one.rects[0].y() <= top);
            QVERIFY(e.pick(at, {0, 0}, {1, 1}).text.size() < 40);
            for (int y = 300; y < top; y += 40) for (const int x : {300, 600, 900}) { // moving one end leaves the other where it is, also at the end of a line
                const Picked was = e.pick(at, {200, 200}, {double(x), double(y)}); if (was.rects.isEmpty()) continue;
                const QRectF f = was.rects.first(), t = was.rects.last(); QCOMPARE(e.pick(at, {f.x() + 1, f.center().y()}, {t.right() - 1, t.center().y()}).text, was.text);
            }
            if (wide) { const Picked r = e.pick(at, {1160, double(top)}, {1500, double(top + 100)}); QVERIFY(r.text.contains("outlines")); QVERIFY(r.rects[0].x() >= 960); } // cut in two at the end of a line
        }
    }
    void goesToAPlaceFromAServer() {
        QTemporaryDir d; QVERIFY(QDir(d.path()).mkpath("b")); QVERIFY(QFile::copy(src, d.filePath("b/m.epub"))); Library lib(d.filePath("b"), d.filePath("d"), d.filePath("c")); QTRY_VERIFY_WITH_TIMEOUT(!lib.scanning(), 20000);
        Book b(&lib); QSignalSpy left(&b, &Book::placeLeft); b.setStyle("literata", 44, Qt::black, Qt::white); b.setView(1200, 1920); b.open("m.epub"); QTRY_VERIFY_WITH_TIMEOUT(!b.image().isNull(), 10000);
        QCOMPARE(lib.readAt("m.epub"), 0); // only opened, not read
        b.goTo(0.9, 1, -1); QTRY_COMPARE_WITH_TIMEOUT(b.loc().ch, 1, 10000); QTRY_VERIFY_WITH_TIMEOUT(!b.counts().empty(), 60000); QTest::qWait(500); QCOMPARE(b.loc().ch, 1); // 90% is in a later chapter: the chapter wins
        b.goTo(0.5, -1, -1); QTRY_VERIFY_WITH_TIMEOUT(qAbs(b.progress() - 0.5) < 0.01, 10000); QVERIFY(lib.readAt("m.epub") > 0);
        b.goTo(-1, 0, 3); QTRY_COMPARE_WITH_TIMEOUT(b.loc().ch, 0, 10000); b.goTo(-1, 999, 999); QTRY_VERIFY_WITH_TIMEOUT(b.progress() > 0.9, 10000);
        b.close(); QCOMPARE(left.count(), 1); QCOMPARE(left[0][0].toString(), "m.epub"); QVERIFY(left[0][1].toDouble() > 0.9);
        b.open("m.epub"); QTRY_VERIFY_WITH_TIMEOUT(!b.image().isNull(), 10000); b.close(); QCOMPARE(left.count(), 1); // looked, didn't read: servers aren't told
    }
    void emptyDrawingsAreNotKept() { // there is no screen here, so Xournal++ leaves at once
        QTemporaryDir d; Drawings a(d.filePath("Drawings"), qEnvironmentVariable("SHARE"), d.filePath("cache")); QDir().mkpath(d.filePath("cache")); QSignalSpy closed(&a, &Drawings::closed);
        a.create(600, 852); QTRY_COMPARE_WITH_TIMEOUT(closed.count(), 1, 10000); QCOMPARE(a.list().size(), 0); QVERIFY(QDir(d.filePath("Drawings")).entryList(QDir::Files).isEmpty());
        QVERIFY(put(d.filePath("Drawings/broken.xopp"), "not gzip")); a.open("broken.xopp"); QTRY_COMPARE_WITH_TIMEOUT(closed.count(), 2, 10000); QCOMPARE(a.list().size(), 1); // anything we can't read stays
        a.open("../x.xopp"); QVERIFY(!a.active());
        QFile s(d.filePath("cache/xournalpp-config/xournalpp/settings.xml")); QVERIFY(s.open(QIODevice::ReadOnly)); QVERIFY(!s.readAll().contains('@'));
    }
    void deletesDrawings() {
        QTemporaryDir d; Drawings w(d.filePath("Drawings"), d.filePath("cache"), d.filePath("config")); QVERIFY(put(d.filePath("Drawings/One.xopp"), "x") && put(d.filePath("keep.xopp"), "x"));
        QVERIFY(!w.remove("../keep.xopp")); QVERIFY(!w.remove("One")); QVERIFY(w.remove("One.xopp")); QCOMPARE(w.list().size(), 0); QVERIFY(QFile::exists(d.filePath("keep.xopp")));
    }
    void memos() {
        QTemporaryDir d; const QString dir = d.filePath("Memos"); QDir().mkpath(dir); QCOMPARE(QProcess::execute("ffmpeg", {"-v", "error", "-f", "lavfi", "-i", "sine=duration=3", "-c:a", "libopus", dir + "/Memo 1.opus"}), 0);
        Memos m(dir); QCOMPARE(m.list().size(), 1); QTRY_VERIFY_WITH_TIMEOUT(qAbs(m.list()[0].toMap()["length"].toDouble() - 3) < 0.2, 5000);
        QVERIFY(m.rename("Memo 1.opus", "Shopping / list")); QCOMPARE(m.list()[0].toMap()["title"].toString(), "Shopping list"); QVERIFY(!m.rename("Shopping list.opus", " ")); QVERIFY(m.path("../x.opus").isEmpty()); QVERIFY(!m.remove("../x.opus"));
        QSignalSpy failed(&m, &Memos::failed); m.record(); QTRY_COMPARE_WITH_TIMEOUT(failed.size(), 1, 8000); QVERIFY(!m.recording()); QCOMPARE(m.list().size(), 1); // no microphone here: says so and leaves no empty file
        QVERIFY(m.remove("Shopping list.opus")); QCOMPARE(m.list().size(), 0);
    }
    void shareAddresses() {
        QString why; auto s = Share::parse("smb://nas/books/sub/", "me", &why); QCOMPARE(s["host"].toString(), "nas"); QCOMPARE(s["path"].toString(), "/books/sub"); QCOMPARE(s["name"].toString(), "sub"); QCOMPARE(s["addr"].toString(), "smb://nas/books/sub");
        s = Share::parse("https://u:secret@nas:8443/dav/My Books", {}, &why); QVERIFY(!s["addr"].toString().contains("secret")); QVERIFY(!s["url"].toString().contains("secret")); QCOMPARE(s["port"].toInt(), 8443); QCOMPARE(s["url"].toString(), "https://nas:8443/dav/My%20Books");
        for (const char *bad : {"", "smb://nas", "nfs://nas/", "file:///etc", "ftp://nas/x", "sftp://-oProxyCommand=x/y", "smb:///x"}) { why.clear(); QVERIFY2(Share::parse(bad, {}, &why).isEmpty() && !why.isEmpty(), bad); }
        const auto n = Share::readNfs("-rw-r--r--  1     0     0            6 a é & b.epub\ndrwxr-xr-x  1     0     0            0 Some Author\n-rw-r--r--  1  1000  1000   5000000000 Some Author/Two  Parts/01.mp3\n"); QCOMPARE(n.size(), 2); QCOMPARE(n[0].path, "a é & b.epub"); QCOMPARE(n[1].path, "Some Author/Two  Parts/01.mp3"); QCOMPARE(n[1].size, 5000000000);
    }
    void share_data() { QTest::addColumn<int>("port"); QTest::newRow("webdav") << 8181; QTest::newRow("sftp") << 8182; QTest::newRow("smb") << 8183; }
    void share() { // a real server for each kind, with a made-up account
        QFETCH(int, port); const QString kind = QTest::currentDataTag(), pw = "p w$1\"é"; QTemporaryDir d; const QString in = d.filePath("srv/books");
        QVERIFY(QDir().mkpath(in + "/Some Author/Two Parts")); QVERIFY(QFile::copy(src, in + "/a é & b.epub")); QVERIFY(put(in + "/.hidden.epub", "x")); QVERIFY(put(in + "/notes.txt", "x"));
        for (int i : {1, 2, 10}) { QProcess f; f.start("ffmpeg", {"-v", "error", "-f", "lavfi", "-i", QString("sine=duration=%1").arg(i), in + QString("/Some Author/Two Parts/%1.mp3").arg(i)}); QVERIFY(f.waitForFinished(20000)); }
        QProcess srv; QStringList common{"--addr", "127.0.0.1:" + QString::number(port), "--user", "u", "--pass", pw}; QString address = kind + "://127.0.0.1:" + QString::number(port);
        if (kind == "smb") {
            QVERIFY(QDir().mkpath(d.filePath("st"))); QVERIFY(put(d.filePath("smb.conf"), QString("[global]\nsmb ports = %1\ninterfaces = lo\nbind interfaces only = yes\nprivate dir = %2/st\nlock dir = %2/st\nstate directory = %2/st\ncache directory = %2/st\npid directory = %2/st\nncalrpc dir = %2/st/rpc\nlog file = %2/log\nmap to guest = never\nserver min protocol = SMB2\n[books]\npath = %3\nread only = yes\n").arg(port).arg(d.path(), in).toUtf8()));
            QProcess p; p.start("smbpasswd", {"-c", d.filePath("smb.conf"), "-s", "-a", "root"}); QVERIFY(p.waitForStarted()); p.write((pw + "\n" + pw + "\n").toUtf8()); p.closeWriteChannel(); QVERIFY(p.waitForFinished(10000)); QCOMPARE(p.exitCode(), 0);
            srv.start("smbd", {"-F", "--no-process-group", "-s", d.filePath("smb.conf")}); address += "/books";
        } else {
            if (kind == "sftp") { QCOMPARE(QProcess::execute("ssh-keygen", {"-q", "-t", "ed25519", "-N", "", "-f", d.filePath("key")}), 0); common << "--key" << d.filePath("key"); }
            srv.start("rclone", QStringList{"serve", kind, in, "--read-only"} + common); if (kind == "webdav") address.replace("webdav", "http");
        }
        QVERIFY(srv.waitForStarted()); QTRY_VERIFY_WITH_TIMEOUT(([&] { QTcpSocket s; s.connectToHost("127.0.0.1", port); return s.waitForConnected(200); })(), 10000);
        const QString user = kind == "smb" ? "root" : "u"; QDir().mkpath(d.filePath("books")); Library lib(d.filePath("books"), d.filePath("data"), d.filePath("cache")); QTRY_VERIFY(!lib.scanning());
        {
            Sources s(&lib, d.filePath("data"), d.filePath("cache")); QSignalSpy added(&s, &Sources::added), said(&s, &Sources::say);
            const auto refused = [&](const QString &a, const QString &p) { s.addShare(a, user, p); const bool ok = QTest::qWaitFor([&] { return !s.busy(); }, 40000); return ok && !s.problem().isEmpty(); };
            QVERIFY(refused(address, "wrong")); QVERIFY2(s.problem().contains("password"), qPrintable(s.problem())); QVERIFY(refused(QString(address).replace(QString::number(port), "1"), pw)); QVERIFY2(s.problem().contains("reach"), qPrintable(s.problem()));
            s.addShare(address, user, pw); QTRY_VERIFY2_WITH_TIMEOUT(added.count() == 1, qPrintable(s.problem()), 30000); const QString id = added[0][0].toString();
            QFile k(d.filePath("data/sources.json")); QVERIFY(k.open(QIODevice::ReadOnly)); const QByteArray kept = k.readAll(); QVERIFY(!kept.contains(pw.toUtf8())); QCOMPARE(k.permissions() & (QFile::ReadGroup | QFile::ReadOther), QFile::Permissions());
            s.browse(id); QTRY_VERIFY_WITH_TIMEOUT(!s.loading(), 30000); QVERIFY2(s.message().isEmpty(), qPrintable(s.message())); QCOMPARE(s.libraries(), QStringList({"All", "Some Author"})); QCOMPARE(s.items().size(), 2);
            const auto epub = s.items()[0].toMap(), audio = s.items()[1].toMap(); QCOMPARE(epub["title"].toString(), "a é & b"); QCOMPARE(audio["title"].toString(), "Two Parts"); QCOMPARE(audio["author"].toString(), "Some Author");
            s.pick(1); QCOMPARE(s.items().size(), 1); s.pick(0);
            s.download(epub["id"].toString()); s.download(audio["id"].toString()); QTRY_VERIFY2_WITH_TIMEOUT(s.downloads().isEmpty() && said.count() == 2, qPrintable(said.isEmpty() ? QString() : said[0][0].toString()), 40000);
            QTRY_VERIFY_WITH_TIMEOUT(lib.books().size() == 2 && !lib.scanning(), 20000); const auto got = lib.book("Some Author/Two Parts"); QCOMPARE(got["files"].toList().size(), 3); QVERIFY(got["files"].toList()[2].toMap()["file"].toString().contains("10.mp3")); QVERIFY(qAbs(got["duration"].toDouble() - 13) < 0.5);
            QFile x(src), y(lib.path("books/a é & b.epub")); QVERIFY2(y.open(QIODevice::ReadOnly) || kind != "smb", "not saved where expected"); if (y.isOpen()) { QVERIFY(x.open(QIODevice::ReadOnly)); QVERIFY(x.readAll() == y.readAll()); }
            QVERIFY(!s.local(epub["id"].toString()).isEmpty()); QVERIFY(QDir(in).entryList(QDir::Files | QDir::Hidden).size() == 3); // the share itself is as it was
            Listen l; l.id = s.local(audio["id"].toString()); s.link(l); QVERIFY(l.src.isEmpty()); // a share keeps no places
            srv.kill(); srv.waitForFinished(5000);
            if (kind == "sftp") { // the same address, another machine
                QFile::remove(d.filePath("key")); QCOMPARE(QProcess::execute("ssh-keygen", {"-q", "-t", "ed25519", "-N", "", "-f", d.filePath("key")}), 0); srv.start("rclone", QStringList{"serve", kind, in, "--read-only"} + common); QVERIFY(srv.waitForStarted()); QTest::qWait(1500);
                s.browse(id); QTRY_VERIFY_WITH_TIMEOUT(!s.loading(), 30000); QVERIFY2(s.message().contains("identity"), qPrintable(s.message())); srv.kill(); srv.waitForFinished(5000);
            }
            s.browse(id); QTRY_VERIFY_WITH_TIMEOUT(!s.loading(), 40000); QCOMPARE(s.list()[0].toMap()["state"].toString(), "offline"); QCOMPARE(lib.books().size(), 2);
            s.remove(id); QCOMPARE(s.list().size(), 0);
        }
    }
    void removesAddedStyles() {
        QTemporaryDir d; const QByteArray y = "name: Mine\nbase00: \"000000\"\nbase01: \"111111\"\nbase02: \"222222\"\nbase04: \"aaaaaa\"\nbase05: \"ffffff\"\nbase0D: \"00ffff\"\n"; QVERIFY(put(d.filePath("x.yaml"), y));
        Styles s(qEnvironmentVariable("SHARE"), d.filePath("data"), {}); const auto n = s.themes().size(); QVERIFY(s.add("theme", "Mine", {d.filePath("x.yaml")})); QCOMPARE(s.themes().size(), n + 1); QVERIFY(s.remove("theme", "mine")); QCOMPARE(s.themes().size(), n);
        QVERIFY(QDir(d.filePath("data/themes")).entryList(QDir::Files).isEmpty()); QVERIFY(!s.remove("theme", s.themes()[0].toMap()["id"].toString())); QVERIFY(!s.remove("font", "literata"));
        const QString t = s.terminal(Qt::white, Qt::black, Qt::gray); QFile f(d.filePath("data/terminal/") + t + ".colorscheme"); QVERIFY(f.open(QIODevice::ReadOnly)); QVERIFY(f.readAll().contains("[Color7Intense]"));
    }
    void lock() {
        const QString pw = qEnvironmentVariable("LOCK_PW"); if (pw.isEmpty()) QSKIP("run as a made-up user, see build.sh");
        Lock l; QVERIFY(!l.on()); l.unlock(pw); QVERIFY(!l.busy()); QVERIFY(l.lock()); QVERIFY(l.on());
        l.unlock("wrong"); QTRY_VERIFY_WITH_TIMEOUT(!l.busy(), 15000); QVERIFY(l.on()); QVERIFY(!l.problem().isEmpty());
        l.unlock({}); QTRY_VERIFY_WITH_TIMEOUT(!l.busy(), 15000); QVERIFY(l.on());
        l.unlock(pw); QTRY_VERIFY_WITH_TIMEOUT(!l.busy(), 15000); QVERIFY2(!l.on(), qPrintable(l.problem()));
    }
};
QTEST_MAIN(TestMore)
#include "tst_more.moc"
