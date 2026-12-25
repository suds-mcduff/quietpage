// SPDX-License-Identifier: AGPL-3.0-or-later
#include "styles.h"
#include <QColor>
#include <QDir>
#include <QDirIterator>
#include <QFontDatabase>
#include <QMap>
#include <QRawFont>
#include <QRegularExpression>
#include <cmath>

static QString slug(const QString &s) { return s.toLower().replace(QRegularExpression("[^a-z0-9]+"), "-").remove(QRegularExpression("^-|-$")).left(60); }
static double lum(const QColor &c) {
    const auto f = [](double v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
    return 0.2126 * f(c.redF()) + 0.7152 * f(c.greenF()) + 0.0722 * f(c.blueF());
}
static double contrast(const QColor &a, const QColor &b) { const double x = lum(a), y = lum(b); return (qMax(x, y) + 0.05) / (qMin(x, y) + 0.05); }

QVariantMap readBase16(const QByteArray &yaml, QString *why) {
    static const QRegularExpression line(R"(^\s*(base0[0-9A-Fa-f]|name|scheme|author)\s*:\s*(?:"([^"]*)\"|'([^']*)'|([^#\s][^#]*)))"), hex("^#?[0-9a-fA-F]{6}$");
    const auto no = [&](const QString &w) { if (why) *why = w; return QVariantMap(); };
    QMap<QString, QString> v;
    for (const QString &l : QString::fromUtf8(yaml).split('\n')) {
        const auto m = line.match(l);
        if (m.hasMatch()) v[m.captured(1).toLower()] = (m.captured(2) + m.captured(3) + m.captured(4)).trimmed();
    }
    QMap<QString, QColor> c;
    for (const char *k : {"base00", "base01", "base02", "base04", "base05", "base0d"}) {
        if (!hex.match(v[k]).hasMatch()) return no(QObject::tr("Not a base16 theme"));
        c[k] = QColor("#" + v[k].right(6));
    }
    const QColor paper = c["base00"], ink = c["base05"];
    if (contrast(ink, paper) < 4.5) return no(QObject::tr("Its text is too faint to read"));
    QColor mute = c["base04"];
    if (contrast(mute, paper) < 4.5) mute = QColor((mute.red() + ink.red()) / 2, (mute.green() + ink.green()) / 2, (mute.blue() + ink.blue()) / 2);
    QStringList out;
    for (const QColor &x : {paper, c["base01"], ink, mute, ink, c["base02"], c["base0d"]}) out << x.name(); // the order Look.qml uses
    const QString name = v.contains("name") ? v["name"] : v["scheme"];
    if (slug(name).isEmpty()) return no(QObject::tr("The theme has no name"));
    return {{"name", name.left(40)}, {"c", out}};
}
static QVariantMap themeIn(const QString &file, QString *why = nullptr) {
    QFile f(file);
    return f.open(QIODevice::ReadOnly) ? readBase16(f.read(64 << 10), why) : QVariantMap();
}

Styles::Styles(const QString &app, const QString &data, const QStringList &look, QObject *parent) : QObject(parent), m_data(data), m_look(look) {
    for (const char *d : {"/fonts", "/themes"}) QDir().mkpath(m_data + d);
    const std::pair<const char *, const char *> own[] = {{"literata", "Literata"}, {"sourceserif", "Source Serif"}, {"atkinson", "Atkinson Hyperlegible"},
        {"merriweather", "Merriweather"}, {"bitter", "Bitter"}, {"ebgaramond", "EB Garamond"}};
    for (const auto &[id, name] : own) addFont(id, name, app + "/fonts/" + id + "-Regular.font");
    QFontDatabase::addApplicationFont(app + "/fonts/atkinson-Bold.font"); // the menus use bold
    if (!m_fonts.isEmpty()) m_fonts.insert(3, QVariantMap{{"id", "own"}, {"name", tr("The book's own font")}, {"family", m_fonts[0].toMap()["family"]}});
    for (const QFileInfo &f : QDir(m_data + "/fonts").entryInfoList({"*-Regular.font"}, QDir::Files)) addFont(f.fileName().chopped(13), {}, f.filePath());
    for (const QString &d : {app, m_data})
        for (const QFileInfo &f : QDir(d + "/themes").entryInfoList({"*.yaml"}, QDir::Files)) addTheme(f.filePath());
}
bool Styles::has(const QVariantList &in, const char *key, const QString &value) const {
    return std::any_of(in.begin(), in.end(), [&](const QVariant &v) { return v.toMap()[key].toString().compare(value, Qt::CaseInsensitive) == 0; });
}
void Styles::addFont(const QString &id, const QString &name, const QString &file) {
    const QStringList fam = QFontDatabase::applicationFontFamilies(QFontDatabase::addApplicationFont(file));
    if (fam.isEmpty()) { qWarning("font not usable: %s", qPrintable(file)); return; }
    m_fonts << QVariantMap{{"id", id}, {"name", name.isEmpty() ? fam[0] : name}, {"family", fam[0]}, {"mine", file.startsWith(m_data + "/")}};
}
void Styles::addTheme(const QString &file) {
    QVariantMap t = themeIn(file);
    const QString id = slug(t["name"].toString());
    if (t.isEmpty() || has(m_themes, "id", id)) return;
    t["id"] = id; t["from"] = tr("base16 theme"); t["grey"] = false; t["mine"] = file.startsWith(m_data + "/"); t["file"] = file;
    m_themes << t;
}

// shortcut: looks in the foreground, at most 200 files; use a thread if someone keeps a font collection there.
QVariantList Styles::files(const QString &kind) const {
    const bool theme = kind == "theme";
    QVariantList out; QMap<QString, QStringList> family; int left = 200;
    for (const QString &dir : m_look)
        for (QDirIterator it(dir, theme ? QStringList{"*.yaml", "*.yml"} : QStringList{"*.ttf", "*.otf"}, QDir::Files | QDir::Readable, QDirIterator::Subdirectories); it.hasNext() && left-- > 0;) {
            const QString f = it.next();
            if (!theme) { const QRawFont r(f, 16); if (r.isValid()) family[r.familyName()] << f; continue; }
            QString why; const QVariantMap t = themeIn(f, &why);
            out << QVariantMap{{"name", t.isEmpty() ? QFileInfo(f).fileName() : t["name"]}, {"where", f}, {"files", QStringList{f}}, {"why", why}, {"have", has(m_themes, "id", slug(t["name"].toString()))}};
        }
    for (auto i = family.begin(); i != family.end(); ++i)
        out << QVariantMap{{"name", i.key()}, {"where", QFileInfo(i.value().first()).path()}, {"files", i.value()}, {"why", ""}, {"have", has(m_fonts, "family", i.key())}};
    return out;
}
bool Styles::add(const QString &kind, const QString &name, const QStringList &files) {
    const QString id = slug(name);
    if (id.isEmpty() || files.isEmpty()) return false;
    if (kind == "theme") {
        const QString to = m_data + "/themes/" + id + ".yaml";
        if (themeIn(files.first()).isEmpty() || has(m_themes, "id", id) || !QFile::copy(files.first(), to)) return false;
        addTheme(to);
        emit changed();
        return true;
    }
    if (has(m_fonts, "id", id) || has(m_fonts, "family", name)) return false;
    // Pick the file nearest to each style; variable fonts ("Name[wght].ttf") only when there is no plain one.
    QMap<QString, std::pair<int, QString>> best;
    for (const QString &f : files) {
        const QRawFont r(f, 16);
        if (!r.isValid()) continue;
        const bool bold = r.weight() >= 600;
        const QString style = bold ? (r.style() == QFont::StyleNormal ? "Bold" : "BoldItalic") : (r.style() == QFont::StyleNormal ? "Regular" : "Italic");
        const int off = qAbs(r.weight() - (bold ? 700 : 400)) + (f.contains('[') ? 50 : 0);
        if (!best.contains(style) || off < best[style].first) best[style] = {off, f};
    }
    if (best.isEmpty()) return false;
    if (!best.contains("Regular")) best["Regular"] = best.first();
    const QString base = m_data + "/fonts/" + id + "-";
    for (auto i = best.begin(); i != best.end(); ++i) {
        QFile::remove(base + i.key() + ".font");
        if (!QFile::copy(i.value().second, base + i.key() + ".font")) { // no half-added fonts
            for (auto j = best.begin(); j != best.end(); ++j) QFile::remove(base + j.key() + ".font");
            return false;
        }
    }
    addFont(id, name, base + "Regular.font");
    emit changed();
    return has(m_fonts, "id", id);
}

bool Styles::remove(const QString &kind, const QString &id) {
    QVariantList &all = kind == "theme" ? m_themes : m_fonts;
    for (qsizetype i = 0; i < all.size(); i++) {
        const QVariantMap m = all[i].toMap();
        if (m["id"] != id || !m["mine"].toBool()) continue;
        if (kind == "theme") { if (!QFile::remove(m["file"].toString())) return false; }
        else for (const char *s : {"Regular", "Bold", "Italic", "BoldItalic"}) QFile::remove(m_data + "/fonts/" + id + "-" + s + ".font");
        all.removeAt(i); emit changed();
        return true;
    }
    return false;
}

QString Styles::terminal(const QColor &paper, const QColor &ink, const QColor &mute) const {
    // The eight colours are the Modus themes', made to be readable on light and on dark paper.
    static const char *light[] = {"#000000", "#a60000", "#006800", "#6f5500", "#0031a9", "#721045", "#005e8b", "#595959"}, *dark[] = {"#535353", "#ff5f59", "#44bc44", "#d0bc00", "#2fafff", "#feacd0", "#00d3d0", "#ffffff"};
    const bool night = paper.lightnessF() < 0.5; const auto rgb = [](const QColor &c) { return QString("%1,%2,%3").arg(c.red()).arg(c.green()).arg(c.blue()); };
    QString s = "[General]\nDescription=Quietpage\nOpacity=1\n";
    for (const char *end : {"", "Intense"}) {
        s += QString("[Background%1]\nColor=%2\n[Foreground%1]\nColor=%3\n").arg(end, rgb(paper), rgb(ink));
        for (int i = 0; i < 8; i++) s += QString("[Color%1%2]\nColor=%3\n").arg(i).arg(end, rgb(i == 0 && *end ? mute : QColor(night ? dark[i] : light[i])));
    }
    const QString name = QString("reader-%1-%2").arg(paper.name().mid(1), ink.name().mid(1)), dir = m_data + "/terminal"; QFile f(dir + "/" + name + ".colorscheme");
    qputenv("COLORSCHEMES_DIR", dir.toUtf8()); // where the terminal looks for them
    return QDir().mkpath(dir) && f.open(QIODevice::WriteOnly | QIODevice::Truncate) && f.write(s.toUtf8()) > 0 ? name : QString();
}
