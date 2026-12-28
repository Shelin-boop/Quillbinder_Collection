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
// The Emergency Opening opens without the locks: a device with the writer's key (or the recovery key) is asked, the writer allows it there.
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

    // the writer's keys that the devices have told, for the setup: asked for while the page with it is open
    struct Keys {
        QString device; // its name
        LockBox::Owner writer, recovery;
    };
    // the memory of this process never gets to the drive (swap): the container has the right to ask for that
    static bool isMemoryKept();
    void askForKeys();
    QList<Keys> keysThere() const; // every pair of keys once

    enum class SetUpResult { None, Running, Done, NoLock, NoKeys, NoToken, TokenNotThere, FileNotRead, OtherFile, StillOpenOnly, Failed };
    // chooses the locks: the first time, or others in place of those there are (only while it is open), or anew when the lock box is lost
    // (the folder with the projects that nobody can open any more is set aside, never deleted). `writer`: the fingerprint of the
    // writer's key, one of keysThere(). `token`: all of tokens(). One of them has to answer, and the key file is read, before anything is
    // changed; the result comes with changed().
    void setUp(bool token, bool devices, bool file, const LockBox::Place &place, const QString &writer, const QString &addition);
    SetUpResult setUpResult() const { return m_setUp; }
    QString setUpProblem() const { return m_setUpProblem; } // Failed: a sentence for the log
    FileState setUpFile() const { return m_setUpFile; }     // FileNotRead: why

signals:
    void changed();
    void ended();
    void logged(const QString &text);

private:
    void setState(State s);
    void keepMemory();
    QJsonObject askOf(const QString &device);
    void onAnswer(const QString &device, const QJsonObject &answer);
    void look();
    void lookForFile();
    void lookForToken();
    void onToken(int tag, const QByteArray &id, const QByteArray &shared, const QString &address);
    void onTokensAsked(int tag);
    void takeTokensOfBox();
    void readFileForSetUp();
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
    bool m_byEmergency = false, m_ending = false, m_memoryAsked = false;
    QString m_nonce;     // of this closing
    QString m_emergency; // of the question that stands
    QHash<QString, QString> m_said, m_saidEmergency; // device id -> state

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
    QHash<QString, Keys> m_keysOf; // by the device's id
    SetUpResult m_setUp = SetUpResult::None;
    QString m_setUpProblem;
    LockBox::Choice m_choice; // while the key file is read
    LockBox::Place m_setUpAt;
};

} // namespace qbns
