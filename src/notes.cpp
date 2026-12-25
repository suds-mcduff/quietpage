// SPDX-License-Identifier: AGPL-3.0-or-later
#include "notes.h"
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QSaveFile>

QString safeName(QString s);
static const QStringList known{"book", "title", "audio", "chapter", "within", "time", "memo", "source"};

Notes::Notes(const QString &folder, QObject *parent) : QObject(parent), m_folder(folder) {}
QString Notes::path(const QString &id) const { // "note.md" or "Notebook/note.md", and nothing else
    const QStringList parts = id.split('/');
    for (const QString &p : parts) if (p.isEmpty() || p.startsWith('.')) return {};
    return parts.size() > 2 || !id.endsWith(".md") ? QString() : m_folder + "/" + id;
}
static QVariantMap parse(const QString &all) {
    QVariantMap n{{"quote", ""}, {"source", ""}}; QStringList lines = all.split('\n'), quote;
    if (const auto end = lines.indexOf("---", 1); lines.first() == "---" && end > 0) { // only ours: anything else is left as text
        QVariantMap m; bool ours = true;
        for (int i = 1; i < end && ours; i++) {
            const QString key = lines[i].section(": ", 0, 0); const auto v = QJsonDocument::fromJson("[" + lines[i].section(": ", 1).toUtf8() + "]").array();
            if ((ours = known.contains(key) && v.size() == 1)) m[key] = v[0].toVariant();
        }
        if (ours) { n.insert(m); lines.remove(0, end + 1); if (!lines.isEmpty() && lines.first().isEmpty()) lines.removeFirst(); }
    }
    while (!lines.isEmpty() && lines.first().startsWith('>')) quote << lines.takeFirst().mid(1).trimmed();
    if (!quote.isEmpty() && quote.last().startsWith("— ")) n["source"] = quote.takeLast().mid(2);
    if (!quote.isEmpty() && !lines.isEmpty() && lines.first().isEmpty()) lines.removeFirst();
    QString text = lines.join('\n'); if (text.endsWith('\n')) text.chop(1);
    n["quote"] = quote.join('\n').trimmed(); n["text"] = text;
    static const QRegularExpression older("^(.+), \\d+%, [^,]+$"); // quotes saved before books were noted down
    if (!n.contains("title")) if (const auto m = older.match(n["source"].toString()); m.hasMatch()) n["title"] = m.captured(1);
    return n;
}
QVariantMap Notes::note(const QString &id) const {
    QVariantMap n; const QFileInfo f(path(id));
    if (path(id).isEmpty() || !f.exists()) n = m_new.value(id, {{"quote", ""}, {"source", ""}, {"text", ""}});
    else {
        Read &r = m_read[id];
        if (r.when != f.lastModified() || r.size != f.size()) { QFile in(f.filePath()); r = {f.lastModified(), f.size(), in.open(QIODevice::ReadOnly) ? parse(QString::fromUtf8(in.read(1 << 20))) : QVariantMap{{"quote", ""}, {"source", ""}, {"text", ""}}}; }
        n = r.note; n["when"] = r.when;
    }
    n["id"] = id; n["notebook"] = id.contains('/') ? id.section('/', 0, 0) : QString();
    return n;
}
QStringList Notes::notebooks() const { return QDir(m_folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase | QDir::LocaleAware); }
QVariantList Notes::list() const {
    QList<QPair<QDateTime, QString>> all;
    const auto from = [&](const QString &in) { for (const QFileInfo &f : QDir(m_folder + "/" + in).entryInfoList({"*.md"}, QDir::Files)) all.emplace_back(f.lastModified(), in + f.fileName()); };
    from(""); for (const QString &b : notebooks()) from(b + "/");
    std::sort(all.begin(), all.end(), std::greater());
    QVariantList out; for (const auto &a : std::as_const(all)) out << note(a.second);
    return out;
}
QString Notes::add(const QString &quote, const QString &source, const QVariantMap &spot, const QString &notebook) {
    const QString in = notebook.isEmpty() ? QString() : notebook + "/", stamp = in + QDateTime::currentDateTime().toString("yyyy-MM-dd HH.mm.ss"); QString id = stamp + ".md";
    for (int i = 2; QFile::exists(path(id)) || m_new.contains(id); i++) id = QString("%1 (%2).md").arg(stamp).arg(i);
    QVariantMap n = spot; n["quote"] = quote.trimmed(); n["source"] = source.simplified(); n["text"] = "";
    if (quote.trimmed().isEmpty()) { m_new[id] = n; return id; }
    return save(id, n) ? id : QString();
}
bool Notes::save(const QString &id, const QVariantMap &n, bool quietly) {
    const QString to = path(id), quote = n["quote"].toString(), source = n["source"].toString(); if (to.isEmpty()) return false;
    const QDateTime was = QFileInfo(to).lastModified(); QString about, s;
    for (const QString &k : known) if (n.contains(k) && !n[k].toString().isEmpty() && (k != "source" || quote.isEmpty()))
        about += k + ": " + QString::fromUtf8(QJsonDocument(QJsonArray{QJsonValue::fromVariant(n[k])}).toJson(QJsonDocument::Compact)).mid(1).chopped(1) + "\n";
    if (!about.isEmpty()) s = "---\n" + about + "---\n\n";
    if (!quote.isEmpty()) s += "> " + QString(quote).replace('\n', "\n> ") + "\n" + (source.isEmpty() ? QString() : ">\n> — " + source + "\n") + "\n";
    QDir().mkpath(QFileInfo(to).path());
    QSaveFile f(to);
    if (!f.open(QIODevice::WriteOnly) || f.write((s + n["text"].toString() + "\n").toUtf8()) < 0 || !f.commit()) return false;
    if (quietly && was.isValid()) if (QFile t(to); t.open(QIODevice::ReadWrite)) t.setFileTime(was, QFileDevice::FileModificationTime);
    m_new.remove(id); m_read.remove(id); emit changed();
    return true;
}
static bool bare(const QVariantMap &n) { return n["text"].toString().trimmed().isEmpty() && n["quote"].toString().isEmpty() && n["memo"].toString().isEmpty(); }
bool Notes::write(const QString &id, const QString &text) {
    if (path(id).isEmpty()) return false;
    QVariantMap n = note(id);
    if (n["text"].toString() == text) return true;
    n["text"] = text;
    if (!bare(n)) return save(id, n);
    n["text"] = ""; const bool ok = remove(id); m_new[id] = n; return ok; // it is still open: what it belongs to must not be forgotten
}
bool Notes::link(const QString &id, const QString &memo) { QVariantMap n = note(id); n["memo"] = memo; return save(id, n); }
void Notes::relink(const QString &memo, const QString &to) {
    for (const QVariant &v : list()) if (QVariantMap n = v.toMap(); n["memo"] == memo) { n["memo"] = to; if (bare(n)) remove(n["id"].toString()); else save(n["id"].toString(), n, true); }
}
bool Notes::remove(const QString &id) {
    const QString p = path(id);
    if (p.isEmpty() || (QFile::exists(p) && !QFile::remove(p))) return false;
    m_new.remove(id); m_read.remove(id); emit changed();
    return true;
}
QString Notes::file(const QString &id, const QString &notebook) {
    if (path(id).isEmpty() || (!notebook.isEmpty() && !notebooks().contains(notebook))) return {};
    if (note(id)["notebook"] == notebook) return id;
    const QString to = (notebook.isEmpty() ? QString() : notebook + "/") + id.section('/', -1).chopped(3); QString now = to + ".md";
    for (int i = 2; QFile::exists(path(now)) || m_new.contains(now); i++) now = QString("%1 (%2).md").arg(to).arg(i);
    if (m_new.contains(id)) m_new[now] = m_new.take(id);
    else if (!QFile::rename(path(id), path(now))) return {};
    m_read.remove(id); emit changed();
    return now;
}
bool Notes::addNotebook(const QString &name) {
    const QString n = safeName(name);
    if (name.trimmed().isEmpty() || QFileInfo::exists(m_folder + "/" + n) || !QDir().mkpath(m_folder + "/" + n)) return false;
    emit changed(); return true;
}
bool Notes::renameNotebook(const QString &from, const QString &to) {
    const QString n = safeName(to);
    if (!notebooks().contains(from) || to.trimmed().isEmpty() || QFileInfo::exists(m_folder + "/" + n) || !QDir(m_folder).rename(from, n)) return false;
    m_read.clear(); emit changed(); return true;
}
bool Notes::removeNotebook(const QString &name) {
    if (!notebooks().contains(name)) return false;
    for (const QString &f : QDir(m_folder + "/" + name).entryList({"*.md"}, QDir::Files)) if (file(name + "/" + f, {}).isEmpty()) return false;
    const bool ok = QDir().rmdir(m_folder + "/" + name); emit changed(); return ok;
}
