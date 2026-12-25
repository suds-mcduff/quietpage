// SPDX-License-Identifier: AGPL-3.0-or-later
// Draws book pages with MuPDF. One Engine belongs to one thread.
#pragma once
#include <QColor>
#include <QImage>
#include <QList>
#include <QRectF>
#include <QString>
#include <compare>
extern "C" {
#include <mupdf/fitz.h>
}

struct Loc {
    int ch = 0, pg = 0;
    auto operator<=>(const Loc &) const = default;
};

struct Layout {
    QString path, font = "literata"; // font: a file prefix in the fonts folder, or "own" for the book's own
    int px = 44;                     // text size in screen pixels
    QSize size;                      // page area in screen pixels
    QRgb ink = 0xff000000, paper = 0xffffffff;
    int spread() const { return size.width() > size.height() ? 2 : 1; } // two pages side by side in landscape
    QString key() const { return QString("%1/%2/%3x%4/2").arg(font).arg(px).arg(size.width()).arg(size.height()); } // the last number changes with the page style, so saved page counts are redone
};

struct Picked { QString text; QList<QRectF> rects; }; // text on a page, and where it is on the drawn image

class Engine {
public:
    explicit Engine(size_t cache = 32 << 20);
    ~Engine();
    Engine(const Engine &) = delete;
    void open(const Layout &l);            // throws std::runtime_error
    int chapters() const { return m_chapters; }
    int pagesIn(int ch);                   // lays the chapter out if needed
    QImage draw(Loc at);                   // one page, or two in landscape
    Picked pick(Loc at, QPointF from, QPointF to); // the whole words between two points of that image
    bool flows() const { return m_flows; } // false: fixed pages, as in a PDF or a comic
    const Layout &layout() const { return m_l; }
    static void setFontDirs(const QStringList &dirs); // before the first Engine
    static QImage thumbnail(const QString &path, QSize box); // first page, for PDFs without a cover

private:
    fz_matrix fit(fz_page *pg, int w, int h);
    void drawOne(Loc at, QImage &into, int x, int w);
    fz_context *m_c;
    fz_document *m_d = nullptr;
    Layout m_l;
    int m_chapters = 0;
    bool m_flows = true;
};
