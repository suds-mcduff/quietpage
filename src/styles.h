// SPDX-License-Identifier: AGPL-3.0-or-later
// Fonts and themes: the ones that come with Quietpage, plus the ones added from files.
#pragma once
#include <QColor>
#include <QObject>
#include <QStringList>
#include <QVariantMap>

QVariantMap readBase16(const QByteArray &yaml, QString *why = nullptr); // name, author, c; empty if it isn't usable

class Styles : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList fonts READ fonts NOTIFY changed)   // id, name, family
    Q_PROPERTY(QVariantList themes READ themes NOTIFY changed) // id, name, from, grey, c
public:
    Styles(const QString &app, const QString &data, const QStringList &look, QObject *parent = nullptr);
    QVariantList fonts() const { return m_fonts; }
    QVariantList themes() const { return m_themes; }
    Q_INVOKABLE QVariantList files(const QString &kind) const; // what can be added: name, where, files, have, why
    Q_INVOKABLE QString terminal(const QColor &paper, const QColor &ink, const QColor &mute) const; // writes a colour scheme for the terminal, returns its name
    Q_INVOKABLE bool remove(const QString &kind, const QString &id); // only what was added: 'mine' is set on those
    Q_INVOKABLE bool add(const QString &kind, const QString &name, const QStringList &files);
signals:
    void changed();
private:
    void addFont(const QString &id, const QString &name, const QString &file);
    void addTheme(const QString &file);
    bool has(const QVariantList &in, const char *key, const QString &value) const;
    QString m_data;
    QStringList m_look;
    QVariantList m_fonts, m_themes;
};
