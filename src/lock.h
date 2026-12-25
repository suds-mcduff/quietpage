// SPDX-License-Identifier: AGPL-3.0-or-later
// The screen lock: asks the system (PAM) whether the password is yours.
#pragma once
#include <QObject>

class Lock : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool on READ on NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
public:
    using QObject::QObject;
    bool on() const { return m_on; }
    bool busy() const { return m_busy; }
    QString problem() const { return m_problem; }
    Q_INVOKABLE bool lock(); // false if this system could never unlock it again
    Q_INVOKABLE void unlock(const QString &password);
signals:
    void changed();
private:
    bool m_on = false, m_busy = false;
    QString m_problem;
};
