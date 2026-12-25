// SPDX-License-Identifier: AGPL-3.0-or-later
// Notes: one plain Markdown file each, so any other app can read them. A quote from a book sits on top as "> " lines.
// Where a note belongs (book, place, voice memo) is a few "---" lines before that, as Obsidian and others do. A notebook is a folder.
#pragma once
#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QVariantMap>

class Notes : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList list READ list NOTIFY changed) // newest first: id, notebook, quote, source, text, when, and what is known of: book, title, audio, chapter, within, time, memo
    Q_PROPERTY(QStringList notebooks READ notebooks NOTIFY changed)
public:
    explicit Notes(const QString &folder, QObject *parent = nullptr);
    QVariantList list() const;
    QStringList notebooks() const;
    Q_INVOKABLE QVariantMap note(const QString &id) const;
    Q_INVOKABLE QString add(const QString &quote = {}, const QString &source = {}, const QVariantMap &spot = {}, const QString &notebook = {}); // nothing is written until there is something to keep
    Q_INVOKABLE bool write(const QString &id, const QString &text);                 // a note with nothing in it is thrown away
    Q_INVOKABLE bool link(const QString &id, const QString &memo);
    Q_INVOKABLE bool remove(const QString &id);
    Q_INVOKABLE QString file(const QString &id, const QString &notebook);           // moves it, empty: out of its notebook; the new id, or empty if that failed
    Q_INVOKABLE bool addNotebook(const QString &name);
    Q_INVOKABLE bool renameNotebook(const QString &from, const QString &to);
    Q_INVOKABLE bool removeNotebook(const QString &name);                           // its notes stay; false if other files are left in it
    void relink(const QString &memo, const QString &to);                            // a memo has a new name, or is gone
signals:
    void changed();
private:
    QString path(const QString &id) const;
    bool save(const QString &id, const QVariantMap &n, bool quietly = false);       // quietly: it keeps its date
    QString m_folder;
    QHash<QString, QVariantMap> m_new; // not written yet
    struct Read { QDateTime when; qint64 size; QVariantMap note; };
    mutable QHash<QString, Read> m_read; // so hundreds of notes aren't read again for each change
};
