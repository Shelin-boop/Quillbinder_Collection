#pragma once
// The server's encrypted projects and their locks (0.112.0). Encrypted projects are hosted by a second NasServer in the same process, with
// a device identity, an OpenPGP key and a folder of its own (<data>/encrypted). It runs only while every lock that the writer has chosen is
// open; the two keys are kept in the lock box (LockBox.h) and are in the memory of this process only while it runs. So the encrypted
// projects of a server whose locks are closed are files that nobody opens, repairs, or leads.
//
//   not set up   nothing chosen yet: encrypted projects are not taken
//   closed       a lock is missing: the devices are asked for their share, the key file and the token are looked for, once a minute
//   open         the second server runs. The key file and the token are looked for once a minute; when one of them is gone for ten minutes the
//                server hands the projects over, closes, and forgets the keys. It opens by itself when it is there again.
// The devices are needed only once after a start: their share stays in memory.
//
// Which devices (0.112.1): the writer allows them one by one on the page /locks, and every one of them opens the lock "devices" with its own key. A device
// that was not allowed is not asked. Locks of 0.112.0 know one key and no devices: they go on as they were until they are changed.
//
// Which projects (0.113.0): a project with keys of its own (core/crypto/ProjectKeys.h) says itself which devices have access, and the server is one of them.
// So every device of 0.113 that was let in at this server is let in here as well, with a tick or without; it sees the titles, and one of the project's
// devices is asked before it gets anything of the text. A project without keys of its own is for the ticked devices alone, as in 0.112.1: it is encrypted
// to the writer's key on each of them (NasServer::setReaders).
//
// Other locks (0.115.0): the page's password alone is not enough for them. While the locks are open, whoever has that password could tick a device of
// their own, and it would open the locks from then on. So one of the devices that are allowed so far has to say yes: the question goes the way of the
// others (core/collab/ServerLocks.h), encrypted to the keys of these devices, and the writer reads there what would change. The first yes counts, and one
// no ends it. Locks are made without a question only where there are none.
// When none of these devices is left, startOver() closes the server's encrypted projects and sets their folder aside, whole, with the lock box in it:
// that shows nobody anything, and new locks can be set up. Nobody is locked out by a device that is gone, and nobody gets in without one.
//
// The Emergency Opening opens without the locks: a device with one of these keys is asked, the writer allows it there.
// The locks are then not looked at until the server starts again, or new ones are set up.
#include "KeyPlace.h"
#include "LockBox.h"
#include "NasServer.h"

#include "core/collab/ServerLocks.h"
#include "core/crypto/KeyStore.h"

#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QTimer>
#include <memory>

namespace qbns {

class Locks : public QObject
{
    Q_OBJECT
public:
    static constexpr quint16 kPreferredPort = 50577;
    struct Config {
        quint16 port = kPreferredPort;
        int lookMs = 60000;       // how often the key file and the token are looked for
        int goneMs = 10 * 60000;  // gone for that long: the projects are closed
        int askMs = 10 * 60000;   // how long an Emergency Opening is asked for
        TokenLink::Config token;
    };
    explicit Locks(NasServer *server, const Config &config, QObject *parent = nullptr);
    ~Locks() override;

    enum class State {
        NotSetUp,
        Lost,     // projects are there, and the lock box is gone or damaged
        Closed,
        Open,
        Closing,
    };
    State state() const { return m_state; }
    void start();
    // closes in order; then ended()
    void shutDown();

    NasServer *vault() const { return m_vault.get(); } // null unless the state is Open or Closing
    const LockBox &box() const { return m_box; }
    QString folder() const { return m_folder; }
    bool hasProjects() const; // encrypted projects lie in the folder

    // ---- for the page
    bool byEmergency() const { return m_byEmergency; }
    bool isThere(const char *kind) const { return m_shares.contains(QLatin1String(kind)); } // the share of this lock is here
    // the key file: what the last look brought; OtherFile: it can be read, and is no key file, or that of other locks
    enum class FileState { NotLooked, There, OtherFile, NoAddress, NotAtHome, NotReached, NotLetIn, NoFile, Failed };
    FileState fileState() const { return m_fileState; }
    QDateTime fileSeen() const { return m_fileSeenAt; }
    // the tokens: those of the locks, and those that were paired since. They count when the locks are set up or changed.
    enum class TokenState { NotLooked, There, NotThere, Other }; // Other: it answers, and is not (or no more) one of these locks
    struct TokenView {
        Token token;
        TokenState state = TokenState::NotLooked;
        QDateTime seen;
        bool isLock = false; // it is one of the locks there are
        bool isNew = false;  // it was paired since
        bool off = false;    // it is a lock, and is to be none when the locks are changed
    };
    QList<TokenView> tokens() const { return m_tokens; }
    TokenState tokenState() const; // of the lock: one token is enough
    QDateTime tokenSeen() const;
    TokenLink::Pairing pairing() const { return m_tokenLink.pairing(); }
    QString pairedNow() const { return m_pairedNow; } // the name of the token that was paired last
    void pairToken(const QString &address);
    void stopPairing() { m_tokenLink.stopPairing(); }
    void takeOff(const QString &tokenName, bool off);

    // what the devices said last to the question for their share, or to the Emergency Opening: name and state ("asking", "refused", ...)
    QList<QPair<QString, QString>> deviceStates(bool emergency) const;
    bool isEmergencyAsked() const { return !m_emergency.isEmpty(); }
    void askForEmergency();
    void stopEmergency();

    // the devices that can be allowed, for the setup: each that was let in, with the public keys that it has told (asked for while the page with
    // it is open), and one line for a key of the present locks whose device has not told it yet
    struct Device {
        QString id;            // of the device; "key-<fingerprint>" for such a key
        QString name;          // empty for such a key
        LockBox::Owner writer, recovery; // empty: it has not told them
        LockBox::Owner own;    // 0.113.0: the device's own key
        bool allowed = false;  // by the locks as they are
        bool keyless = false;  // it says that it has no keys
        bool newKey = false;   // it is allowed with another key than the one it has now
        const LockBox::Owner &key() const { return own.fingerprint.isEmpty() ? writer : own; }
        bool canBeAllowed() const { return !key().fingerprint.isEmpty(); }
    };
    // the memory of this process never gets to the drive (swap): the container has the right to ask for that
    static bool isMemoryKept();
    void askForKeys();
    QList<Device> devices() const;
    // the names of one of them: its own, or, for a key without a device, those of the devices that have told this key
    QStringList namesOf(const LockBox::Allowed &a) const;
    // names of devices that the locks allow and that were removed from this server since: their keys still open the lock "devices"
    QStringList removedButAllowed() const;

    // (0.115.0: Asking: an allowed device is asked whether the locks may be changed; Refused, NoAnswer: what came of it; NobodyToAsk: none of the allowed
    // devices is paired with the server any more)
    enum class SetUpResult { None, Running, Asking, Done, NoLock, NoKeys, NoToken, TokenNotThere, FileNotRead, OtherFile, StillOpenOnly, NobodyToAsk, Refused, NoAnswer, Failed };
    // chooses the locks: the first time, or others in place of those there are (only while it is open, and with a yes), or anew when the lock box is lost
    // (the folder with the projects that nobody can open any more is set aside, never deleted). `allowed`: the ids of the devices, of
    // devices(). `token`: all of tokens(). One of them has to answer, and the key file is read, before anything is changed; the result
    // comes with changed().
    void setUp(bool token, bool devices, bool file, const LockBox::Place &place, const QStringList &allowed, const QString &addition);
    SetUpResult setUpResult() const { return m_setUp; }
    QString setUpProblem() const { return m_setUpProblem; } // Failed: a sentence for the log
    FileState setUpFile() const { return m_setUpFile; }     // FileNotRead: why
    // while the devices are asked: every allowed device that is paired with the server, and what it said: "asking", "refused", "locked", "nokey"; "old": its
    // version does not know this question; "": nothing yet
    QList<QPair<QString, QString>> changeStates() const;
    QStringList changeAdds() const { return m_change.what.added; } // the devices that would be new, for the page
    void stopChange();
    QString refusedBy() const { return m_refusedBy; } // Refused: the device
    // the encrypted projects that are here, with their locks, go into a folder beside this one (startedOver() once that is done), and the server has none
    void startOver();
    bool isStartingOver() const { return m_startOver; }
    QString setAside() const { return m_setAside; } // the folder of the last time since the start, as the data folder has it

signals:
    void changed();
    void ended();
    void logged(const QString &text);

private:
    void setState(State s);
    void keepMemory();
    QJsonObject askOf(const QString &device);
    std::optional<LockBox::Allowed> allowedAs(const QString &device) const;
    NasServer::Tick tickOf(const QString &device) const;
    bool mayCome(const QString &device) const; // to the server of the encrypted projects
    void takeDevices();
    void tellVault();
    void onAnswer(const QString &device, const QJsonObject &answer);
    void look();
    void lookForFile();
    void lookForToken();
    void onToken(int tag, const QByteArray &id, const QByteArray &shared, const QString &address);
    void onTokensAsked(int tag);
    void takeTokensOfBox();
    void readFileForSetUp();
    void setUpWith(const QByteArray &fileSecret); // the token and the key file are there: ask, or go on
    void askForChange();
    bool putAside(QString *why);
    void finishStartOver();
    void onFile(KeyPlace::Result r, const QByteArray &content);
    void tryToOpen();
    bool open(const LockBox::Secrets &secrets, QString *why);
    void close(const QString &why);
    void onVaultEnded();
    void finishSetUp(const QByteArray &fileSecret);
    void endSetUp(SetUpResult r, const QString &problem = QString());
    void askNow();
    void forget();
    static FileState stateOf(KeyPlace::Result r);

    NasServer *m_server;
    Config m_cfg;
    QString m_folder;
    LockBox m_box;
    State m_state = State::NotSetUp;
    std::unique_ptr<qb::crypto::KeyStore> m_keys;
    std::unique_ptr<NasServer> m_vault;
    LockBox::Secrets m_secrets; // while it is open
    qb::crypto::ServerKey m_serverKey;
    QHash<QString, QByteArray> m_shares;
    bool m_byEmergency = false, m_ending = false, m_memoryAsked = false, m_saidChanged = false;
    QString m_nonce;     // of this closing
    QString m_emergency; // of the question that stands
    QHash<QString, QString> m_said, m_saidEmergency; // device id -> state
    QHash<QString, int> m_emergencyTry;              // device id -> how many of the keys it did not have

    KeyPlace m_place, m_setUpPlace;
    TokenLink m_tokenLink;
    QList<TokenView> m_tokens;
    QString m_pairedNow;
    QHash<QByteArray, QByteArray> m_setUpExpects; // token id -> what its answer has to bring, while the locks are set up
    bool m_tokenAnswered = false;                 // in this round
    QTimer m_look, m_gone, m_tokenGone, m_emergencyEnd, m_again;
    FileState m_fileState = FileState::NotLooked, m_setUpFile = FileState::NotLooked;
    QDateTime m_fileSeenAt;

    QElapsedTimer m_keysWanted;
    struct Keys {
        LockBox::Owner writer, recovery; // empty: it has none
        LockBox::Owner own;              // 0.113.0: empty: a device of an earlier version
    };
    static bool sameKey(const LockBox::Allowed &a, const Keys &k);
    QHash<QString, Keys> m_keysOf; // what the devices have told, by the device's id
    QHash<QString, QString> m_otherKey; // device id -> the own key that it names and that the server has asked for again
    SetUpResult m_setUp = SetUpResult::None;
    QString m_setUpProblem;
    LockBox::Choice m_choice; // while the key file is read
    LockBox::Place m_setUpAt;
    struct Change {
        QString nonce; // of the question ("" = none stands)
        QByteArray secret, message;
        qb::collab::serverlocks::LockChange what;
        QHash<QString, QString> said; // device id -> state
    };
    Change m_change;
    QTimer m_changeEnd;
    QSet<QString> m_knowsChange, m_answered; // the devices whose version knows the question; those that answered anything since the start
    QString m_refusedBy, m_setAside;
    bool m_startOver = false;
};

} // namespace qbns
