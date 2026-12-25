// SPDX-License-Identifier: AGPL-3.0-or-later
#include "permit.h"
#include <polkitqt1-subject.h>
#include <unistd.h>

using namespace PolkitQt1;

bool Permit::start() { return registerListener(UnixSessionSubject(getpid()), "/quietpage/permit"); }
void Permit::initiateAuthentication(const QString &, const QString &message, const QString &, const Details &, const QString &cookie, const Identity::List &who, Agent::AsyncResult *result) {
    if (m_result || who.isEmpty()) { result->setError("busy"); result->setCompleted(); return; }
    m_who = who.first();
    for (Identity i : who) if (i.toString().startsWith("unix-user:") && i.toUnixUserIdentity().uid() == getuid()) m_who = i; // yourself, if you're an administrator
    m_result = result; m_why = message; m_cookie = cookie; m_problem.clear(); begin(); emit changed();
}
void Permit::begin() { // each session is good for one try
    m_waiting = false; m_password.clear();
    auto *s = new Agent::Session(m_who, m_cookie, m_result, this); m_session = s;
    connect(s, &Agent::Session::request, this, [this, s](const QString &, bool) { if (s != m_session) return; if (m_password.isEmpty()) m_waiting = true; else s->setResponse(std::exchange(m_password, {})); });
    connect(s, &Agent::Session::showError, this, [this, s](const QString &t) { if (s == m_session) { m_problem = t; emit changed(); } });
    connect(s, &Agent::Session::completed, this, [this, s](bool ok) {
        s->deleteLater(); if (s != m_session) return;
        if (ok) return end();
        if (m_problem.isEmpty()) m_problem = tr("That password isn't right.");
        begin(); emit changed();
    });
    s->initiate();
}
void Permit::answer(const QString &password) {
    if (!m_session) return;
    m_problem.clear(); emit changed();
    if (std::exchange(m_waiting, false)) m_session->setResponse(password); else m_password = password;
}
void Permit::refuse() { if (!m_result) return; if (auto *s = m_session.data()) { m_session.clear(); s->cancel(); s->deleteLater(); } end(); }
void Permit::end() { m_session.clear(); m_password.clear(); if (auto *r = std::exchange(m_result, nullptr)) r->setCompleted(); emit changed(); }
