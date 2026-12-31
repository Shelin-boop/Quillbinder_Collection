#pragma once
// The locks of the server's encrypted projects (0.112.0), as a file: <data>/encrypted/locks.json.
//
// What an encrypted project needs of the server are two secrets: the key of the device identity under which it hosts encrypted projects,
// and the passphrase of its OpenPGP key. Both are in this file, sealed with a random key K. K itself is in the file as well, sealed with a
// key that is made from one share of every lock the writer has chosen. All of them have to be there (a logical AND), and no share is on
// the NAS:
//   devices   the share is in the file as an OpenPGP message to the keys of the devices that the writer has allowed (0.113.0: each device's own key;
//             0.112.1: the writer's key on it; before: one key). Any one of them opens it and gives it back.
//   file      the share is in the file, sealed with the secret that stands in the key file. The key file lies on another device.
//   token     the share is in the file once for each token, sealed with a key that nobody can compute without this token (Token.h).
// K is besides in the file as an OpenPGP message to the same keys: the Emergency Opening. (A device of before 0.113 has no key of its own; there the
// recovery key opens it, too.)
//
// So a NAS that is switched off, or a copy of its folders, says nothing about the texts. Whenever the locks are changed there is a new K
// and new shares; the two secrets stay, so the projects need not be encrypted again.
#include "Token.h"

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QString>
#include <QStringList>
#include <optional>

namespace qbns {

class LockBox
{
public:
    static constexpr const char *kDevices = "devices", *kFile = "file", *kToken = "token";

    // where the key file lies
    struct Place {
        QString address;  // smb://name/share/folder/file, http://name/path, or (the checks) a path of this computer
        QString user, password;
        bool operator==(const Place &o) const { return address == o.address && user == o.user && password == o.password; }
    };
    struct Owner {
        QString fingerprint;
        QByteArray publicKey; // armored
        QString name;         // the key's user id, for the page
    };
    // 0.112.1: a device that may open the locks, each with its own key. Without an id: any device that has this key (from the locks of 0.112.0, which
    // knew one key and no devices)
    struct Allowed {
        QString device, name;
        Owner writer, recovery; // the writer's two keys that the device has: a project without keys of its own is encrypted to them
        Owner own;              // 0.113.0: the device's own key (empty: a device of an earlier version)
        const Owner &key() const { return own.fingerprint.isEmpty() ? writer : own; }       // it opens the locks with this one
        const Owner &reads() const { return writer.fingerprint.isEmpty() ? own : writer; }  // and reads projects without keys of their own with this one
    };
    struct Secrets {
        QByteArray deviceKey, passphrase;
        QString fingerprint; // of the server's OpenPGP key (no secret; here so that nobody can put another one in its place)
        ~Secrets();
        bool isEmpty() const { return passphrase.isEmpty(); }
    };
    struct Choice {
        bool devices = false, file = false;
        Place place;
        QByteArray fileSecret; // what the key file holds
        QList<Token> tokens;   // one of them is enough: the others are spare ones
        QString server;        // the id of the server that the devices know: they give the share to this one alone
        QList<Allowed> allowed; // the devices, and their keys: at least one
        QString addition;      // to the server's name, for the name under which it hosts encrypted projects ("(encrypted)")
    };

    explicit LockBox(const QString &path) : m_path(path) {}
    enum class State { Missing, Ok, Damaged };
    State load();
    State state() const { return m_state; }
    QString path() const { return m_path; }

    // new locks for these secrets; the file is written whole or not at all. False with a reason (English, for the log).
    // *shares: those of the new locks, as if all of them had just been opened.
    bool make(const Choice &choice, const Secrets &secrets, QHash<QString, QByteArray> *shares, QString *error);

    QString id() const { return m_o.value(QStringLiteral("id")).toString(); }
    QStringList kinds() const; // in a fixed order
    bool has(const char *kind) const { return m_o.value(QStringLiteral("locks")).toObject().contains(QLatin1String(kind)); }
    Place place() const;
    QList<TokenLink::Ask> tokens() const; // with what each of them is asked
    QList<Allowed> allowed() const;
    bool namesDevices() const; // false: locks of 0.112.0, which every device with the one key may open
    bool allows(const QString &device) const; // it is on the list
    QStringList writers() const; // the fingerprints of their keys, each once
    QString addition() const { return m_o.value(QStringLiteral("addition")).toString(); }
    QByteArray messageForDevices() const;   // OpenPGP, armored
    QByteArray messageForEmergency() const;
    // 0.115.0: a question to the devices that are allowed now, whether these locks may be changed: whoever gives `secret` back has the key of one of
    // them. Empty with a reason when one of the keys cannot be used.
    QByteArray messageForChange(const QString &server, const QByteArray &secret, QString *error) const;

    // the share is the right one for this lock
    bool fits(const char *kind, const QByteArray &share) const;
    // the share of the lock "file", from what the key file holds; empty when it is another key file
    QByteArray shareOfFile(const QByteArray &fileSecret) const;
    // the share of the lock "token", from what came of a token's answer; empty when it is not the right one
    QByteArray shareOfToken(const QByteArray &tokenId, const QByteArray &shared) const;
    // every lock's share: the secrets, or nothing
    std::optional<Secrets> open(const QHash<QString, QByteArray> &shares) const;
    // K itself (the Emergency Opening)
    std::optional<Secrets> openWithKey(const QByteArray &key) const;
    // the locks fit, but somebody has changed the list of the allowed devices in the file: nothing is opened
    bool isListChanged() const { return m_listChanged; }

    // the key file: a few lines of text
    static QByteArray newKeyFile();
    static QByteArray secretOfKeyFile(const QByteArray &content); // empty: this is no key file, or a damaged one

private:
    QString m_path;
    State m_state = State::Missing;
    QJsonObject m_o;
    mutable bool m_listChanged = false;
};

QByteArray randomBytes(int n);

} // namespace qbns
