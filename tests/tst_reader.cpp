// SPDX-License-Identifier: AGPL-3.0-or-later
// Run with BOOK=<a long EPUB> SHARE=<folder with fonts/ and themes/>.
#include "book.h"
#include "library.h"
#include "styles.h"
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class TestReader : public QObject {
    Q_OBJECT
    QString src = qEnvironmentVariable("BOOK"), share = qEnvironmentVariable("SHARE");
    static bool dark(const QImage &i) { for (int y = 0; y < i.height(); y += 3) for (int x = 0; x < i.width(); x += 3) if (qGray(i.pixel(x, y)) < 90) return true; return false; }
    struct Shelf {
        QTemporaryDir d; std::unique_ptr<Library> lib;
        Shelf(const QString &src) { QDir(d.path()).mkpath("books/Classics"); QFile::copy(src, d.filePath("books/Classics/moby.epub")); start(); }
        void start() { lib.reset(); lib = std::make_unique<Library>(d.filePath("books"), d.filePath("data"), d.filePath("cache")); wait(); }
        void wait() { QTRY_VERIFY_WITH_TIMEOUT(!lib->scanning(), 20000); }
    };
private slots:
    void initTestCase() { QVERIFY(QFile::exists(src)); Engine::setFontDirs({share + "/fonts"}); }

    void findsBooks() {
        Shelf s(src);
        QCOMPARE(s.lib->books().size(), 1);
        const auto b = s.lib->book("Classics/moby.epub");
        QVERIFY2(b["title"].toString().contains("Moby", Qt::CaseInsensitive), qPrintable(b["title"].toString()));
        QVERIFY(b["author"].toString().contains("Melville")); QCOMPARE(b["tag"].toString(), "New");
        QCOMPARE(s.lib->shelves().first().toMap()["name"].toString(), "Classics");
        QVERIFY(!b["cover"].toString().isEmpty());
        Covers c(s.d.filePath("cache"), s.d.filePath("data")); QSize z;
        QVERIFY(!c.requestImage(b["cover"].toString(), &z, {}).isNull());
        QVERIFY(c.requestImage(b["cover"].toString() + "/grey", &z, {}).isGrayscale());
        QVERIFY(c.requestImage("../../books/x", &z, {}).isNull());
    }
    void brokenBookKeepsItsName() {
        Shelf s(src); QFile f(s.d.filePath("books/not_a_book.epub")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("junk"); f.close();
        s.lib->rescan(); s.wait();
        QCOMPARE(s.lib->book("not_a_book.epub")["title"].toString(), "not a book");
        Book b(s.lib.get()); b.setView(600, 800); b.open("not_a_book.epub");
        QTRY_VERIFY_WITH_TIMEOUT(!b.error().isEmpty(), 5000);
    }
    void newBooksAppear() {
        Shelf s(src); QFile::copy(src, s.d.filePath("books/second.epub"));
        QTRY_COMPARE_WITH_TIMEOUT(s.lib->books().size(), 2, 15000);
    }
    void deletesOnlyItsOwnBooks() {
        Shelf s(src); QFile f(s.d.filePath("precious.epub")); QVERIFY(f.open(QIODevice::WriteOnly)); f.close();
        QVERIFY(!s.lib->remove("../precious.epub")); QVERIFY(f.exists());
        s.lib->setPlace("Classics/moby.epub", {3, 0.5}, 0.2);
        QVERIFY(s.lib->remove("Classics/moby.epub")); QVERIFY(!QFile::exists(s.d.filePath("books/Classics/moby.epub")));
        QCOMPARE(s.lib->place("Classics/moby.epub").chapter, 3);
    }
    void visitsKeepYourPlace() {
        Shelf s(src); Library &l = *s.lib; const QString id = "Classics/moby.epub"; l.setPlace(id, {8, 0.5}, 0.3);
        Book b(s.lib.get()); b.setStyle("literata", 44, Qt::black, Qt::white); b.setView(1200, 1920); const auto at = [&](int ch) { return !b.image().isNull() && b.loc().ch == ch; };
        b.visit(id, 6, 0.4); QTRY_VERIFY_WITH_TIMEOUT(at(6), 10000); QVERIFY(b.visiting()); const double in = double(b.loc().pg) / b.chapterPages(); QVERIFY(qAbs(in - 0.4) < 0.2); b.turn(1); QTest::qWait(500);
        QCOMPARE(l.place(id).chapter, 8); QCOMPARE(l.place(id).anchor, 0.5); b.settle(true); QTRY_VERIFY_WITH_TIMEOUT(at(8), 10000); QVERIFY(!b.visiting()); QCOMPARE(l.place(id).chapter, 8);
        b.visit(id, 6, 0); QTRY_VERIFY_WITH_TIMEOUT(at(6), 10000); const int pg = b.loc().pg; b.pick(300, 900, 600, 1000); QTRY_VERIFY_WITH_TIMEOUT(!b.pickedText().isEmpty(), 5000);
        const auto spot = b.spot(); QCOMPARE(spot["book"].toString(), id); QCOMPARE(int(spot["within"].toDouble() * b.chapterPages() + 1e-6), pg); QCOMPARE(spot["chapter"].toInt(), 6);
        b.settle(false); QCOMPARE(l.place(id).chapter, 6); b.close(); b.open(id); QVERIFY(!b.visiting()); QTRY_VERIFY_WITH_TIMEOUT(at(6), 10000);
    }
    void shelves() { // a book keeps everything known about it wherever it goes
        Shelf s(src); Library &l = *s.lib; const QString id = "Classics/moby.epub"; l.setPlace(id, {3, 0.5}, 0.2);
        QSignalSpy moving(&l, &Library::moving), moved(&l, &Library::moved);
        QVERIFY(l.addShelf("Sea: stories")); QVERIFY(!l.addShelf("Sea: stories")); QVERIFY(!l.addShelf("  ")); QVERIFY(QDir(s.d.filePath("books/Sea stories")).exists());
        const auto count = [&](const QString &n) { for (const auto &v : l.shelves()) if (v.toMap()["name"] == n) return v.toMap()["count"].toInt(); return -1; };
        QCOMPARE(count("Sea stories"), 0); s.wait(); QCOMPARE(count("Sea stories"), 0); // an empty one stays in the list
        QVERIFY(!l.moveTo(id, "Nowhere")); QVERIFY(!l.moveTo("../x", "Classics"));
        QVERIFY(l.moveTo(id, "Sea stories")); QCOMPARE(moving.size(), 1); QCOMPARE(moved.takeFirst()[1].toString(), "Sea stories/moby.epub");
        QVERIFY(QFile::exists(s.d.filePath("books/Sea stories/moby.epub"))); QCOMPARE(l.place("Sea stories/moby.epub").chapter, 3); QCOMPARE(count("Classics"), 0);
        QVERIFY(l.renameShelf("Sea stories", "Whales")); QVERIFY(!l.renameShelf("Whales", "Classics")); QCOMPARE(l.place("Whales/moby.epub").chapter, 3); QVERIFY(l.book("Whales/moby.epub")["shelf"] == "Whales");
        QFile::copy(src, s.d.filePath("books/moby.epub")); l.rescan(); s.wait(); // a loose one with the same name
        QVERIFY(l.removeShelf("Whales")); QVERIFY(!QDir(s.d.filePath("books/Whales")).exists()); QVERIFY(QFile::exists(s.d.filePath("books/moby.epub"))); QCOMPARE(l.place("moby (2).epub").chapter, 3);
        QFile f(s.d.filePath("books/Classics/mine.txt")); QVERIFY(f.open(QIODevice::WriteOnly)); f.close();
        QVERIFY(!l.removeShelf("Classics")); QVERIFY(f.exists()); // never takes other files with it
        // a shelf's picture: one of its books, or a file
        const auto cover = [&](const QString &n) { for (const auto &v : l.shelves()) if (v.toMap()["name"] == n) return v.toMap()["cover"].toString(); return QString("?"); };
        QVERIFY(l.addShelf("Art")); s.wait(); QVERIFY(l.moveTo("moby (2).epub", "Art")); QCOMPARE(cover("Art"), ""); l.setShelfCover("Art", "Art/moby (2).epub"); const QString key = cover("Art"); QCOMPARE(key.size(), 40);
        s.wait(); QVERIFY(l.renameShelf("Art", "Seas")); QVERIFY(!cover("Seas").isEmpty()); QVERIFY(l.moveTo("Seas/moby (2).epub", "Classics")); QCOMPARE(cover("Seas"), ""); // it left
        QImage big(900, 1200, QImage::Format_RGB32); big.fill(Qt::red); const QString pic = s.d.filePath("p.png"); QVERIFY(big.save(pic));
        QVERIFY(!l.setShelfPicture("Seas", s.d.filePath("books/Classics/mine.txt")).isEmpty()); QVERIFY(!l.setShelfPicture("Seas", "/nowhere.png").isEmpty()); QCOMPARE(l.setShelfPicture("Seas", pic), "");
        Covers c(s.d.filePath("cache"), s.d.filePath("data")); QSize z; QVERIFY(QFile::remove(pic)); QCOMPARE(c.requestImage(cover("Seas") + "/grey", &z, {}).size(), QSize(288, 384)); QVERIFY(c.requestImage("shelf-../../p", &z, {}).isNull());
        QVERIFY(l.removeShelf("Seas")); QVERIFY(QDir(s.d.filePath("data/shelves")).isEmpty()); s.wait(); QVERIFY(l.moveTo("Classics/moby (2).epub", ""));
        l.save(); s.wait(); QCOMPARE(l.book("moby (2).epub")["progress"].toDouble(), 0.2);
    }
    void damagedPlacesFileIsSetAside() {
        Shelf s(src); s.lib.reset(); QFile f(s.d.filePath("data/library.json")); QVERIFY(f.open(QIODevice::WriteOnly)); f.write("{\"a\": tru"); f.close();
        s.start(); QCOMPARE(s.lib->books().size(), 1); QVERIFY(QFile::exists(s.d.filePath("data/library.json.damaged")));
    }
    void readsAndRemembers() {
        Shelf s(src); const QString id = "Classics/moby.epub"; Loc at; double p;
        {
            Book b(s.lib.get()); QSignalSpy img(&b, &Book::imageReady);
            b.setStyle("literata", 44, Qt::black, Qt::white); b.setView(1200, 1920); b.open(id);
            QTRY_VERIFY_WITH_TIMEOUT(!b.image().isNull(), 10000); QCOMPARE(b.image().size(), QSize(1200, 1920));
            const int n = img.count(); for (int i = 0; i < 30; i++) b.turn(1);
            QTRY_COMPARE_WITH_TIMEOUT(img.count(), n + 30, 20000);
            QVERIFY(dark(b.image())); at = b.loc(); QVERIFY(at.ch > 0 || at.pg > 0);
            b.turn(1); b.turn(-1); QTRY_COMPARE(img.count(), n + 32); QCOMPARE(b.loc(), at); // there and back
            QTRY_VERIFY_WITH_TIMEOUT(!b.counts().empty(), 60000);
            QVERIFY2(b.pageText().contains(QRegularExpression("^Page \\d+ of \\d{3,}$")), qPrintable(b.pageText())); p = b.progress(); QVERIFY(p > 0 && p < 0.5);
            // Rotate and resize many times: the place must not creep.
            for (int i = 0; i < 4; i++) { b.setView(1920, 1200); b.setStyle("own", 60, Qt::white, Qt::black); b.setView(1200, 1920); b.setStyle("literata", 44, Qt::black, Qt::white); }
            QTRY_VERIFY_WITH_TIMEOUT(b.image().size() == QSize(1200, 1920) && b.loc() == at, 10000);
            QTRY_VERIFY(qFuzzyCompare(b.progress(), p));
        }
        s.start(); // as after logging out and in
        Book b(s.lib.get()); b.setStyle("literata", 44, Qt::black, Qt::white); b.setView(1200, 1920); b.open(id);
        QTRY_VERIFY_WITH_TIMEOUT(!b.image().isNull(), 10000); QCOMPARE(b.loc(), at); QVERIFY(!b.counts().empty());
        b.seek(1); QTRY_VERIFY_WITH_TIMEOUT(b.progress() > 0.999, 10000);
        const Loc end = b.loc(); b.turn(1); QTest::qWait(300); QCOMPARE(b.loc(), end);
        b.seek(0); QTRY_COMPARE_WITH_TIMEOUT(b.loc(), (Loc{0, 0}), 10000); b.turn(-1); QTest::qWait(300); QCOMPARE(b.loc(), (Loc{0, 0}));
        b.seek(0.5); QTRY_VERIFY_WITH_TIMEOUT(b.progress() > 0.45, 10000);
        QSignalSpy told(s.lib.get(), &Library::changed); b.close(); QCOMPARE(told.count(), 1); // the library shows the new place
        QVERIFY(QStringList({"49%", "50%"}).contains(s.lib->book(id)["tag"].toString()));
    }
    // Prints how long things take, deep in the book. Worth reading on the tablet, not on a PC.
    void speed() {
        Shelf s(src); const QString id = "Classics/moby.epub";
        Book b(s.lib.get()); QSignalSpy img(&b, &Book::imageReady);
        const auto timed = [&](auto f) { const int n = img.count(); QElapsedTimer t; t.start(); f(); while (img.count() == n && t.elapsed() < 20000) QTest::qWait(1); return t.elapsed(); };
        b.setStyle("literata", 44, Qt::black, Qt::white); b.setView(1200, 1920);
        s.lib->setPlace(id, {5, 0.5}, 0);
        const auto open = timed([&] { b.open(id); }); // the first signal clears the old page
        QTRY_VERIFY_WITH_TIMEOUT(!b.image().isNull(), 20000);
        QElapsedTimer t; t.start(); QTRY_VERIFY_WITH_TIMEOUT(!b.counts().empty(), 60000); const auto count = t.elapsed();
        QList<qint64> turns; for (int i = 0; i < 40; i++) { QTest::qWait(150); turns << timed([&] { b.turn(1); }); }
        std::sort(turns.begin(), turns.end());
        const auto size = timed([&] { b.setStyle("literata", 48, Qt::black, Qt::white); }), theme = timed([&] { b.setStyle("literata", 48, Qt::white, Qt::black); });
        const auto shape = timed([&] { b.setView(1920, 1200); }); QTest::qWait(500); const auto jump = timed([&] { b.seek(0.8); });
        qInfo("open %lld, count %lld, turn median %lld worst %lld, text size %lld, theme %lld, rotate %lld, jump %lld ms",
              open, count, turns[20], turns.last(), size, theme, shape, jump);
        QVERIFY(turns[20] < 100);
    }
    void readsThemeFiles() {
        QString why;
        const QByteArray old = "scheme: \"Old Style\"\nauthor: 'x'\nbase00: \"ffffff\"\nbase01: \"eeeeee\"\nbase02: \"cccccc\" # rule\nbase04: \"999999\"\nbase05: \"111111\"\nbase0D: \"0000ff\"\n";
        const auto t = readBase16(old); const auto c = t["c"].toStringList();
        QCOMPARE(t["name"].toString(), "Old Style"); QCOMPARE(c.size(), 7); QCOMPARE(c[0], "#ffffff"); QCOMPARE(c[2], "#111111"); QCOMPARE(c[6], "#0000ff");
        QCOMPARE(c[3], "#555555"); // too faint, so moved towards the text colour
        QVERIFY(readBase16(QByteArray(old).replace("111111", "eeeeee"), &why).isEmpty()); QVERIFY(why.contains("faint"));
        QVERIFY(readBase16("name: x\nservices:\n  - a", &why).isEmpty()); QVERIFY(readBase16(QByteArray(4096, char(0xff))).isEmpty());
        QTemporaryDir d; Styles s(share, d.path(), {});
        QCOMPARE(s.themes().size(), QDir(share + "/themes").entryList({"*.yaml"}).size()); QVERIFY(s.themes().size() >= 6);
    }
    void addsFontsAndThemes() {
        QTemporaryDir d; QDir(d.path()).mkpath("look/more"); const QString look = d.filePath("look"), src = "/usr/share/fonts/adobe-source-serif/SourceSerif4Caption-";
        for (const char *s : {"Regular", "Bold", "Semibold", "Light"}) QVERIFY(QFile::copy(src + s + ".otf", look + "/more/" + s + ".otf"));
        QVERIFY(QFile::copy(share + "/fonts/literata-Regular.font", look + "/dup.ttf"));
        const auto write = [&](const char *n, const QByteArray &b) { QFile f(look + "/" + n); QVERIFY(f.open(QIODevice::WriteOnly)); f.write(b); };
        write("broken.ttf", "junk"); write("compose.yaml", "services: x\n");
        write("mine.yml", "name: \"../../My Theme\"\nbase00: \"000000\"\nbase01: \"111111\"\nbase02: \"222222\"\nbase04: \"aaaaaa\"\nbase05: \"ffffff\"\nbase0D: \"00ffff\"\n");
        Styles s(share, d.filePath("data"), {look}); const auto n = s.fonts().size(); QCOMPARE(n, 7);
        const auto pick = [&](const QString &kind, const QString &part) { for (const auto &v : s.files(kind)) if (v.toMap()["name"].toString().contains(part)) return v.toMap(); return QVariantMap(); };
        QVERIFY(pick("font", "Literata")["have"].toBool());
        const auto f = pick("font", "Caption"); QVERIFY(!f.isEmpty());
        QVERIFY(s.add("font", f["name"].toString(), f["files"].toStringList())); QVERIFY(!s.add("font", f["name"].toString(), f["files"].toStringList()));
        const QString id = s.fonts().last().toMap()["id"].toString(), base = d.filePath("data/fonts/") + id;
        const auto same = [](const QString &a, const QString &b) { QFile x(a), y(b); return x.open(QIODevice::ReadOnly) && y.open(QIODevice::ReadOnly) && x.readAll() == y.readAll(); };
        QVERIFY(same(base + "-Regular.font", src + "Regular.otf")); QVERIFY(same(base + "-Bold.font", src + "Bold.otf")); // not Light or Semibold
        const auto t = pick("theme", "My Theme"); QVERIFY(s.add("theme", t["name"].toString(), t["files"].toStringList()));
        QVERIFY(QFile::exists(d.filePath("data/themes/my-theme.yaml")));
        QVERIFY(!pick("theme", "compose")["why"].toString().isEmpty()); QVERIFY(!s.add("theme", "compose", {look + "/compose.yaml"}));
        Styles again(share, d.filePath("data"), {}); QCOMPARE(again.fonts().size(), n + 1); QCOMPARE(again.themes(), s.themes());
        Engine::setFontDirs({share + "/fonts", d.filePath("data/fonts")}); Layout l; l.path = this->src; l.size = {1200, 1920}; QList<QImage> seen;
        for (const QString x : {id, QString("literata"), QString("no-such-font")}) { Engine e; l.font = x; e.open(l); const QImage i = e.draw({6, 0}); QVERIFY(dark(i)); QVERIFY(!seen.contains(i)); seen << i; }
    }
    void eachFontAndThemeDraws() {
        Layout l; l.path = src; l.size = {1200, 1920}; QList<QImage> seen;
        for (const QString f : {"literata", "sourceserif", "atkinson", "own", "merriweather", "bitter", "ebgaramond"}) {
            Engine e; l.font = f; e.open(l); int ch = qMin(6, e.chapters() - 1); const QImage i = e.draw({ch, 0});
            QVERIFY2(dark(i), qPrintable(f)); QVERIFY2(!seen.contains(i), qPrintable(f + " looks like another font")); seen << i;
        }
        l.font = "literata"; l.ink = 0xffc0caf5; l.paper = 0xff1a1b26; Engine e; e.open(l);
        QCOMPARE(e.draw({qMin(6, e.chapters() - 1), 0}).pixel(2, 2), 0xff1a1b26u);
    }
};
QTEST_MAIN(TestReader)
#include "tst_reader.moc"
