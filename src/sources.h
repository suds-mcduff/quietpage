// SPDX-License-Identifier: AGPL-3.0-or-later
// Audiobookshelf, Jellyfin and network shares: sign in, browse, download, stream, and keep your place in step.
#pragma once
#include "share.h"
#include <QDateTime>
#include <QFile>
#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <QVariantMap>
#include <functional>
#include <memory>

class Library;

struct Part { QString url, id; double length = 0; }; // url: a web address or a file on the tablet
struct Listen {                                      // an audiobook, ready to play
    QString id, title, author, cover, where, src, item;
    QList<Part> parts;
    QVariantList chapters; // {title, start}
    QString header;        // sent with every request for its parts
    double position = 0;
    qint64 at = 0;         // when that position was reached, ms
    double length() const { double n = 0; for (const Part &p : parts) n += p.length; return n; }
};

class Sources : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList list READ list NOTIFY listChanged)          // id, type, name, addr, state: "" (not tried yet) | "ok" | "signin" | "offline"
    Q_PROPERTY(bool busy READ busy NOTIFY signInChanged)
    Q_PROPERTY(QString code READ code NOTIFY signInChanged)             // Quick Connect code to approve
    Q_PROPERTY(QString problem READ problem NOTIFY signInChanged)
    Q_PROPERTY(QStringList libraries READ libraries NOTIFY browsed)
    Q_PROPERTY(int library READ library NOTIFY browsed)
    Q_PROPERTY(QVariantList items READ items NOTIFY browsed)
    Q_PROPERTY(bool loading READ loading NOTIFY browsed)
    Q_PROPERTY(QString message READ message NOTIFY browsed)
    Q_PROPERTY(QVariantMap downloads READ downloads NOTIFY downloadsChanged) // item id -> percent
    Q_PROPERTY(QVariantMap covers READ covers NOTIFY coversChanged)     // item id -> picture key
public:
    Sources(Library *lib, const QString &data, const QString &cache, QObject *parent = nullptr);
    ~Sources() override;
    QVariantList list() const;
    bool busy() const { return m_busy; }
    QString code() const { return m_code; }
    QString problem() const { return m_problem; }
    QStringList libraries() const;
    int library() const { return m_library; }
    QVariantList items() const { return m_items; }
    bool loading() const { return m_loading; }
    QString message() const { return m_message; }
    QVariantMap downloads() const;
    Q_PROPERTY(QString fetching READ fetching NOTIFY downloadsChanged) // the title of the one arriving now
    QString fetching() const;
    QVariantMap covers() const { return m_covers; }

    Q_INVOKABLE void signIn(const QString &type, const QString &address, const QString &user = {}, const QString &password = {});
    Q_INVOKABLE void addShare(const QString &address, const QString &user = {}, const QString &password = {});
    Q_INVOKABLE void cancelSignIn();
    Q_INVOKABLE void remove(const QString &src);
    Q_INVOKABLE void browse(const QString &src);
    Q_INVOKABLE void pick(int library);
    Q_INVOKABLE void wantCover(const QString &item);
    Q_INVOKABLE QString local(const QString &item) const; // the downloaded copy's id in the library, or empty
    Q_INVOKABLE void download(const QString &item);
    Q_INVOKABLE void cancelDownload(const QString &item);

    using Ready = std::function<void(const Listen &, const QString &problem)>;
    void stream(const QString &item, Ready ready);      // an item of the source being browsed
    void link(Listen &l) const;                         // which source a downloaded one came from, if any
    Q_INVOKABLE void checkPlace(const QString &id);     // did you read on elsewhere? Answers with placeFound
    void leftOff(const QString &id, double progress, int chapter, int page, bool fixed); // where you are in a book
    void newest(Listen l, Ready ready);                 // is the server further on?
    void moved(const QString &id, const QString &to);   // a downloaded one has a new place in the library
    void report(const Listen &l, double position, qint64 at); // kept and sent later if the server can't be reached
    bool unsent(const QString &src, const QString &item) const { return m_state["pending"].toObject().contains(src + "|" + item); }
signals:
    void listChanged();
    void signInChanged();
    void added(const QString &src);
    void browsed();
    void downloadsChanged();
    void coversChanged();
    void say(const QString &what);
    void placeFound(const QString &id, double progress, int chapter, int page, const QDateTime &when); // -1 for what the server doesn't say

private:
    using Done = std::function<void(int status, const QJsonObject &body)>; // status 0: no answer
    struct Fetch { QString path, name; double length = 0; qint64 size = 0; };
    struct Download { QString src, item, folder; QVariantMap about; QList<Fetch> files; QJsonArray chapters, ids; int at = 0; qint64 done = 0, total = 0; bool share = false; };
    QJsonObject source(const QString &id) const;
    void keep(const QJsonObject &s);
    void save();
    void setState(const QString &src, const QString &state);
    QNetworkRequest request(const QJsonObject &s, const QString &path) const;
    void send(QNetworkRequest r, const QByteArray &method, const QJsonObject &body, Done done);
    void call(const QString &src, const QByteArray &method, const QString &path, const QJsonObject &body, Done done, bool again = true);
    void refresh(const QString &src, std::function<void(bool)> then);
    void fail(const QString &why);
    void finishSignIn(QJsonObject s);
    void showShare();
    void queue(const QString &key, const QJsonObject &place);
    void poll(const QJsonObject &s, const QString &secret, int turn);
    void fetchItems(const QString &src, const QString &library, int from, QJsonArray sofar, int turn);
    void show(const QString &src, const QJsonArray &raw, const QHash<QString, double> &progress);
    void details(const QString &src, const QString &item, std::function<void(const QJsonObject &)> then);
    void next();
    void fetch();
    void stopDownload(const QString &why);
    void finishDownload();
    void flush();
    void push(const QString &key, const QJsonObject &p);

    Library *m_lib;
    QString m_file, m_cache;
    QJsonObject m_state; // device, sources, links (library id -> source and item), pending (places to send)
    QNetworkAccessManager m_net;
    QHash<QString, QString> m_states;
    QHash<QString, QList<std::function<void(bool)>>> m_refreshing;
    bool m_busy = false, m_loading = false;
    QString m_code, m_problem, m_open, m_message;
    int m_try = 0, m_turn = 0, m_library = 0;
    QList<QPair<QString, QString>> m_libs;
    QVariantList m_items;
    QHash<QString, QJsonObject> m_raw;
    QVariantMap m_covers;
    QSet<QString> m_asked, m_sending;
    QHash<QString, int> m_sentPart;
    std::unique_ptr<Download> m_now;
    QList<Download> m_queue;
    QNetworkReply *m_get = nullptr;
    Share m_share;
    QProcess *m_copy = nullptr;
    QTimer m_copied;
    QList<ShareFile> m_files; // on the share being browsed
    QFile m_out;
    QTimer m_flush;
};
