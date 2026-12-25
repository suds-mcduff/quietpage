// SPDX-License-Identifier: AGPL-3.0-or-later
// Voice memos: one Opus file each in a plain folder, recorded by ffmpeg from the default microphone.
#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QProcess>
#include <QVariantList>

class Memos : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList list READ list NOTIFY changed) // newest first: id, title, when, length (-1: not known yet)
    Q_PROPERTY(bool recording READ recording NOTIFY recordingChanged)
    Q_PROPERTY(double elapsed READ elapsed NOTIFY heard)   // seconds
    Q_PROPERTY(double level READ level NOTIFY heard)       // 0..1, how loud it is now
public:
    explicit Memos(const QString &folder, QObject *parent = nullptr);
    ~Memos() override;
    QVariantList list() const;
    bool recording() const { return m_rec.state() != QProcess::NotRunning; }
    double elapsed() const { return recording() ? m_for.elapsed() / 1000.0 : 0; }
    double level() const { return m_level; }
    Q_INVOKABLE QString path(const QString &id) const; // empty if that isn't one of them
    Q_INVOKABLE QString record(const QString &about = {}); // the new memo's id, named after what it is about; empty if one is being recorded
    Q_INVOKABLE void stop();
    Q_INVOKABLE bool remove(const QString &id);
    Q_INVOKABLE bool rename(const QString &id, const QString &title);
signals:
    void changed();
    void recordingChanged();
    void heard();
    void failed(const QString &what);
    void kept(const QString &title);
    void renamed(const QString &id, const QString &to); // empty: gone
private:
    void measure();
    QString m_folder, m_now, m_measured;
    QProcess m_rec, m_probe;
    QElapsedTimer m_for;
    QHash<QString, double> m_length;
    double m_level = 0;
};
