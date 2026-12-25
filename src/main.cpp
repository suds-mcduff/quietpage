// SPDX-License-Identifier: AGPL-3.0-or-later
#include "book.h"
#include "clock.h"
#include "devices.h"
#include "drawings.h"
#include "library.h"
#include "lock.h"
#include "memos.h"
#include "notes.h"
#include "permit.h"
#include "player.h"
#include "sources.h"
#include "styles.h"
#include "tablet.h"
#include <QCommandLineParser>
#include <QDir>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QSocketNotifier>
#include <QStandardPaths>
#include <QWindow>
#include <csignal>
#include <unistd.h>

static int wire[2];

int main(int argc, char **argv) {
    qunsetenv("QT_IM_MODULE"); // the app has its own on-screen keyboard
    QGuiApplication app(argc, argv);
    app.setApplicationVersion(VERSION); app.setApplicationName("quietpage"); app.setOrganizationName("quietpage"); app.setDesktopFileName("quietpage");
    QCommandLineParser args;
    args.addOptions({{"books", "Books folder.", "dir", QDir::homePath() + "/Books"},
                     {"share", "Folder with the built-in fonts and themes.", "dir", app.applicationDirPath() + "/../share/quietpage"},
                     {"full-screen", "Fill the screen."},
                     {"login-session", "Be the whole login session: full screen, and in charge of the lock, the screen, rotation and power."},
                     {"rotation", "In a session: degrees to add when the screen turns the wrong way.", "degrees", "0"}});
    args.addHelpOption(); args.addVersionOption(); args.process(app);
    const QString share = QDir(args.value("share")).absolutePath(), books = args.value("books"), data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/quietpage", cache = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation) + "/quietpage";
    Engine::setFontDirs({share + "/fonts", data + "/fonts"});
    Styles styles(share, data, {QStandardPaths::writableLocation(QStandardPaths::DownloadLocation), books});

    Library lib(books, data, cache);
    Book book(&lib);
    bool ok; const int turned = args.value("rotation").toInt(&ok); if (!ok || turned % 90) { qCritical("--rotation takes 0, 90, 180 or 270"); return 2; }
    Tablet tablet(args.isSet("login-session"), turned);
    Sources sources(&lib, data, cache);
    Player player(&lib, &sources);
    Devices devices;
    Notes notes(QDir::homePath() + "/Notes");
    Drawings drawings(QDir::homePath() + "/Drawings", share, cache);
    Memos memos(QDir::homePath() + "/Memos");
    QObject::connect(&memos, &Memos::renamed, &notes, &Notes::relink);
    Clock clock;
    Permit permit; if (tablet.session()) permit.start();
    Lock lock;
    QObject::connect(&book, &Book::placeLeft, &sources, &Sources::leftOff);
    QObject::connect(&lib, &Library::moving, &player, [&](const QString &id) { if (player.book()["id"] == id) player.close(); if (book.id() == id) book.close(); });
    QObject::connect(&lib, &Library::moved, &sources, &Sources::moved);
    QObject::connect(&tablet, &Tablet::volumeKey, &devices, [&](int by) { devices.step(by); });
    // A closing session sends SIGTERM: leave through the normal exit, so your place is saved.
    // The power and volume buttons come as signals: the compositor sends them, because another program may have the keyboard.
    if (pipe(wire)) return 1;
    for (int s : {SIGTERM, SIGINT, SIGHUP, SIGUSR1, SIGRTMIN + 1, SIGRTMIN + 2}) std::signal(s, [](int s) { const char c = char(s); if (write(wire[1], &c, 1) < 0) _exit(1); });
    QSocketNotifier told(wire[0], QSocketNotifier::Read);
    QObject::connect(&told, &QSocketNotifier::activated, &app, [&] { char c; if (read(wire[0], &c, 1) != 1) return; if (c == SIGUSR1) tablet.press(); else if (c > SIGRTMIN) emit tablet.volumeKey(c == SIGRTMIN + 1 ? 5 : -5); else app.quit(); });

    qmlRegisterSingletonInstance("Backend", 1, 0, "Lib", &lib);
    qmlRegisterSingletonInstance("Backend", 1, 0, "Open", &book);
    qmlRegisterSingletonInstance("Backend", 1, 0, "Tablet", &tablet);
    qmlRegisterSingletonInstance("Backend", 1, 0, "Styles", &styles);
    qmlRegisterSingletonInstance("Backend", 1, 0, "Sources", &sources);
    qmlRegisterSingletonInstance("Backend", 1, 0, "Player", &player);
    qmlRegisterSingletonInstance("Backend", 1, 0, "Devices", &devices);
    qmlRegisterSingletonInstance("Backend", 1, 0, "Notes", &notes);
    qmlRegisterSingletonInstance("Backend", 1, 0, "Drawings", &drawings);
    qmlRegisterSingletonInstance("Backend", 1, 0, "Lock", &lock);
    qmlRegisterSingletonInstance("Backend", 1, 0, "Memos", &memos);
    qmlRegisterSingletonInstance("Backend", 1, 0, "Clock", &clock);
    qmlRegisterSingletonInstance("Backend", 1, 0, "Permit", &permit);
    qmlRegisterType<PageItem>("Backend", 1, 0, "PageItem");
    int rc;
    {
        QQmlApplicationEngine qml;
        qml.addImageProvider("covers", new Covers(cache, data));
        QObject::connect(&qml, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
        qml.loadFromModule("ReaderUi", "Main");
        if ((args.isSet("full-screen") || tablet.session()) && !qml.rootObjects().isEmpty()) qobject_cast<QWindow *>(qml.rootObjects().first())->showFullScreen();
        rc = app.exec();
        book.close(); // so a server hears where you stopped
    }
    return rc;
}
