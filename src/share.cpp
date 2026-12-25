// SPDX-License-Identifier: AGPL-3.0-or-later
#include "share.h"
#include "library.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>

static QString plain(const QString &err) { // what went wrong, in words
    const auto has = [&](std::initializer_list<const char *> l) { for (const char *s : l) if (err.contains(QLatin1String(s), Qt::CaseInsensitive)) return true; return false; };
    if (has({"key mismatch", "key is unknown"})) return Share::tr("This server isn't the one you added: its identity changed. If you know why, remove it and add it again.");
    if (has({"401", "unable to authenticate", "logon", "password", "permission denied, please", "NT_STATUS_ACCESS", "not allowed", "access is denied", "MNT3ERR_ACCES", "ACCES"})) return Share::tr("The server said no. Check the username and password, and that this device is allowed in.");
    if (has({"mount_cb"})) return Share::tr("The server doesn't offer that folder. Check its name, and that this device is allowed in.");
    if (has({"no such host", "refused", "timeout", "timed out", "unreachable", "no route", "failed to connect", "failed to mount", "socket", "EOF"})) return Share::tr("Can't reach that share.");
    if (has({"not found", "bad network name", "404", "no such file", "doesn't exist", "NOENT"})) return Share::tr("There's no such folder on that server.");
    const QStringList lines = err.trimmed().split('\n');
    return lines.last().isEmpty() ? Share::tr("Something went wrong.") : lines.last().right(160);
}

QJsonObject Share::parse(const QString &address, const QString &user, QString *why) {
    QUrl u(address.trimmed(), QUrl::TolerantMode); const QString proto = u.scheme().toLower(); QString path = QDir::cleanPath("/" + u.path(QUrl::FullyDecoded));
    if (!u.isValid() || u.host().isEmpty() || u.host().startsWith('-') || !QStringList{"smb", "nfs", "sftp", "https", "http"}.contains(proto)) { *why = tr("That address doesn't look right."); return {}; }
    if (path == "/" && proto == "smb") { *why = tr("Add the share's name, like nas/books."); return {}; }
    if (path == "/" && proto == "nfs") { *why = tr("Add the exported folder, like nas/export/books."); return {}; }
    if (path == "/") path.clear();
    QUrl shown; shown.setScheme(proto); shown.setHost(u.host()); shown.setPort(u.port()); shown.setPath(path);
    return {{"type", "share"}, {"proto", proto}, {"host", u.host()}, {"port", u.port()}, {"path", path}, {"user", user.trimmed()}, {"addr", shown.toString(QUrl::PrettyDecoded)}, {"url", shown.toString(QUrl::FullyEncoded)}, {"name", path.isEmpty() ? u.host() : path.section('/', -1)}};
}
QProcess *Share::run(const QString &program, const QStringList &args, const QProcessEnvironment &env, const QByteArray &input, int seconds, std::function<void(bool, const QByteArray &, const QString &)> then) {
    auto *p = new QProcess(this); p->setProcessEnvironment(env);
    connect(p, &QProcess::finished, this, [=](int code, QProcess::ExitStatus st) { p->deleteLater(); const bool ok = st == QProcess::NormalExit && code == 0; then(ok, p->readAllStandardOutput(), ok ? QString() : plain(st == QProcess::CrashExit ? "timed out" : QString::fromUtf8(p->readAllStandardError()))); });
    connect(p, &QProcess::errorOccurred, this, [=](QProcess::ProcessError e) { if (e == QProcess::FailedToStart) { p->deleteLater(); then(false, {}, tr("%1 isn't installed").arg(QFileInfo(program).fileName())); } });
    if (seconds) QTimer::singleShot(seconds * 1000, p, &QProcess::kill);
    p->start(program, args); p->write(input); p->closeWriteChannel();
    return p;
}
// Settings travel in the environment: on the command line, other programs could read them.
QProcessEnvironment Share::env(const QJsonObject &s) const {
    QProcessEnvironment e = QProcessEnvironment::systemEnvironment(); const QString proto = s["proto"].toString(), user = s["user"].toString(); const int port = s["port"].toInt(-1);
    const auto set = [&](const char *k, const QString &v) { if (!v.isEmpty()) e.insert(QString("RCLONE_CONFIG_S_") + k, v); };
    e.insert("RCLONE_CONFIG", "/dev/null");
    if (proto.startsWith("http")) { set("TYPE", "webdav"); set("URL", s["url"].toString()); set("VENDOR", "other"); }
    else { set("TYPE", proto); set("HOST", s["host"].toString()); if (port > 0) set("PORT", QString::number(port)); }
    if (proto == "smb" && user.contains('\\')) { set("DOMAIN", user.section('\\', 0, 0)); set("USER", user.section('\\', 1)); }
    else set("USER", proto == "smb" && user.isEmpty() ? QStringLiteral("guest") : user);
    set("PASS", s["pass"].toString());
    if (proto == "sftp") {
        const QString known = m_data + "/known-" + s["id"].toString(); QFile f(known);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) f.write(s["hostkey"].toString().toUtf8());
        set("KNOWN_HOSTS_FILE", known); set("SHELL_TYPE", "none");
    }
    return e;
}
void Share::prepare(QJsonObject s, const QString &password, std::function<void(const QString &, QJsonObject)> then) {
    const auto identify = [=, this](QJsonObject s) {
        if (s["proto"] != "sftp") return then({}, s);
        run("ssh-keyscan", {"-T", "8", "-p", QString::number(s["port"].toInt() > 0 ? s["port"].toInt() : 22), "--", s["host"].toString()}, QProcessEnvironment::systemEnvironment(), {}, 20, [=](bool, const QByteArray &out, const QString &) {
            QByteArray keys; for (const QByteArray &l : out.split('\n')) if (!l.isEmpty() && !l.startsWith('#')) keys += l + "\n";
            QJsonObject t = s; t["hostkey"] = QString::fromUtf8(keys);
            then(keys.isEmpty() ? tr("Can't reach that share.") : QString(), t);
        });
    };
    if (password.isEmpty() || s["proto"] == "nfs") return identify(s);
    run("rclone", {"obscure", "-"}, QProcessEnvironment::systemEnvironment(), password.toUtf8(), 20, [=](bool ok, const QByteArray &out, const QString &why) {
        QJsonObject t = s; t["pass"] = QString::fromLatin1(out).trimmed(); // rclone's own packing. Not secret by itself, so the file is for your eyes only
        if (ok) identify(t); else then(why, t);
    });
}
static QString remote(const QJsonObject &s, const QString &path = {}) {
    const QString p = s["proto"].toString();
    if (p.startsWith("http")) return "s:" + path;
    const QString base = s["path"].toString(); // an SFTP path is from the root, an SMB one starts with the share
    return "s:" + (p == "smb" ? base.mid(1) : base) + (path.isEmpty() ? QString() : "/" + path);
}
static QString nfs(const QJsonObject &s, const QString &path = {}) {
    const int port = s["port"].toInt(-1);
    return QString("nfs://%1%2%3%4").arg(s["host"].toString(), s["path"].toString(), path.isEmpty() ? QString() : "/" + path, port > 0 ? QString("?nfsport=%1&mountport=%1").arg(port) : QString());
}
QList<ShareFile> Share::readRclone(const QByteArray &json) {
    QList<ShareFile> l; for (const auto &v : QJsonDocument::fromJson(json).array()) { const auto o = v.toObject(); if (!o["IsDir"].toBool()) l << ShareFile{o["Path"].toString(), o["Size"].toInteger()}; }
    return l;
}
QList<ShareFile> Share::readNfs(const QByteArray &text) { // "-rw-r--r--  1     0     0            6 Some Author/book.epub"
    static const QRegularExpression re("^-\\S+\\s+\\d+\\s+\\d+\\s+\\d+\\s+(\\d+) (.+)$");
    QList<ShareFile> l; for (const QString &line : QString::fromUtf8(text).split('\n')) if (const auto m = re.match(line); m.hasMatch()) l << ShareFile{m.captured(2), m.captured(1).toLongLong()};
    return l;
}
void Share::list(const QJsonObject &s, bool onlyLook, Listed then) {
    const bool isNfs = s["proto"] == "nfs"; QStringList args;
    if (isNfs) { if (!onlyLook) args << "-R"; args << nfs(s); }
    else args << "lsjson" << remote(s) << "--no-mimetype" << "--no-modtime" << "--retries" << "1" << "--low-level-retries" << "2" << "--contimeout" << "10s" << "--timeout" << "30s" << (onlyLook ? QStringList{"--max-depth", "1"} : QStringList{"-R", "--files-only", "--fast-list"});
    run(isNfs ? "nfs-ls" : "rclone", args, env(s), {}, onlyLook ? 30 : 90, [=](bool ok, const QByteArray &out, const QString &why) {
        QList<ShareFile> l;
        if (ok) for (const ShareFile &f : isNfs ? readNfs(out) : readRclone(out)) {
            const QString p = f.path; // the names come from the server: none may point outside the folder, or hide
            if (!p.startsWith('/') && !p.split('/').contains("..") && !p.contains("/.") && !p.startsWith('.') && (Library::reads(p, true) || Library::reads(p, false))) l << f;
        }
        then(why, l);
    });
}
QProcess *Share::copy(const QJsonObject &s, const QString &path, const QString &to, std::function<void(const QString &)> then) {
    const bool isNfs = s["proto"] == "nfs";
    return run(isNfs ? "nfs-cp" : "rclone", isNfs ? QStringList{nfs(s, path), to} : QStringList{"copyto", remote(s, path), to, "--retries", "2", "--contimeout", "10s", "--timeout", "30s", "--inplace"}, env(s), {}, 0, [=](bool, const QByteArray &, const QString &why) { then(why); });
}
