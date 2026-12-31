#pragma once
// Live Sync and the keys of a project (0.113.0, crypto/ProjectKeys.h): how a device gets access to an encrypted project, how the writer's own
// devices take it away again, and how the host puts what they decide into the project.
//
//   - A device that may join (its role) and has no access gets nothing of the project: the host answers its JOIN with NEEDS_KEY. The device then asks
//     (T::KEYS "ask", with its key and the signature of its device identity). The host keeps the question for as long as nobody has answered it, and shows
//     it on every device that may let others in: those of the project's owner, and those that got the permission.
//   - One of them says yes. It writes the small file that gives access (projectkeys::letIn) and sends it to the host ("put"); the host looks whether
//     whoever signed it may do that (projectkeys::mayPut), and makes it a commit. The device that asked gets the file ("given"), takes it
//     when it comes from a device that it knows, and joins.
//   - "Knows" means paired: two devices that never met are paired first, over the host that both are connected to (MeetLink): both show the same six digits,
//     as when a device is paired at home. The host, which may be a server that must not decide anything, only carries the messages; a host that put a key
//     of its own in between would make the digits differ (net/Pairing.h).
//   - A device on which the six words of the recovery sheet are typed needs nobody: it makes its own access and sends it to the host.
//   - Taking access away: a new project key, the files for all who stay, and the marker, in one commit ("put" with "marker"); the host
//     encrypts the project's files once more in the background (Reseal.h).
//   - A shared project from before 0.113 is changed over (ui/ChangeOver.h): one of the devices with its key asks every other one for its card, makes keys
//     that all of them have access to, and sends them as "put" with "over". The signature of the project's old key says that this is right: the host
//     looks at it, and so does every device before it goes by the new keys. A Quillbinder server puts a copy of its folder aside first.
//
// The messages, all of the type KEYS, with "what":
//   to the host:    ask {card}   put {files, marker?, over?}   no {device}   to {device, ...}
//   from the host:  given {access, project}   refused   done {ok, why}   asks {list}   to {from, ...}
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/Link.h"
#include "core/collab/net/Pairing.h"
#include "core/crypto/ProjectKeys.h"

#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <functional>
#include <map>
#include <memory>

namespace qb {
namespace collab {

class ClientSession;
class HostSession;
class Service;

// A connection between two devices that both are connected to the host of a project and not to each other. It carries the frames of a pairing. Each one is
// signed by the device identity that sends it and counted, so the host can neither change, nor repeat, nor leave out one unnoticed.
class MeetLink : public net::Link {
    Q_OBJECT
public:
    using Post = std::function<bool(const QJsonObject &message)>;
    MeetLink(net::DeviceIdentity *self, const QByteArray &peerPublicKey, const QString &id, Post post, QObject *parent);
    State state() const override { return m_state; }
    net::PeerInfo peer() const override { return m_peer; }
    bool send(const net::Frame &frame) override;
    qint64 bytesWaiting() const override { return 0; }
    void close(const QString &code = QString()) override;
    void take(const QJsonObject &message); // one that came for this link
    QString id() const { return m_id; }

private:
    QByteArray signedText(const QByteArray &frame, qint64 n, const QByteArray &from) const;
    net::DeviceIdentity *m_self;
    net::PeerInfo m_peer;
    QString m_id;
    Post m_post;
    State m_state = State::Ready;
    qint64 m_sent = 0, m_got = 0;
};

class KeyAccess : public QObject {
    Q_OBJECT
public:
    explicit KeyAccess(Service *service);
    ~KeyAccess() override;
    using Right = crypto::projectkeys::Right;

    // ---- a device that may let others in
    struct Ask {
        QString uuid, title;
        QString device, name; // the device that wants to open the project
        crypto::ServerKey card;
        QByteArray identity;  // its public key in Live Sync, as the host knows it
        bool paired = false;  // this device knows it; else the two compare six digits first
        bool there = true;    // it is connected now
        bool removed = false; // its access was taken away before: only one of the writer's own devices gives it again
        bool mine = false;    // it is one of the writer's own devices in another project
    };
    QList<Ask> asks() const;
    bool hasOwnKeys(const QString &uuid) const; // the project is encrypted with keys of its own
    Right rightHere(const QString &uuid) const; // this device's own right to it: it can give no more
    bool isMine(const QString &device) const;   // one of the writer's own devices, in any project that this device knows
    // Yes. A device that is not known yet: the digits are compared first (codeReady, answerCode), and the yes counts after that. False with a sentence when it
    // cannot be done now; else decided() comes.
    bool letIn(const QString &uuid, const QString &device, Right right, QString *why = nullptr);
    void refuse(const QString &uuid, const QString &device);
    // The writer has just let this device into the project (the question of a paired device that wants to join): its question is answered by itself
    void expect(const QString &uuid, const QString &device, Right right);

    // ---- a device that waits
    struct Wait {
        enum State { Asking, Refused, Stranger, Problem };
        QString uuid, title;
        State state = Asking;
        QString text;   // (Stranger: the name of the device that let this one in; Problem: a sentence)
        QString sheet;  // the number of the sheet with the six words
        bool removed = false; // the access was taken away before
    };
    QList<Wait> waits() const;
    bool waitsFor(const QString &uuid) const { return m_waits.contains(uuid); }
    void askAgain(const QString &uuid);
    // the six words of the project's recovery sheet, typed here: this device is one of the writer's own from now on
    bool typeWords(const QString &uuid, const QString &words, QString *why = nullptr);

    // ---- the six digits (both devices)
    struct Code {
        QString uuid, device, name, code;
        bool asked = false; // this device lets the other one in (else it is the one that waits)
    };
    QList<Code> codes() const;
    void answerCode(const QString &uuid, const QString &device, bool match);
    // this device hosts the project, and two devices compare digits by way of it (or one with this device): the hosting stays where it is so long
    bool talksThrough(const QString &uuid) const;

    // ---- changes to a shared project's keys, by one of the writer's own devices. `why` empty when it is on its way: changed() says how it went.
    bool takeAway(const QString &uuid, const QStringList &fingerprints, QString *why = nullptr);
    void takeAwayFrom(const QString &uuid, const QString &device); // (a device whose role ends on this host; nothing when it has no access)
    bool setRight(const QString &uuid, const QString &fingerprint, Right right, QString *why = nullptr);
    // this device hosts the project, and a Quillbinder server (its second name, Service::serverKeyOf) gets access, so that it can host it
    bool letServerIn(const QString &uuid, const crypto::ServerKey &key, QString *why = nullptr);
    // files and marker that were made with crypto::projectkeys (new recovery words)
    bool put(const QString &uuid, const crypto::projectkeys::Files &files, const crypto::Recipients *marker, QString *why = nullptr);

    // ---- a shared project from before 0.113 is changed over
    struct Member {
        QString device, name;
        bool there = false;     // it is connected
        bool answers = false;   // ... with 0.113 or later: this is what it said just now
        bool unsent = false;    // it has text that is not with the host yet
        bool server = false;    // a Quillbinder server: it keeps a copy of the old version as well
        bool reader = false;
        bool host = false;
        crypto::ServerKey card; // the key that it gets access with
    };
    // The project's other devices, as they are now. Each call asks all of them again; what they say changes the next answer (membersChanged).
    QList<Member> members(const QString &uuid);
    // The server puts a copy of its folder aside, with everything that is in it now: oldVersionKept() says how it went
    bool keepOldVersion(const QString &uuid, const QString &server, QString *why = nullptr);
    // (for a server) how it does that: `done` with an empty reason when the copy is there
    using Keeper = std::function<void(const QString &uuid, const std::function<void(const QString &why)> &done)>;
    void setKeeper(const Keeper &keeper) { m_keeper = keeper; }
    bool isSent(const QString &uuid) const; // everything of this device is with the host
    // The keys of createFrom() take the place of the old one, for every device of the project at once. changed() says how it went.
    bool changeOver(const QString &uuid, const crypto::projectkeys::Created &keys, QString *why = nullptr);
    // whether a change can be made from here now (this device hosts the project, or is connected to the host)
    bool canChange(const QString &uuid, QString *why = nullptr) const;

    // ---- for the service
    void start(); // this device's identity is known: its key says so from now on
    void stop();
    // the keys that this device can open in this project's folder, and its card (empty: none): goes with JOIN
    QJsonObject keysHere(const QString &uuid) const;
    void takeKeys(const QString &uuid, const QJsonObject &keys); // what came with JOINED
    void wireHost(HostSession *host, const QString &uuid);
    void wireClient(ClientSession *client, const QString &uuid);
    bool onHostMessage(const QString &uuid, const QString &device, net::Link *link, const QJsonObject &m);
    bool onClientMessage(const QString &uuid, const QJsonObject &m);
    void peerJoined(const QString &uuid, const QString &device); // (the host) it may be one that answers questions
    void clientState(const QString &uuid);                       // (a client) connected, or not any more
    void ready(const QString &uuid);                             // this device hosts the project, or its files with the keys have changed
    void forget(const QString &uuid);

signals:
    void asked(const QString &uuid, const QString &device);  // a new question for this device's writer
    void asksChanged();
    void waitChanged(const QString &uuid);
    void codeReady(const QString &uuid, const QString &device);
    void codeEnded(const QString &uuid, const QString &device, bool same, const QString &reason);
    // the answer to a question is in the project (ok), or not (why)
    void decided(const QString &uuid, const QString &device, bool ok, const QString &why);
    void changed(const QString &uuid, bool ok, const QString &why);
    void membersChanged(const QString &uuid);
    void oldVersionKept(const QString &uuid, const QString &server, bool ok, const QString &why);

private:
    struct Question { // on the host
        crypto::ServerKey card;
        QByteArray identity;
        QString name;
        QPointer<net::Link> link;
        bool refused = false, removed = false;
        bool server = false; // a Quillbinder server: it gets access when the project is put on it, and nobody is asked
        qint64 at = 0;
    };
    struct Talk { // the six digits with one other device
        std::unique_ptr<net::PairingWindow> window;
        MeetLink *link = nullptr;
        net::PairingSession *session = nullptr;
        bool asked = false; // this device lets the other one in
        Right right = Right::None;
        QString name, code;
    };
    struct Sent { // a "put" that the host has not answered yet
        QString uuid, device;
    };
    using Key = QPair<QString, QString>; // project, device

    QString deviceName() const;
    QString folderOf(const QString &uuid) const;
    bool isPaired(const QString &device, const QByteArray &identity, QByteArray *key = nullptr) const;
    bool isOwnElsewhere(const QString &fingerprint) const;
    QJsonObject check(const QString &uuid, const QString &device, const QJsonObject &join);
    QJsonObject gift(const QString &uuid, const QString &device) const;
    void takeMarker(const QString &uuid, const QByteArray &marker); // 0.115.0
    void tellAsks(const QString &uuid, const QString &onlyTo = QString());
    QJsonArray asksJson(const QString &uuid, bool own) const;
    void setAsks(const QString &uuid, const QJsonArray &list);
    // over: the id of the first keys of its own that a project gets ("": it has some)
    bool hostPut(const QString &uuid, const crypto::projectkeys::Files &files, const crypto::Recipients *marker, const QString &sender, QString *why, const QString &over = QString());
    void onOver(const QString &uuid, const QString &from, const QJsonObject &body);
    bool giveNow(const QString &uuid, const crypto::ServerKey &card, Right right, QString *why);
    void hostRefuse(const QString &uuid, const QString &device);
    void sendTo(const QString &uuid, const QString &device, const QJsonObject &body);
    void passOn(const QString &uuid, const QString &from, const QString &to, const QJsonObject &body);
    bool send(const QString &uuid, const crypto::projectkeys::Files &files, const crypto::Recipients *marker, const QString &device, QString *why);
    bool sendToHost(const QString &uuid, const QJsonObject &body, const QString &id = QString());
    void onTalk(const QString &uuid, const QString &from, const QJsonObject &m);
    Talk *startTalk(const QString &uuid, const QString &device, const QByteArray &identity, const QString &id, bool asked, const QString &name);
    void endTalk(const Key &key);
    void need(const QString &uuid, const QJsonObject &keys);
    void needNow(const QString &uuid);
    void ask(const QString &uuid, bool again);
    bool take(const QString &uuid, const QJsonObject &keys, QString *stranger, QString *why);

    Service *s;
    QHash<QString, QHash<QString, Question>> m_questions; // (the host) project -> device
    QHash<QString, QHash<QString, Right>> m_expected;
    QHash<QString, QHash<QString, crypto::ServerKey>> m_cards; // ... the keys of the devices that joined, as they have proven them
    QHash<QString, QList<Ask>> m_asks;                    // what this device's writer is asked
    QHash<QString, Wait> m_waits;
    QHash<QString, QJsonObject> m_needs;                  // what the host said with NEEDS_KEY
    std::map<Key, Talk> m_talks;
    QHash<QString, int> m_tries;                          // an access that was taken and did not help
    QHash<QString, qint64> m_talked;                      // on the host: when something of the six digits went through it last
    QHash<QString, Sent> m_sent;                          // by message id
    struct Said { // what another device said of itself, for the change-over
        QJsonObject body;
        qint64 at = 0;
    };
    QHash<QString, QHash<QString, Said>> m_said;
    Keeper m_keeper;
    bool m_busy = false;
};

} // namespace collab
} // namespace qb
