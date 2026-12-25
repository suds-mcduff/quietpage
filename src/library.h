// SPDX-License-Identifier: AGPL-3.0-or-later
// The books in one folder: finds them, reads their titles and covers, remembers your place.
#pragma once
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QFileSystemWatcher>
#include <QImage>
#include <QObject>
#include <QQuickImageProvider>
#include <QRegularExpression>
#include <QTimer>
#include <QVariantMap>
#include <atomic>
#include <functional>
#include <thread>
#include <vector>

QJsonObject readJson(const QString &path);
bool writeJson(const QString &path, const QJsonObject &o, bool secret = false); // secret: only you can read it
inline const QString audiobookNote = QStringLiteral(".audiobook.json");         // marks a folder as one audiobook

struct Place { int chapter = 0; double anchor = 0; };

struct Info { QString title, author, language, date; QImage cover; double duration = 0; QJsonArray files, chapters; };
double audioLength(const QString &path); // seconds; takes a moment
Info readInfo(const QString &path); // never throws; an unreadable book keeps its file name as title

class Library : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList books READ books NOTIFY changed)     // most recently opened first
    Q_PROPERTY(QVariantList shelves READ shelves NOTIFY changed) // the folders inside the books folder
    Q_PROPERTY(bool scanning READ scanning NOTIFY changed)
    Q_PROPERTY(QString folder READ folder CONSTANT)
public:
    Library(const QString &books, const QString &data, const QString &cache, QObject *parent = nullptr);
    ~Library() override;
    QVariantList books() const;
    QVariantList shelves() const;
    bool scanning() const { return m_busy; }
    QString folder() const { return m_books; }
    Q_INVOKABLE QVariantMap book(const QString &id) const; // empty if there is no such book
    Q_INVOKABLE bool remove(const QString &id);            // deletes the file, keeps your place
    // A shelf is a folder. Moving a book keeps your place in it.
    Q_INVOKABLE bool addShelf(const QString &name);
    Q_INVOKABLE bool renameShelf(const QString &shelf, const QString &name);
    Q_INVOKABLE bool removeShelf(const QString &shelf);              // its books go back to "Not on a shelf"; false if other files are left in it
    Q_INVOKABLE bool moveTo(const QString &id, const QString &shelf); // empty: off its shelf
    Q_INVOKABLE void setShelfCover(const QString &shelf, const QString &id);         // a book on it; empty: none
    Q_INVOKABLE QString setShelfPicture(const QString &shelf, const QString &file); // what is wrong, or empty. A small copy is kept
    Q_INVOKABLE QVariantList pictures() const;                                      // {name, note, path} to choose from
    Q_INVOKABLE QVariantMap storage() const;
    Q_INVOKABLE void rescan();
    QString path(const QString &id) const { return m_books + "/" + id; }

    static bool reads(const QString &file, bool audio);
    struct Heard { double position = 0; qint64 at = 0; };
    Heard heard(const QString &id) const;
    void setHeard(const QString &id, double position, qint64 at, double progress);

    Place place(const QString &id) const;
    void setPlace(const QString &id, Place p, double progress, bool read = true); // read: you turned a page, it wasn't only redrawn
    qint64 readAt(const QString &id) const { return qint64(m_state[id].toObject()["at"].toDouble()); }
    void touch(const QString &id);
    std::vector<int> counts(const QString &id, const QString &layout) const;
    void setCounts(const QString &id, const QString &layout, const std::vector<int> &n);
    Q_INVOKABLE void save();
signals:
    void changed();
    void moving(const QString &id); // about to: let go of it
    void moved(const QString &id, const QString &to);

private:
    void found(const QVariantList &list, const QStringList &folders);
    void renamed(const QString &id, const QString &to);
    QStringList m_shelves;
    void dress(const QString &shelf, const QJsonObject &with);
    QJsonObject m_dress; // shelf -> {book} or {picture}
    void edit(const QString &id, const std::function<void(QJsonObject &)> &f);
    QString m_books, m_file, m_cache, m_data;
    QHash<QString, QVariantMap> m_all;
    QJsonObject m_state; // id -> {chapter, anchor, progress, opened, counts}
    bool m_dirty = false, m_again = false;
    std::atomic<bool> m_busy{false}, m_quit{false};
    QTimer m_later, m_settle;
    QFileSystemWatcher m_watch;
    std::thread m_scan;
};

class Covers : public QQuickImageProvider { // image://covers/<key> or shelf-<key>, and with /grey
public:
    Covers(const QString &cache, const QString &data) : QQuickImageProvider(Image), m_cache(cache), m_data(data) {}
    QImage requestImage(const QString &id, QSize *size, const QSize &want) override;
private:
    QString m_cache, m_data;
};
