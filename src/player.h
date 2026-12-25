// SPDX-License-Identifier: AGPL-3.0-or-later
// Plays audiobooks through mpv, which only runs while a book is open here. mpv sees one file at a time; this class sees one book.
#pragma once
#include "sources.h"
#include <QLocalSocket>
#include <QProcess>

class Player : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY bookChanged)
    Q_PROPERTY(QVariantMap book READ book NOTIFY bookChanged)     // title, author, cover, where
    Q_PROPERTY(double length READ length NOTIFY bookChanged)      // seconds
    Q_PROPERTY(QVariantList chapters READ chapters NOTIFY bookChanged) // {title, start}
    Q_PROPERTY(bool playing READ playing NOTIFY stateChanged)     // as asked for; may still be waiting for sound
    Q_PROPERTY(bool waiting READ waiting NOTIFY stateChanged)
    Q_PROPERTY(QString problem READ problem NOTIFY stateChanged)
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY stateChanged)
    Q_PROPERTY(double position READ position NOTIFY moved)
    Q_PROPERTY(int chapter READ chapter NOTIFY moved)
    Q_PROPERTY(double from READ from NOTIFY moved)               // your place while listening at a note's, else -1
    Q_PROPERTY(int sleepLeft READ sleepLeft NOTIFY moved)         // seconds, 0: off, -1: end of chapter
public:
    Player(Library *lib, Sources *sources, QObject *parent = nullptr);
    ~Player() override;
    bool active() const { return !m_l.id.isEmpty(); }
    QVariantMap book() const { return {{"title", m_l.title}, {"author", m_l.author}, {"cover", m_l.cover}, {"where", m_l.where}, {"id", m_l.id}}; }
    double length() const { return m_l.length(); }
    QVariantList chapters() const { return m_l.chapters; }
    bool playing() const { return m_play; }
    bool waiting() const { return m_play && m_problem.isEmpty() && !m_sound; }
    QString problem() const { return m_problem; }
    double speed() const { return m_speed; }
    void setSpeed(double s);
    double position() const { return m_pos; }
    int chapter() const;
    int sleepLeft() const { return m_sleepChapter >= 0 ? -1 : m_sleep; }

    Q_INVOKABLE void play(const QString &id);         // a book on the tablet
    Q_INVOKABLE void stream(const QString &item);     // one from the server being browsed
    Q_INVOKABLE void playFile(const QString &path, const QString &title, const QString &where, double length); // anything else, such as a voice memo
    double from() const { return m_from; }
    Q_INVOKABLE void visit(const QString &id, double seconds); // your place is kept until settle()
    Q_INVOKABLE void settle(bool back);
    Q_INVOKABLE void hush() { if (m_play) pause(); }
    Q_INVOKABLE void toggle();
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void skip(double by) { seek(m_pos + by); }
    Q_INVOKABLE void sleepAfter(int seconds);         // 0: off, -1: end of chapter
    Q_INVOKABLE void close();
signals:
    void bookChanged();
    void stateChanged();
    void moved();
private:
    void begin(Listen l, const QString &problem);
    void start();                                     // runs mpv if needed and loads the book at m_pos
    void stop();
    void load();
    void tell(const QJsonArray &command, int id = 0);
    void heard(const QJsonObject &o);
    void at(double seconds);
    void remember();
    void fail(const QString &why);
    void pause();
    int partAt(double seconds, double *into) const;
    double before(int part) const;

    Library *m_lib; Sources *m_sources;
    Listen m_l;
    QProcess m_mpv; QLocalSocket m_pipe; QString m_path;
    QTimer m_tick;
    bool m_play = false, m_sound = false, m_loaded = false, m_touched = false, m_asking = false;
    double m_pos = 0, m_speed = 1, m_jump = -1, m_from = -1;
    int m_part = 0, m_seeks = 0, m_asked = 0, m_sleep = 0, m_sleepChapter = -1, m_since = 0, m_tries = 0;
    QString m_problem;
};
