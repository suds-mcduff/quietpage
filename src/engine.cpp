// SPDX-License-Identifier: AGPL-3.0-or-later
#include "engine.h"
#include <QFile>
#include <stdexcept>
#include <unistd.h>

static QList<QByteArray> fontDirs;
void Engine::setFontDirs(const QStringList &dirs) { fontDirs.clear(); for (const QString &d : dirs) fontDirs << QFile::encodeName(d) + "/"; }

// MuPDF reports errors with longjmp. Callers pass lambdas whose locals need no destructor.
template <class F> static void guard(fz_context *c, F f) {
    fz_try(c) f();
    fz_catch(c) throw std::runtime_error(fz_caught_message(c));
}

static fz_font *openFont(fz_context *c, const char *file) {
    fz_font *f = nullptr;
    fz_var(f);
    fz_try(c) f = fz_new_font_from_file(c, nullptr, file, 0, 0);
    fz_catch(c) fz_ignore_error(c);
    return f;
}
// Families are named "Quietpage-<prefix>"; files are <prefix>-Regular.font, -Bold, -Italic, -BoldItalic.
static fz_font *loadFont(fz_context *c, const char *name, int bold, int italic, int) {
    if (strncmp(name, "Quietpage-", 10) != 0) return nullptr;
    const char *style = bold ? (italic ? "BoldItalic" : "Bold") : (italic ? "Italic" : "Regular");
    // A family without this style uses its regular file; MuPDF then slants or thickens it.
    for (const char *s : {style, "Regular"})
        for (const QByteArray &dir : std::as_const(fontDirs)) {
            char file[512];
            if (snprintf(file, sizeof file, "%s%s-%s.font", dir.constData(), name + 10, s) >= int(sizeof file) || access(file, R_OK) != 0) continue;
            if (fz_font *f = openFont(c, file)) return f;
        }
    return nullptr; // MuPDF's own serif
}
static fz_font *noCjk(fz_context *, const char *, int, int) { return nullptr; }
static fz_font *noFallback(fz_context *, int, int, int, int, int) { return nullptr; }

Engine::Engine(size_t cache) : m_c(fz_new_context(nullptr, nullptr, cache)) {
    if (!m_c) throw std::runtime_error("out of memory");
    fz_set_warning_callback(m_c, [](void *, const char *) {}, nullptr);
    fz_set_error_callback(m_c, [](void *, const char *) {}, nullptr);
    guard(m_c, [&] {
        fz_register_document_handlers(m_c);
        fz_install_load_system_font_funcs(m_c, loadFont, noCjk, noFallback);
    });
}
Engine::~Engine() { fz_drop_document(m_c, m_d); fz_drop_context(m_c); }

void Engine::open(const Layout &l) {
    m_l = l;
    fz_drop_document(m_c, m_d); m_d = nullptr;
    const int side = l.size.width() / l.spread() / 12;
    QString css = QString("@page{margin:84px %1px 116px} body{line-height:1.5;text-align:justify;hyphens:auto} pre{white-space:pre-wrap;hyphens:manual;text-align:left}"
                          "*{color:%2 !important;background-color:transparent !important}").arg(side).arg(QColor(l.ink).name());
    if (l.font != "own") css += QString("*{font-family:\"Quietpage-%1\" !important} pre,code,tt,kbd,samp{font-family:monospace !important}").arg(l.font);
    const QByteArray path = QFile::encodeName(l.path), sheet = css.toUtf8();
    guard(m_c, [&] {
        m_d = fz_open_document(m_c, path.constData());
        if (fz_needs_password(m_c, m_d)) fz_throw(m_c, FZ_ERROR_ARGUMENT, "this book is locked with a password");
        m_flows = fz_is_document_reflowable(m_c, m_d);
        if (m_flows) {
            fz_style_document(m_c, m_d, 1, sheet.constData());
            fz_layout_document(m_c, m_d, l.size.width() / l.spread(), l.size.height(), l.px);
        }
        m_chapters = fz_count_chapters(m_c, m_d);
    });
}

int Engine::pagesIn(int ch) {
    int n = 0;
    guard(m_c, [&] { n = fz_count_chapter_pages(m_c, m_d, ch); });
    return n;
}

QImage Engine::draw(Loc at) {
    QImage img(m_l.size, QImage::Format_RGB32);
    img.fill(m_l.paper);
    const int n = m_l.spread(), w = m_l.size.width() / n, pages = pagesIn(at.ch);
    for (int i = 0; i < n && at.pg + i < pages; i++) drawOne({at.ch, at.pg + i}, img, i * w, w);
    return img;
}

// Call inside fz_try. Fixed pages are scaled to fit and centred; flowing ones are already the right size.
fz_matrix Engine::fit(fz_page *pg, int w, int h) {
    if (m_flows) return fz_identity;
    const fz_rect b = fz_bound_page(m_c, pg);
    const float s = fz_min(w / (b.x1 - b.x0), h / (b.y1 - b.y0));
    return fz_make_matrix(s, 0, 0, s, (w - s * (b.x1 - b.x0)) / 2 - s * b.x0, (h - s * (b.y1 - b.y0)) / 2 - s * b.y0);
}

void Engine::drawOne(Loc at, QImage &into, int x, int w) {
    const int h = into.height(), stride = into.bytesPerLine();
    uchar *px = into.bits() + x * 4;
    const int ink = m_l.ink & 0xffffff, paper = m_l.paper & 0xffffff;
    fz_page *pg = nullptr; fz_pixmap *pm = nullptr; fz_device *dev = nullptr;
    fz_var(pg); fz_var(pm); fz_var(dev);
    fz_try(m_c) {
        pg = fz_load_chapter_page(m_c, m_d, at.ch, at.pg);
        pm = fz_new_pixmap_with_data(m_c, fz_device_bgr(m_c), w, h, nullptr, 1, stride, px);
        const fz_matrix m = fit(pg, w, h);
        if (!m_flows) fz_clear_pixmap_with_value(m_c, pm, 255); // recoloured below: black and white become the theme's ink and paper
        dev = fz_new_draw_device(m_c, m, pm);
        fz_run_page(m_c, pg, dev, fz_identity, nullptr);
        fz_close_device(m_c, dev);
        if (!m_flows && (ink != 0 || paper != 0xffffff)) fz_tint_pixmap(m_c, pm, ink, paper);
    }
    fz_always(m_c) { fz_drop_device(m_c, dev); fz_drop_pixmap(m_c, pm); fz_drop_page(m_c, pg); }
    fz_catch(m_c) throw std::runtime_error(fz_caught_message(m_c));
}

// To MuPDF the end of a line and the start of the next are one spot, which would add a word: stay on the line's last letter.
static void keepOnLine(fz_stext_page *st, fz_point &p) {
    float x = -1;
    for (fz_stext_block *b = st->first_block; b; b = b->next) if (b->type == FZ_STEXT_BLOCK_TEXT) for (fz_stext_line *l = b->u.t.first_line; l; l = l->next) {
        const fz_quad f = l->first_char->quad, q = l->last_char->quad;
        if (p.y < q.ul.y || p.y > q.ll.y || p.x < f.ll.x) continue;
        if (p.x < q.ll.x) return; // within this line
        x = fz_max(x, q.ll.x);
    }
    if (x >= 0) p.x = x;
}
Picked Engine::pick(Loc at, QPointF from, QPointF to) {
    const int n = m_l.spread(), w = m_l.size.width() / n, side = n == 2 && from.x() >= w ? 1 : 0, off = side * w;
    if ((at.pg += side) >= pagesIn(at.ch)) return {};
    from.rx() -= off; to.rx() -= off;
    const double line = m_l.px / 2.0;
    if (to.y() < from.y() - line || (qAbs(to.y() - from.y()) <= line && to.x() < from.x())) std::swap(from, to); // dragged backwards
    fz_page *pg = nullptr; fz_stext_page *st = nullptr; fz_device *dev = nullptr; char *text = nullptr; fz_quad quads[300]; int found = 0;
    fz_point a{float(from.x()), float(from.y())}, b{float(to.x()), float(to.y())};
    fz_var(pg); fz_var(st); fz_var(dev); fz_var(text); fz_var(found);
    fz_try(m_c) {
        pg = fz_load_chapter_page(m_c, m_d, at.ch, at.pg);
        fz_stext_options o{};
        st = fz_new_stext_page(m_c, fz_make_rect(0, 0, w, m_l.size.height()));
        dev = fz_new_stext_device(m_c, st, &o);
        fz_run_page(m_c, pg, dev, fit(pg, w, m_l.size.height()), nullptr);
        fz_close_device(m_c, dev);
        keepOnLine(st, a); keepOnLine(st, b);
        fz_snap_selection(m_c, st, &a, &b, FZ_SELECT_WORDS);
        found = fz_highlight_selection(m_c, st, a, b, quads, 300);
        text = fz_copy_selection(m_c, st, a, b, 0);
    }
    fz_always(m_c) { fz_drop_device(m_c, dev); fz_drop_stext_page(m_c, st); fz_drop_page(m_c, pg); }
    fz_catch(m_c) throw std::runtime_error(fz_caught_message(m_c));
    Picked p; p.text = QString::fromUtf8(text).remove(QStringLiteral("\u00ad\n")).remove(QChar(0xad)).replace("-\n", "-").simplified(); // words cut at the end of a line become whole
    fz_free(m_c, text);
    for (int i = 0; i < found; i++) { const fz_rect r = fz_rect_from_quad(quads[i]); p.rects << QRectF(r.x0 + off, r.y0, r.x1 - r.x0, r.y1 - r.y0); }
    return p;
}

QImage Engine::thumbnail(const QString &path, QSize box) {
    try {
        Engine e(8 << 20);
        Layout l; l.path = path; l.size = box; l.px = 14;
        e.open(l);
        return e.draw({});
    } catch (const std::exception &) { return {}; }
}
