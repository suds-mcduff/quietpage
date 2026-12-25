// SPDX-License-Identifier: AGPL-3.0-or-later
// Drawings: Xournal++ does the drawing, in its own window under our bar, and is steered over the session bus.
#pragma once
#include <QColor>
#include <QObject>
#include <QProcess>
#include <QTimer>
#include <QVariantMap>

class Drawings : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList list READ list NOTIFY changed) // newest first: id, title, cover
    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY stateChanged) // it listens to us now
    Q_PROPERTY(QString name READ name NOTIFY stateChanged)
    Q_PROPERTY(QString tool READ tool NOTIFY stateChanged)
public:
    Drawings(const QString &folder, const QString &share, const QString &cache, QObject *parent = nullptr);
    ~Drawings() override;
    QVariantList list() const;
    bool active() const { return m_app.state() != QProcess::NotRunning; }
    bool ready() const { return !m_bus.isEmpty(); }
    QString name() const { return m_open.chopped(5); }
    QString tool() const { return m_tool; }
    Q_INVOKABLE void create(int width, int height); // a page of this shape
    Q_INVOKABLE void open(const QString &id);
    Q_INVOKABLE bool remove(const QString &id);
    Q_INVOKABLE void keep() { if (active()) act("save"); } // now, without closing
    Q_INVOKABLE void use(const QString &tool); // pen, highlighter or eraser
    Q_INVOKABLE void undo();
    Q_INVOKABLE void clear();
    Q_INVOKABLE void done();                   // saves, closes, and emits closed()
    Q_INVOKABLE void look();                   // saves, then says with idle() whether anything was drawn since the last look
    Q_INVOKABLE void setColours(const QColor &ink, const QColor &paper) { m_ink = ink; m_paper = paper; }
signals:
    void changed();
    void stateChanged();
    void closed();
    void failed(const QString &what);
    void idle(bool nothingNew);
private:
    QString path(const QString &id) const { return m_folder + "/" + id; }
    void find();
    void act(const QString &action, const QVariant &value = {});
    void save(std::function<void()> then);
    void quit();
    void ended();
    QString key(const QString &id) const;
    void thumbs();
    QString m_folder, m_share, m_cache, m_open, m_bus, m_tool = "pen", m_thumb;
    QProcess m_app, m_draw;
    QTimer m_seek, m_auto, m_fit;
    QByteArray m_seen;
    QStringList m_bad;
    QColor m_ink = Qt::black, m_paper = Qt::white;
    int m_tries = 0;
};
