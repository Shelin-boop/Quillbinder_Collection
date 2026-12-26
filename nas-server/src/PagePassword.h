#pragma once
// The setup page's password, and how often one may be tried.
//
// The password comes from the container's settings (QUILLBINDER_PASSWORD), or the server makes one and shows it in its log. Of one it
// made only a salted hash is kept (PBKDF2-SHA-256). As long as nobody has logged in with it, every start makes a new one and shows it:
// so it cannot be missed, and none that was never used stays valid.
#include <QByteArray>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QString>

namespace qbns {

class PagePassword
{
public:
    static constexpr int kMinLength = 8;
    explicit PagePassword(const QString &file) : m_file(file) {}
    // `fromSettings`: the password of the container's settings ("" = none; one that is too short is not taken: *tooShort). Returns the
    // password to show in the log ("" = none is to be shown). False in *ok when the file cannot be written.
    QString prepare(const QString &fromSettings, bool *tooShort, QString *error);
    bool check(const QString &given) const;
    void used(); // somebody logged in: a password the server made is kept from now on

    static QString make(); // "abcd-efgh-jkmn-pqrs": 16 letters and digits that cannot be mistaken for each other (about 79 bits)

private:
    void take(const QString &password);
    bool save(bool used, QString *error) const;
    QString m_file;
    QByteArray m_salt, m_hash;
    bool m_made = false, m_used = false;
};

// Wrong passwords: five from one address, then that address waits; forty from all together, then every login waits (a login that is
// there already goes on).
class LoginLimit
{
public:
    static constexpr int kPerAddress = 5;
    static constexpr int kInAll = 40;
    static constexpr qint64 kSpanMs = 15 * 60 * 1000; // wrong ones older than this do not count
    static constexpr qint64 kWaitMs = 5 * 60 * 1000;  // the wait after the last one
    // how long the address has to wait yet (0 = it may try)
    qint64 waitMs(const QHostAddress &from, qint64 now);
    void wrong(const QHostAddress &from, qint64 now);
    void right(const QHostAddress &from) { m_wrong.remove(from.toString()); }

private:
    QHash<QString, QList<qint64>> m_wrong;
    QList<qint64> m_all;
};

// a comparison whose time does not tell where two values differ
bool sameBytes(const QByteArray &a, const QByteArray &b);
QByteArray randomToken(); // 64 hex digits

} // namespace qbns
