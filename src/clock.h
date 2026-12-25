// SPDX-License-Identifier: AGPL-3.0-or-later
// The tablet's clock, through systemd: time server on or off, time zone, or a time set by hand. Changes ask for your password (permit.h).
#pragma once
#include <QDateTime>
#include <QObject>
#include <QStringList>
#include <QVariantList>

class Clock : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool automatic READ automatic NOTIFY changed)
    Q_PROPERTY(bool synced READ synced NOTIFY changed)
    Q_PROPERTY(QString server READ server NOTIFY changed)
    Q_PROPERTY(QString zone READ zone NOTIFY changed)
    Q_PROPERTY(QStringList zones READ zones CONSTANT)
public:
    explicit Clock(QObject *parent = nullptr);
    bool automatic() const { return m_auto; }
    bool synced() const { return m_synced; }
    QString server() const { return m_server; }
    QString zone() const { return m_zone; }
    QStringList zones() const;
    Q_INVOKABLE void setAutomatic(bool on);
    Q_INVOKABLE void setZone(const QString &zone);
    Q_INVOKABLE void set(int year, int month, int day, int hour, int minute); // needs automatic to be off
public slots:
    void refresh();
signals:
    void changed();
    void zoneChanged();
    void failed(const QString &what);
private:
    void call(const char *method, const QVariantList &args);
    bool m_auto = true, m_synced = false;
    QString m_server, m_zone;
};
