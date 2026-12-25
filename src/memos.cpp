// SPDX-License-Identifier: AGPL-3.0-or-later
#include "memos.h"
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <csignal>
#include <sys/prctl.h>

QString safeName(QString s);

Memos::Memos(const QString &folder, QObject *parent) : QObject(parent), m_folder(folder) {
    m_rec.setChildProcessModifier([] { prctl(PR_SET_PDEATHSIG, SIGINT); }); // ffmpeg finishes the file on SIGINT
    m_rec.setStandardErrorFile(QProcess::nullDevice());
    connect(&m_rec, &QProcess::readyReadStandardOutput, this, [this] { // "lavfi.astats.Overall.RMS_level=-43.2"
        for (const QByteArray &l : m_rec.readAllStandardOutput().split('\n')) if (const auto i = l.indexOf("RMS_level="); i >= 0) { bool ok; const double db = l.mid(i + 10).toDouble(&ok); m_level = ok ? qBound(0.0, (db + 65) / 45, 1.0) : 0; } // this microphone is quiet: speech is around -40
        emit heard();
    });
    connect(&m_rec, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { emit renamed(std::exchange(m_now, {}), {}); emit recordingChanged(); emit failed(tr("Recording needs ffmpeg")); } });
    connect(&m_rec, &QProcess::finished, this, [this] {
        const QString id = std::exchange(m_now, {}); const QFileInfo f(path(id)); m_level = 0;
        if (f.size() < 1000) { QFile::remove(f.filePath()); emit renamed(id, {}); emit failed(tr("Nothing was recorded. Is there a microphone?")); } else emit kept(f.completeBaseName());
        emit recordingChanged(); emit changed();
    });
    connect(&m_probe, &QProcess::finished, this, [this] { m_length[std::exchange(m_measured, {})] = m_probe.readAllStandardOutput().trimmed().toDouble(); emit changed(); });
    connect(this, &Memos::changed, this, &Memos::measure, Qt::QueuedConnection);
    measure();
}
Memos::~Memos() { m_rec.disconnect(this); m_probe.disconnect(this); m_probe.kill(); m_probe.waitForFinished(500); if (recording()) { stop(); m_rec.waitForFinished(3000); } }

static QString mark(const QFileInfo &f) { return f.fileName() + QString::number(f.lastModified().toMSecsSinceEpoch()); }
QString Memos::path(const QString &id) const { return id.isEmpty() || id != QFileInfo(id).fileName() || !id.endsWith(".opus") ? QString() : m_folder + "/" + id; }
QVariantList Memos::list() const {
    QVariantList out;
    for (const QFileInfo &f : QDir(m_folder).entryInfoList({"*.opus"}, QDir::Files, QDir::Time)) if (f.fileName() != m_now) out << QVariantMap{{"id", f.fileName()}, {"title", f.completeBaseName()}, {"when", f.lastModified()}, {"size", f.size()}, {"length", m_length.value(mark(f), -1)}};
    return out;
}
void Memos::measure() { // one at a time, in the background
    if (m_probe.state() != QProcess::NotRunning) return;
    for (const QFileInfo &f : QDir(m_folder).entryInfoList({"*.opus"}, QDir::Files, QDir::Time)) {
        if (f.fileName() == m_now || m_length.contains(mark(f))) continue;
        m_measured = mark(f); m_probe.start("ffprobe", {"-v", "quiet", "-show_entries", "format=duration", "-of", "default=nk=1:nw=1", "file:" + f.filePath()}); return;
    }
}
QString Memos::record(const QString &about) {
    if (recording()) return {};
    const QString name = about.isEmpty() ? tr("Memo") : safeName(about.left(60)); const auto id = [&](int n) { return QString("%1 %2.opus").arg(name).arg(n); };
    QDir().mkpath(m_folder); int n = 1; while (QFile::exists(path(id(n)))) n++;
    m_now = id(n); m_level = 0;
    // The level is read before quiet speech is made louder. (dynaudnorm sounds as good, but loses the last three seconds.) Ogg pages of a second: a crash costs at most that.
    m_rec.start("ffmpeg", {"-v", "error", "-nostdin", "-f", "pulse", "-name", "Quietpage", "-i", "default", "-ac", "1", "-af", "highpass=f=90,asetnsamples=4800,astats=metadata=1:reset=1,ametadata=mode=print:key=lavfi.astats.Overall.RMS_level:file=-:direct=1,speechnorm=e=20:c=1", "-c:a", "libopus", "-b:a", "40k", "-page_duration", "1000000", "-flush_packets", "1", "-n", "file:" + path(m_now)});
    m_for.start(); emit recordingChanged(); emit heard();
    return m_now;
}
void Memos::stop() { if (recording()) kill(pid_t(m_rec.processId()), SIGINT); }
bool Memos::remove(const QString &id) { const QString p = path(id); const bool ok = !p.isEmpty() && id != m_now && QFile::remove(p); if (ok) emit renamed(id, {}); emit changed(); return ok; }
bool Memos::rename(const QString &id, const QString &title) {
    const QString to = safeName(title) + ".opus"; if (path(id).isEmpty() || id == m_now || title.trimmed().isEmpty()) return false;
    const bool ok = to == id || (!QFile::exists(path(to)) && QFile::rename(path(id), path(to))); if (ok && to != id) emit renamed(id, to); emit changed(); return ok;
}
