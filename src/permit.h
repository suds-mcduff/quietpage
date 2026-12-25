// SPDX-License-Identifier: AGPL-3.0-or-later
// Asks for your password when the system wants it, for example before changing the clock. This is the job of a
// "polkit agent"; a desktop has one of its own, a bare session has none. The password goes to polkit's own
// checker, and is not kept.
#pragma once
#include <QPointer>
#include <polkitqt1-agent-listener.h>
#include <polkitqt1-agent-session.h>

class Permit : public PolkitQt1::Agent::Listener {
    Q_OBJECT
    Q_PROPERTY(bool asking READ asking NOTIFY changed)
    Q_PROPERTY(QString why READ why NOTIFY changed)
    Q_PROPERTY(QString problem READ problem NOTIFY changed)
public:
    explicit Permit(QObject *parent = nullptr) : Listener(parent) {}
    bool start(); // for this login session
    bool asking() const { return m_result; }
    QString why() const { return m_why; }
    QString problem() const { return m_problem; }
    Q_INVOKABLE void answer(const QString &password);
    Q_INVOKABLE void refuse();
    void initiateAuthentication(const QString &action, const QString &message, const QString &icon, const PolkitQt1::Details &details, const QString &cookie, const PolkitQt1::Identity::List &who, PolkitQt1::Agent::AsyncResult *result) override;
    bool initiateAuthenticationFinish() override { return true; }
    void cancelAuthentication() override { refuse(); }
signals:
    void changed();
private:
    void begin();
    void end();
    PolkitQt1::Agent::AsyncResult *m_result = nullptr;
    QPointer<PolkitQt1::Agent::Session> m_session;
    PolkitQt1::Identity m_who;
    QString m_why, m_problem, m_cookie, m_password;
    bool m_waiting = false; // it wants the password now
};
