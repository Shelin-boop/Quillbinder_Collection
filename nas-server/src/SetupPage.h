#pragma once
// The server's setup page (0.111.0): one page in the browser, in English or German by the browser's language. It shows the devices, the
// projects (their titles and states, never a word of their text), the free space and the last messages, and it lets a new device in.
// A second page, /locks, sets up the locks of the encrypted projects (0.112.0, Locks.h).
//
// It is plain HTTP for the home network (the manual says what that means), so it is built to be hard to misuse all the same:
//   - only addresses of a private network or a VPN get an answer, and only when the page is opened by the server's address or a name of
//     the home network (a page of the internet cannot reach it under a name of its own);
//   - everything but the login needs the password; wrong ones are limited (PagePassword.h);
//   - a login is a cookie that scripts cannot read and other sites do not send; every button carries a token of the login besides, and
//     a form that another page sends is refused;
//   - nothing secret stands in an address, and the answers may not be kept, framed or given foreign content (HttpServer.cpp).
#include "HttpServer.h"
#include "Locks.h"
#include "NasServer.h"
#include "PagePassword.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QTranslator>

namespace qbns {

class SetupPage : public QObject
{
    Q_OBJECT
public:
    SetupPage(NasServer *server, Locks *locks, PagePassword *password, QObject *parent = nullptr);
    HttpAnswer handle(const HttpRequest &r);

    // whose requests are taken at all: a private address, or this computer
    static bool allowedFrom(const QHostAddress &from);
    // the name in the address line is an IP address, a name without a dot, or one of the endings that home networks use
    static bool allowedHost(const QByteArray &host);
    // the address of the NAS as it stands in the address line, when it is a number (IPv4) and not this computer itself; empty for a name
    static QString addressIn(const QByteArray &host);
    // the form was sent by this page and by no other
    static bool ownForm(const HttpRequest &r);
    // "de" or "en"
    static QString languageOf(const QByteArray &acceptLanguage);

    static constexpr qint64 kSessionMs = 12 * 60 * 60 * 1000; // a login that is not used ends after this
    static constexpr int kMaxSessions = 20;
    void setClock(std::function<qint64()> clock) { m_now = std::move(clock); } // the checks

signals:
    void logged(const QString &text);

private:
    struct Session {
        QByteArray token; // in every form
        qint64 used = 0;
        QString note;     // what the last button did, shown once
        QHash<QString, QString> typed; // on the page /locks, while the key file is looked for (without the password)
    };
    QString t(const char *text) const;
    QString when(const QDateTime &at) const;
    QString size(qint64 bytes) const;
    HttpAnswer page(const QString &body, bool live) const;
    HttpAnswer refused(int status, const char *text) const;
    HttpAnswer go(const QByteArray &where) const;
    HttpAnswer login(const HttpRequest &r);
    HttpAnswer loginPage(const QString &problem, int status) const;
    HttpAnswer action(const HttpRequest &r, Session &s);
    QString button(const Session &s, const char *path, const QString &text, const QHash<QString, QString> &fields = {}, bool main = false) const;
    QString live(const Session &s) const;
    QString pairing(const Session &s) const;
    QString devices(const Session &s) const;
    QString projects(const Session &s) const;
    void projectsOf(const Session &s, NasServer *server, QString *list) const;
    NasServer *hostOf(const QString &project) const; // which of the two servers has it
    // ---- the encrypted projects (0.112.0)
    QString locks(const Session &s) const;            // their part of the page
    QString changeAsked(const Session &s) const;      // 0.115.0: ... while the devices are asked for a yes to other locks
    QString startOver(const Session &s, const QStringList &names) const; // ... and what to do when none of them (`names`) is left
    QString locksForm(const Session &s) const;        // the page /locks
    QString locksLive(const Session &s) const;        // ... and what changes on it
    HttpAnswer locksAction(const HttpRequest &r, Session &s);
    QString fileText(Locks::FileState s) const;
    QString tokenText() const;                        // of the lock "token", while it is not open
    QString tokensLive(const Session &s) const;       // the tokens on the page /locks
    QString deviceText(const QString &state) const;
    QString space() const;
    QString messages() const;
    void useLanguage(const QString &language);
    Session *sessionOf(const HttpRequest &r);

    NasServer *m_server;
    Locks *m_locks;
    PagePassword *m_password;
    LoginLimit m_limit;
    QHash<QByteArray, Session> m_sessions;
    QTranslator m_german;              // the page's own texts
    QTranslator m_program, m_qt;       // the texts of Live Sync itself (its messages), in the language of whoever looks at the page
    QString m_language = QStringLiteral("en");   // of the request that is answered now
    QString m_address;                           // ... and the address of the NAS that it was sent to (addressIn)
    QString m_installed = QStringLiteral("en");
    QElapsedTimer m_clock;
    std::function<qint64()> m_now;
};

} // namespace qbns
