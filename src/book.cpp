// SPDX-License-Identifier: AGPL-3.0-or-later
#include "book.h"
#include "library.h"
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <sys/resource.h>

Book::Book(Library *lib) : m_lib(lib), m_pages([this] { work(); }), m_counter([this] { count(); }) {
    m_tell.setInterval(60000); connect(&m_tell, &QTimer::timeout, this, &Book::tellPlace);
}
Book::~Book() {
    { std::lock_guard l(m_mx); m_quit = true; m_countGen++; }
    m_cv.notify_all(); m_countCv.notify_all();
    m_pages.join(); m_counter.join();
}

// ---- GUI thread

void Book::open(const QString &id) {
    const QVariantMap b = m_lib->book(id);
    if (b.isEmpty()) return;
    if (!m_id.isEmpty()) close();
    m_goal = -1; m_untold = m_visit = false; m_tell.start(); emit visitingChanged();
    m_id = id; m_title = b["title"].toString(); m_error.clear(); m_image = {};
    m_l.path = m_lib->path(id);
    const Place p = m_lib->place(id);
    m_at = {p.chapter, 0}; m_of = 1; m_chapters = 1; m_anchor = p.anchor;
    m_lib->touch(id);
    emit opened(); emit imageReady(); emit moved();
    reload();
}
void Book::close() {
    if (m_id.isEmpty()) return;
    tellPlace(); m_tell.stop(); unpick();
    m_id.clear(); m_image = {}; m_gen++; m_countGen++;
    post([this](Engine &) { m_ok = false; m_cache.clear(); });
    emit opened(); emit imageReady(); emit m_lib->changed(); // the library shows how far you got
}
void Book::visit(const QString &id, int chapter, double within) {
    if (id != m_id) open(id);
    if (id != m_id) return;
    if (!m_visit) { m_homeCh = m_at.ch; m_home = m_anchor; m_visit = true; emit visitingChanged(); }
    m_goal = -1; unpick(); m_at = {chapter, 0}; m_anchor = qBound(0.0, within, 0.9999); reload();
}
void Book::settle(bool back) {
    if (!std::exchange(m_visit, false)) return;
    emit visitingChanged();
    if (back) { m_goal = -1; unpick(); m_at = {m_homeCh, 0}; m_anchor = m_home; reload(); }
    else { m_untold = true; m_lib->setPlace(m_id, {m_at.ch, m_anchor}, progress()); }
}
QVariantMap Book::spot() const {
    double page = m_at.pg;
    if (!m_picked.rects.isEmpty()) { const QRectF r = m_picked.rects.first(); page += (m_l.spread() == 2 && r.x() >= m_l.size.width() / 2 ? 1 : 0) + qBound(0.0, r.y() / m_l.size.height(), 0.99); }
    return {{"book", m_id}, {"title", m_title}, {"chapter", m_at.ch}, {"within", page / qMax(1, m_of)}};
}
void Book::setView(int w, int h) {
    if (w < 200 || h < 200 || QSize(w, h) == m_l.size) return;
    m_l.size = {w, h};
    reload();
}
void Book::setStyle(const QString &font, int px, const QColor &ink, const QColor &paper) {
    if (font == m_l.font && px == m_l.px && ink.rgb() == m_l.ink && paper.rgb() == m_l.paper) return;
    m_l.font = font; m_l.px = px; m_l.ink = ink.rgb(); m_l.paper = paper.rgb();
    reload();
}
void Book::reload() {
    if (m_id.isEmpty() || m_l.size.isEmpty()) return;
    const quint64 gen = ++m_gen;
    m_counts = m_lib->counts(m_id, m_l.key());
    post([this, gen, l = m_l, ch = m_at.ch, anchor = m_anchor](Engine &e) {
        if (gen != m_gen) return; // a newer look is already waiting
        m_curGen = gen; m_cache.clear(); m_ok = false;
        e.open(l);
        m_ok = true; m_curAnchor = anchor;
        const int c = qBound(0, ch, e.chapters() - 1), of = qMax(1, e.pagesIn(c));
        show(e, {c, qMin(int(anchor * of + 1e-6), of - 1)}, true);
    });
    if (m_counts.empty()) {
        { std::lock_guard l(m_mx); m_countL = m_l; m_countGen = gen; }
        m_countCv.notify_one();
    }
}
void Book::tellPlace() { if (std::exchange(m_untold, false)) emit placeLeft(m_id, progress(), m_at.ch, m_at.pg, m_fixed); }
QVariantList Book::pickedRects() const { QVariantList l; for (const QRectF &r : m_picked.rects) l << r; return l; }
void Book::unpick() { m_pick++; if (m_picked.rects.isEmpty()) return; m_picked = {}; emit pickedChanged(); }
void Book::pick(double x1, double y1, double x2, double y2) {
    post([=, this, n = ++m_pick](Engine &e) {
        if (!m_ok || n != m_pick) return; // the finger has moved on already
        const Picked p = e.pick(m_cur, {x1, y1}, {x2, y2});
        QMetaObject::invokeMethod(this, [this, p, n] { if (n != m_pick) return; m_picked = p; emit pickedChanged(); });
    });
}
void Book::goTo(double f, int ch, int page) {
    if (page < 0 && !m_counts.empty()) return seek(f, ch);
    if (page < 0) { m_goal = f; m_goalCh = ch; } // the right chapter now, the right page when they are counted
    if (page < 0 && ch < 0) return seek(f);
    post([this, ch, page](Engine &e) { if (m_ok) show(e, {qBound(0, ch, e.chapters() - 1), qMax(0, page)}, false); });
}
void Book::turn(int by) {
    m_goal = -1; unpick();
    post([this, by](Engine &e) {
        if (!m_ok) return;
        const int n = e.layout().spread();
        Loc at = m_cur;
        at.pg += by * n;
        if (at.pg >= e.pagesIn(at.ch)) { if (++at.ch >= e.chapters()) return; at.pg = 0; }
        else if (at.pg < 0) { if (--at.ch < 0) return; at.pg = qMax(0, e.pagesIn(at.ch) - 1); }
        show(e, at, false);
    });
}
void Book::seek(double f, int within) {
    f = qBound(0.0, f, 1.0); unpick();
    int ch = 0; double anchor = 0;
    if (!m_counts.empty()) {
        const int total = pagesBefore(int(m_counts.size()));
        int page = qMin(int(f * total), total - 1);
        if (within >= 0 && within < int(m_counts.size())) page = qBound(pagesBefore(within), page, qMax(pagesBefore(within), pagesBefore(within + 1) - 1));
        while (ch + 1 < int(m_counts.size()) && page >= m_counts[ch]) page -= m_counts[ch++];
        anchor = double(page) / qMax(1, m_counts[ch]);
    } else {
        const double x = f * m_chapters; ch = qMin(int(x), m_chapters - 1); anchor = qMin(x - ch, 0.999);
    }
    post([this, ch, anchor](Engine &e) {
        if (!m_ok || ch >= e.chapters()) return;
        const int of = qMax(1, e.pagesIn(ch));
        show(e, {ch, qMin(int(anchor * of + 1e-6), of - 1)}, false);
    });
}
void Book::arrived(quint64 gen, QImage img, Loc at, int of, int chapters, double anchor, bool turned, bool fixed) {
    if (gen != m_gen) return;
    m_image = img; m_at = at; m_of = of; m_chapters = chapters; m_anchor = anchor; m_fixed = fixed;
    if (!m_visit) { m_untold |= turned; m_lib->setPlace(m_id, {at.ch, anchor}, progress(), turned); }
    emit imageReady(); emit moved();
}
int Book::pagesBefore(int ch) const {
    int n = 0;
    for (int i = 0; i < ch && i < int(m_counts.size()); i++) n += m_counts[i];
    return n;
}
double Book::progress() const {
    const int last = m_at.pg + m_l.spread() >= m_of ? m_of : m_at.pg; // the final page counts as finished
    if (!m_counts.empty()) return double(pagesBefore(m_at.ch) + last) / qMax(1, pagesBefore(int(m_counts.size())));
    return (m_at.ch + double(last) / qMax(1, m_of)) / qMax(1, m_chapters);
}
QString Book::pageText() const {
    if (m_id.isEmpty() || m_image.isNull()) return {};
    if (!m_counts.empty()) return tr("Page %1 of %2").arg(pagesBefore(m_at.ch) + m_at.pg + 1).arg(pagesBefore(int(m_counts.size())));
    return tr("%1%").arg(int(progress() * 100));
}

// ---- page thread

void Book::post(Job j) { { std::lock_guard l(m_mx); m_jobs.push_back(std::move(j)); } m_cv.notify_one(); }

void Book::show(Engine &e, Loc at, bool keepAnchor) {
    const int of = qMax(1, e.pagesIn(at.ch)); at.pg = qMin(at.pg, of - 1); at.pg -= at.pg % e.layout().spread();
    if (!keepAnchor) m_curAnchor = double(at.pg) / of;
    m_cur = at;
    auto it = m_cache.find(at);
    const QImage img = it != m_cache.end() ? it->second : (m_cache[at] = e.draw(at));
    QMetaObject::invokeMethod(this, [this, gen = m_curGen, img, at, of, ch = e.chapters(), a = m_curAnchor, turned = !keepAnchor, fixed = !e.flows()] { arrived(gen, img, at, of, ch, a, turned, fixed); });
}

void Book::work() {
    Engine e;
    std::unique_lock l(m_mx);
    for (;;) {
        m_cv.wait(l, [&] { return m_quit || !m_jobs.empty(); });
        if (m_quit) return;
        Job j = std::move(m_jobs.front()); m_jobs.pop_front();
        l.unlock();
        try {
            j(e);
            // Nothing waiting: draw the pages either side, so the next turn is instant. Stop if a tap arrives.
            const auto idle = [&] { std::lock_guard g(m_mx); return m_jobs.empty() && !m_quit; };
            if (m_ok && idle()) {
                const int n = e.layout().spread(); const Loc c = m_cur;
                std::vector<Loc> near;
                if (c.pg + n < e.pagesIn(c.ch)) near.push_back({c.ch, c.pg + n}); else if (c.ch + 1 < e.chapters()) near.push_back({c.ch + 1, 0});
                if (c.pg >= n) near.push_back({c.ch, c.pg - n});
                else if (c.ch > 0) { const int last = qMax(0, e.pagesIn(c.ch - 1) - 1); near.push_back({c.ch - 1, last - last % n}); }
                std::erase_if(m_cache, [&](auto &p) { return p.first != c && std::find(near.begin(), near.end(), p.first) == near.end(); });
                for (const Loc &x : near) { if (!idle()) break; if (!m_cache.count(x)) m_cache[x] = e.draw(x); }
            }
        } catch (const std::exception &x) {
            const QString why = QString::fromUtf8(x.what());
            if (!m_ok) QMetaObject::invokeMethod(this, [this, why, gen = m_curGen] { if (gen == m_gen) { m_error = why; emit moved(); } });
            else qWarning("page: %s", qPrintable(why)); // one bad neighbour page must not close the book
        }
        l.lock();
    }
}

// ---- counting thread: a second copy of the book, so counting never holds up a page turn

void Book::count() {
    setpriority(PRIO_PROCESS, 0, 10); // on Linux this applies to the calling thread only
    std::unique_lock l(m_mx);
    for (;;) {
        m_countCv.wait(l, [&] { return m_quit || (m_countGen != m_countDone && m_countL.size.isValid()); });
        if (m_quit) return;
        const quint64 gen = m_countDone = m_countGen; const Layout lay = m_countL;
        l.unlock();
        std::vector<int> n;
        try {
            Engine e(8 << 20);
            e.open(lay);
            for (int i = 0; i < e.chapters() && gen == m_countGen; i++) n.push_back(e.pagesIn(i));
            if (gen == m_countGen)
                QMetaObject::invokeMethod(this, [this, gen, n, key = lay.key()] {
                    if (gen != m_gen) return;
                    m_counts = n; m_lib->setCounts(m_id, key, n); emit moved();
                    if (m_goal >= 0) seek(std::exchange(m_goal, -1), m_goalCh);
                });
        } catch (const std::exception &) {} // the page thread reports the problem
        l.lock();
    }
}

// ---- on screen

void PageItem::setBook(Book *b) {
    if (m_book == b) return;
    m_book = b;
    connect(b, &Book::imageReady, this, [this] { m_dirty = true; update(); });
    m_dirty = true; update(); emit bookChanged();
}
QSGNode *PageItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *) {
    auto *n = static_cast<QSGSimpleTextureNode *>(old);
    const QImage img = m_book ? m_book->image() : QImage();
    if (img.isNull()) { delete n; m_dirty = true; return nullptr; }
    if (!n) { n = new QSGSimpleTextureNode; n->setOwnsTexture(true); m_dirty = true; }
    if (m_dirty) { n->setTexture(window()->createTextureFromImage(img, QQuickWindow::TextureIsOpaque)); m_dirty = false; }
    // At its own size, not stretched: while a new shape is being drawn the old page just stays put.
    n->setRect(QRectF(QPointF(), QSizeF(img.size()) / window()->effectiveDevicePixelRatio()));
    return n;
}
