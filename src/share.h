// SPDX-License-Identifier: AGPL-3.0-or-later
// A folder on a NAS: SMB, SFTP and WebDAV through rclone, NFS through libnfs's own tools. Only ever reads.
#pragma once
#include <QJsonObject>
#include <QObject>
#include <QProcess>
#include <functional>

struct ShareFile { QString path; qint64 size = 0; };

class Share : public QObject {
public:
    using Listed = std::function<void(const QString &why, const QList<ShareFile> &files)>;
    explicit Share(const QString &data, QObject *parent = nullptr) : QObject(parent), m_data(data) {}
    static QJsonObject parse(const QString &address, const QString &user, QString *why);                             // smb://nas/books and so on
    void prepare(QJsonObject s, const QString &password, std::function<void(const QString &why, QJsonObject s)> then); // packs the password, notes who the server is
    void list(const QJsonObject &s, bool onlyLook, Listed then);                                                      // onlyLook: is it there, and may we in?
    QProcess *copy(const QJsonObject &s, const QString &path, const QString &to, std::function<void(const QString &why)> then);
    static QList<ShareFile> readRclone(const QByteArray &json);
    static QList<ShareFile> readNfs(const QByteArray &text);
private:
    QProcess *run(const QString &program, const QStringList &args, const QProcessEnvironment &env, const QByteArray &input, int seconds, std::function<void(bool ok, const QByteArray &out, const QString &why)> then);
    QProcessEnvironment env(const QJsonObject &s) const;
    QString m_data;
};
