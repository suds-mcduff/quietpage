// SPDX-License-Identifier: AGPL-3.0-or-later
#include "lock.h"
#include <QFile>
#include <QThread>
#include <cstring>
#include <pwd.h>
#include <security/pam_appl.h>
#include <unistd.h>

static QByteArray service() { // your own rules for Quietpage, else the ones every login shares: Arch and Fedora, Debian, Alpine
    for (const char *s : {"quietpage", "system-auth", "common-auth", "base-auth"}) if (QFile::exists(QString("/etc/pam.d/") + s)) return s;
    return {};
}

struct Talk { QByteArray password; QString said; };
static int answer(int n, const pam_message **m, pam_response **out, void *data) {
    auto *t = static_cast<Talk *>(data); auto *r = static_cast<pam_response *>(calloc(size_t(n), sizeof(pam_response)));
    if (!r) return PAM_BUF_ERR;
    for (int i = 0; i < n; i++) {
        if (m[i]->msg_style == PAM_PROMPT_ECHO_OFF || m[i]->msg_style == PAM_PROMPT_ECHO_ON) r[i].resp = strdup(t->password.constData());
        else t->said += QString::fromLocal8Bit(m[i]->msg).trimmed() + " ";
    }
    *out = r; return PAM_SUCCESS;
}
bool Lock::lock() {
    if (service().isEmpty() || !getpwuid(getuid())) return false;
    m_on = true; m_problem.clear(); emit changed(); return true;
}
void Lock::unlock(const QString &password) {
    if (!m_on || m_busy) return;
    m_busy = true; m_problem.clear(); emit changed();
    auto *t = QThread::create([this, password] { // a wrong password takes seconds to come back
        Talk talk{password.toUtf8(), {}}; pam_conv conv{answer, &talk}; pam_handle_t *h = nullptr;
        const passwd *me = getpwuid(getuid());
        int rc = me ? pam_start(service().constData(), me->pw_name, &conv, &h) : PAM_USER_UNKNOWN;
        if (rc == PAM_SUCCESS) rc = pam_authenticate(h, 0);
        if (h) pam_end(h, rc);
        explicit_bzero(talk.password.data(), size_t(talk.password.size()));
        const QString why = talk.said.trimmed().isEmpty() ? tr("That password isn't right.") : talk.said.trimmed();
        QMetaObject::invokeMethod(this, [this, ok = rc == PAM_SUCCESS, why] { m_busy = false; if (ok) m_on = false; else m_problem = why; emit changed(); });
    });
    connect(t, &QThread::finished, t, &QObject::deleteLater); t->start();
}
