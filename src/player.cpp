// SPDX-License-Identifier: AGPL-3.0-or-later
#include "player.h"
#include "library.h"
#include <QDateTime>
#include <QFileInfo>
#include <QJsonDocument>
#include <QStandardPaths>
#include <csignal>
#include <sys/prctl.h>
#include <unistd.h>

enum { AskChapters = 1, AskTime = 100 }; // the time question also carries a counter, so answers from before a seek are ignored

Player::Player(Library *lib, Sources *sources, QObject *parent) : QObject(parent), m_lib(lib), m_sources(sources) {
    m_tick.setInterval(1000);
    connect(&m_tick, &QTimer::timeout, this, [this] {
        if (!m_play) return;
        if (m_loaded) tell({"get_property", "time-pos"}, AskTime + m_seeks);
        if (!m_sound) return;
        if (m_sleep > 0 && --m_sleep == 0) { pause(); emit moved(); }
        if (++m_since >= 30) remember();
    });
    m_mpv.setChildProcessModifier([] { prctl(PR_SET_PDEATHSIG, SIGTERM); }); // never outlive the app
    m_mpv.setStandardOutputFile(QProcess::nullDevice()); m_mpv.setStandardErrorFile(QProcess::nullDevice());
    connect(&m_mpv, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) fail(tr("The audio player (mpv) isn't installed")); });
    connect(&m_mpv, &QProcess::finished, this, [this] { m_pipe.abort(); m_loaded = false; if (m_play) fail(tr("The audio player stopped")); });
    connect(&m_pipe, &QLocalSocket::connected, this, [this] { tell({"observe_property", 1, "core-idle"}); load(); });
    connect(&m_pipe, &QLocalSocket::errorOccurred, this, [this] {
        if (m_mpv.state() == QProcess::NotRunning || m_loaded) return;
        if (++m_tries > 100) return fail(tr("The audio player didn't start"));
        QTimer::singleShot(100, this, [this] { if (m_mpv.state() != QProcess::NotRunning && m_pipe.state() == QLocalSocket::UnconnectedState) m_pipe.connectToServer(m_path); });
    });
    connect(&m_pipe, &QLocalSocket::readyRead, this, [this] { while (m_pipe.canReadLine()) heard(QJsonDocument::fromJson(m_pipe.readLine()).object()); });
}
Player::~Player() { remember(); stop(); }

// ---- the book

void Player::play(const QString &id) {
    if (id == m_l.id) { if (!m_play) toggle(); return; }
    const QVariantMap b = m_lib->book(id);
    if (b.isEmpty()) return;
    close(); m_lib->touch(id);
    Listen l; l.id = id; l.title = b["title"].toString(); l.author = b["author"].toString(); l.cover = b["cover"].toString(); l.where = tr("On this device"); l.chapters = b["chapters"].toList();
    for (const QVariant &v : b["files"].toList()) {
        const auto f = v.toMap(); const QString name = f["file"].toString();
        l.parts << Part{m_lib->path(id) + (name.isEmpty() ? QString() : "/" + name), f["id"].toString(), f["length"].toDouble()};
    }
    const auto h = m_lib->heard(id); l.position = h.position; l.at = h.at;
    m_sources->link(l); m_l = l; m_play = true; m_pos = l.position; emit bookChanged(); emit stateChanged(); emit moved();
    const int turn = ++m_asked;
    m_sources->newest(l, [=, this](const Listen &n, const QString &why) { if (turn == m_asked) begin(n, why); });
}
void Player::visit(const QString &id, double s) {
    if (id != m_l.id) { play(id); if (id != m_l.id) return; m_asking = true; m_from = m_pos; }
    else { if (m_from < 0) m_from = m_pos; if (!m_play) toggle(); }
    seek(s);
}
void Player::settle(bool back) {
    const double was = std::exchange(m_from, -1);
    if (was >= 0 && back) seek(was);
    m_touched = true; remember(); emit moved();
}
void Player::playFile(const QString &path, const QString &title, const QString &where, double length) {
    if (path == m_l.id) { if (!m_play) toggle(); return; }
    close();
    m_l.id = path; m_l.title = title; m_l.author = where; m_l.parts << Part{path, {}, length}; m_play = true; m_asked++;
    emit bookChanged(); emit stateChanged(); emit moved(); start();
}
void Player::stream(const QString &item) {
    if (item == m_l.id && m_problem.isEmpty()) { if (!m_play) toggle(); return; }
    close();
    const int turn = ++m_asked;
    m_l.id = item; m_play = true;
    for (const QVariant &v : m_sources->items()) if (v.toMap()["id"] == item) { m_l.title = v.toMap()["title"].toString(); m_l.author = v.toMap()["author"].toString(); }
    m_l.cover = m_sources->covers().value(item).toString(); emit bookChanged(); emit stateChanged(); emit moved();
    m_sources->stream(item, [=, this](const Listen &n, const QString &why) { if (turn == m_asked) begin(n, why); });
}
void Player::begin(Listen l, const QString &problem) {
    if (l.chapters.isEmpty() && l.parts.size() > 1) { // each file is a chapter
        double t = 0; int n = 0;
        for (const Part &p : l.parts) { l.chapters << QVariantMap{{"title", tr("Part %1").arg(++n)}, {"start", t}}; t += p.length; }
    }
    if (std::exchange(m_asking, false) && m_from >= 0) m_from = l.position; // the server may know a newer one
    if (m_touched) l.position = m_pos; // you already moved it yourself
    m_l = l; m_pos = l.position; emit bookChanged(); emit moved();
    if (l.length() > 0 && !m_touched && l.at > m_lib->heard(l.id).at && !m_lib->book(l.id).isEmpty()) m_lib->setHeard(l.id, m_pos, l.at, m_pos / l.length()); // the server knew better: keep that for when it's out of reach
    if (!problem.isEmpty() || l.parts.isEmpty()) return fail(problem.isEmpty() ? tr("This file can't be played") : problem);
    if (m_play) start();
}
void Player::close() {
    if (!active()) return;
    m_asked++; remember(); stop();
    m_l = {}; m_pos = 0; m_from = -1; m_asking = false; m_play = m_touched = false; m_problem.clear(); m_sleep = 0; m_sleepChapter = -1;
    emit bookChanged(); emit stateChanged(); emit moved();
}
void Player::remember() {
    m_since = 0;
    if (!active() || m_l.length() <= 0 || !m_touched || m_from >= 0) return; // nothing heard or moved yet, or only visiting
    const qint64 at = QDateTime::currentMSecsSinceEpoch(); m_l.at = at;
    if (!m_lib->book(m_l.id).isEmpty()) m_lib->setHeard(m_l.id, m_pos, at, qMin(1.0, m_pos / m_l.length()));
    m_sources->report(m_l, m_pos, at);
}
void Player::fail(const QString &why) { remember(); m_problem = why; m_play = false; m_sound = false; m_tick.stop(); emit stateChanged(); }

// ---- the controls

void Player::toggle() {
    if (!active()) return;
    if (m_play) return pause();
    const bool again = !m_problem.isEmpty(); m_problem.clear(); m_play = true;
    if (m_pos >= m_l.length() - 1 && m_l.length() > 0) { m_pos = 0; m_loaded = false; }
    if (again && m_l.parts.value(0).url.startsWith("http")) { // the address may have run out: ask for a new one
        const QString item = m_l.id; const double pos = m_pos; const int turn = ++m_asked; emit stateChanged();
        return m_sources->stream(item, [=, this](Listen n, const QString &why) { if (turn == m_asked) { if (why.isEmpty()) n.position = pos; begin(n, why); } });
    }
    if (m_loaded) { tell({"set_property", "pause", false}); m_tick.start(); } else start();
    emit stateChanged();
}
void Player::pause() { m_play = false; m_sound = false; tell({"set_property", "pause", true}); m_tick.stop(); remember(); emit stateChanged(); }
void Player::setSpeed(double s) { m_speed = qBound(0.5, s, 3.0); tell({"set_property", "speed", m_speed}); emit stateChanged(); }
void Player::sleepAfter(int s) { m_sleep = qMax(0, s); m_sleepChapter = s == -1 ? chapter() : -1; emit moved(); }
void Player::seek(double s) {
    if (m_l.length() <= 0) return;
    s = qBound(0.0, s, qMax(0.0, m_l.length() - 1)); m_sleepChapter = -1;
    double into; const int part = partAt(s, &into); m_pos = s; m_seeks++; m_touched = true; emit moved();
    if (!m_loaded && m_jump < 0) return; // not started yet: load() begins at m_pos
    if (m_loaded && part == m_part) tell({"seek", into, "absolute"});
    else { m_jump = into; m_loaded = false; if (part != m_part) { m_part = part; tell({"playlist-play-index", part}); } }
    m_since = 25; // remember it soon, but not for every tap
}
double Player::before(int part) const { double n = 0; for (int i = 0; i < part; i++) n += m_l.parts[i].length; return n; }
int Player::partAt(double s, double *into) const {
    int i = 0;
    for (; i + 1 < m_l.parts.size() && s >= m_l.parts[i].length; i++) s -= m_l.parts[i].length;
    *into = s; return i;
}
int Player::chapter() const {
    int c = -1;
    for (const QVariant &v : m_l.chapters) { if (v.toMap()["start"].toDouble() > m_pos + 0.5) break; c++; }
    return qMax(0, c);
}

// ---- mpv

void Player::start() {
    m_loaded = false; m_sound = false; m_problem.clear(); emit stateChanged(); m_tick.start();
    if (m_pipe.state() == QLocalSocket::ConnectedState) return load();
    if (m_mpv.state() != QProcess::NotRunning) return; // it is starting
    m_path = QString("%1/quietpage-mpv-%2").arg(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation)).arg(getpid());
    QFile::remove(m_path); m_tries = 0;
    m_mpv.start("mpv", {"--no-config", "--idle", "--no-video", "--audio-display=no", "--no-terminal", "--load-scripts=no", "--ytdl=no", "--tls-verify=yes", "--network-timeout=20", "--audio-client-name=Quietpage", "--demuxer-max-bytes=16MiB", "--demuxer-max-back-bytes=4MiB", "--input-ipc-server=" + m_path});
    m_pipe.connectToServer(m_path);
}
void Player::stop() {
    m_tick.stop(); m_loaded = false; m_sound = false; m_play = false; m_jump = -1;
    m_pipe.abort();
    if (m_mpv.state() != QProcess::NotRunning) { m_mpv.terminate(); if (!m_mpv.waitForFinished(1500)) { m_mpv.kill(); m_mpv.waitForFinished(500); } }
    if (!m_path.isEmpty()) QFile::remove(m_path);
}
void Player::load() {
    tell({"set_property", "http-header-fields", m_l.header.isEmpty() ? QJsonArray() : QJsonArray{m_l.header}});
    tell({"set_property", "speed", m_speed}); tell({"set_property", "pause", true});
    double into; m_part = partAt(m_pos, &into); m_jump = into;
    tell({"stop"});
    for (const Part &p : m_l.parts) tell({"loadfile", p.url, "append"});
    tell({"playlist-play-index", m_part});
}
void Player::tell(const QJsonArray &c, int id) {
    if (m_pipe.state() != QLocalSocket::ConnectedState) return;
    QJsonObject o{{"command", c}}; if (id) o["request_id"] = id;
    m_pipe.write(QJsonDocument(o).toJson(QJsonDocument::Compact) + '\n');
}
void Player::heard(const QJsonObject &o) {
    const QString e = o["event"].toString();
    if (e.isEmpty()) {
        if (o["error"] != "success") return;
        if (o["request_id"].toInt() == AskTime + m_seeks && m_loaded && o["data"].isDouble()) at(before(m_part) + o["data"].toDouble());
        if (o["request_id"].toInt() == AskChapters && m_l.chapters.isEmpty() && o["data"].toArray().size() > 1) {
            for (const auto &v : o["data"].toArray()) m_l.chapters << QVariantMap{{"title", v.toObject()["title"].toString()}, {"start", v.toObject()["time"].toDouble()}};
            emit bookChanged();
        }
    } else if (e == "file-loaded") {
        if (m_jump > 0) tell({"seek", m_jump, "absolute"});
        m_jump = -1; m_loaded = m_touched = true;
        tell({"set_property", "pause", !m_play});
        if (m_l.parts.size() == 1) tell({"get_property", "chapter-list"}, AskChapters);
    } else if (e == "property-change" && o["name"] == "core-idle") {
        const bool sound = m_play && m_loaded && !o["data"].toBool(true);
        if (sound != m_sound) { m_sound = sound; emit stateChanged(); }
    } else if (e == "end-file" && o["reason"] == "error") {
        fail(m_l.parts.value(0).url.startsWith("http") ? tr("The connection was lost. Press play to try again.") : tr("This file can't be played"));
        m_loaded = false; m_jump = -1;
    } else if (e == "end-file" && o["reason"] == "eof") {
        if (m_part + 1 < m_l.parts.size()) { m_part++; m_loaded = false; m_jump = 0; m_seeks++; at(before(m_part)); } // mpv goes on to the next file
        else { at(m_l.length()); pause(); m_loaded = false; m_sleepChapter = -1; m_sleep = 0; emit moved(); }
    }
}
void Player::at(double s) {
    m_pos = s;
    if (m_sleepChapter >= 0 && chapter() > m_sleepChapter) { m_sleepChapter = -1; pause(); }
    emit moved();
}
