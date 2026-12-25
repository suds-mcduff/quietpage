// SPDX-License-Identifier: AGPL-3.0-or-later
// The open book: turns pages, keeps your place, and counts pages in the background.
#pragma once
#include "engine.h"
#include <QObject>
#include <QQuickItem>
#include <QTimer>
#include <QVariant>
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <thread>

class Library;

class Book : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString id READ id NOTIFY opened)
    Q_PROPERTY(QString title READ title NOTIFY opened)
    Q_PROPERTY(QString pageText READ pageText NOTIFY moved)
    Q_PROPERTY(double progress READ progress NOTIFY moved)
    Q_PROPERTY(QString error READ error NOTIFY moved)
    Q_PROPERTY(QString pickedText READ pickedText NOTIFY pickedChanged) // words you held a finger on
    Q_PROPERTY(bool visiting READ visiting NOTIFY visitingChanged) // looking at a note's page: your place stays where it was
    Q_PROPERTY(QVariantList pickedRects READ pickedRects NOTIFY pickedChanged)
public:
    explicit Book(Library *lib);
    ~Book() override;
    QString id() const { return m_id; }
    QString title() const { return m_title; }
    QString pageText() const;
    double progress() const;
    QString error() const { return m_error; }
    Loc loc() const { return m_at; }
    int chapterPages() const { return m_of; }
    const std::vector<int> &counts() const { return m_counts; }
    QImage image() const { return m_image; }

    Q_INVOKABLE void open(const QString &id);
    Q_INVOKABLE void close();
    Q_INVOKABLE void visit(const QString &id, int chapter, double within);
    Q_INVOKABLE void settle(bool back); // ends a visit: back to your place, or read on from here
    Q_INVOKABLE QVariantMap spot() const; // where the picked words are, or this page: book, title, chapter, within
    bool visiting() const { return m_visit; }
    Q_INVOKABLE void turn(int by);
    Q_INVOKABLE void seek(double fraction, int within = -1); // within: a chapter to stay in
    Q_INVOKABLE void goTo(double fraction, int chapter, int page); // a place from a server; -1 for what it didn't say
    Q_INVOKABLE void pick(double x1, double y1, double x2, double y2); // screen pixels on the page
    Q_INVOKABLE void unpick();
    QString pickedText() const { return m_picked.text; }
    QVariantList pickedRects() const;
    Q_INVOKABLE void setView(int w, int h);                                                  // screen pixels
    Q_INVOKABLE void setStyle(const QString &font, int px, const QColor &ink, const QColor &paper);
signals:
    void opened();
    void moved();
    void imageReady();
    void pickedChanged();
    void visitingChanged();
    void placeLeft(const QString &id, double progress, int chapter, int page, bool fixed); // you read on: the servers may want to know

private:
    using Job = std::function<void(Engine &)>;
    void work();
    void count();
    void post(Job j);
    void reload();              // same place, new look or shape
    void show(Engine &e, Loc at, bool keepAnchor);
    void arrived(quint64 gen, QImage img, Loc at, int of, int chapters, double anchor, bool turned, bool fixed);
    void tellPlace();
    int pagesBefore(int ch) const;

    Library *m_lib;
    // GUI thread
    QString m_id, m_title, m_error;
    Layout m_l;
    Loc m_at;
    int m_of = 1, m_chapters = 1;
    double m_anchor = 0;        // how far into the chapter the reader chose to be, 0..1
    std::vector<int> m_counts;  // pages per chapter, once known
    QImage m_image;
    std::atomic<quint64> m_gen{0}, m_pick{0};
    Picked m_picked;
    double m_goal = -1; int m_goalCh = -1; // where to go once the pages are counted, and the chapter it must be in
    bool m_fixed = false, m_untold = false, m_visit = false;
    int m_homeCh = 0; double m_home = 0; // your place, during a visit
    QTimer m_tell;
    // page thread
    std::mutex m_mx;
    std::condition_variable m_cv;
    std::deque<Job> m_jobs;
    bool m_quit = false;
    Loc m_cur; double m_curAnchor = 0; quint64 m_curGen = 0; bool m_ok = false;
    std::map<Loc, QImage> m_cache;
    // counting thread
    std::condition_variable m_countCv;
    Layout m_countL; std::atomic<quint64> m_countGen{0}; quint64 m_countDone = 0;
    std::thread m_pages, m_counter;
};

class PageItem : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(Book *book READ book WRITE setBook NOTIFY bookChanged)
public:
    PageItem() { setFlag(ItemHasContents); }
    Book *book() const { return m_book; }
    void setBook(Book *b);
signals:
    void bookChanged();
protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
private:
    Book *m_book = nullptr;
    bool m_dirty = true;
};
