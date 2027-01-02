#pragma once
// Live Sync's service (0.99.0), section 4.1 of the design. One service runs per device: it holds the device's identity, the
// listener, discovery, pairing, the sessions of every shared project (a HostSession and a loopback ClientSession for a project
// this device hosts, a ClientSession with a replica for one it joined) and the registry. The windows of the programs never
// write the shared files: they hand their changes to the service through a local link (collab/ServiceProtocol.h) and show
// what the service tells them (collab/ServiceClient.h).
//
// On a desktop the service is the program itself started as `quillbinder --live-sync-service` (no window; a small status
// window while it keeps hosting after the last window closed), reached through a local socket named after the data folder. On
// Android and in the tests the same class runs inside the window's process: a window then attaches through a MemLink.
//
// Nothing is started, listened on or written until a project is shared or joined: with no registry entry the service is never
// started by a window, and the program behaves as it did before.
#include "core/collab/Authority.h"
#include "core/collab/ChangeUnits.h"
#include "core/collab/ClientSession.h"
#include "core/collab/Meeting.h"
#include "core/collab/Questions.h"
#include "core/collab/Clock.h"
#include "core/collab/Drafts.h"
#include "core/collab/HostSession.h"
#include "core/collab/JoinCode.h"
#include "core/collab/LocalLink.h"
#include "core/collab/Membership.h"
#include "core/collab/ProjectHostBackend.h"
#include "core/collab/Registry.h"
#include "core/collab/ServerLocks.h"
#include "core/collab/StatusModel.h"
#include "core/collab/WanNode.h"
#include "core/collab/net/Discovery.h"
#include "core/collab/net/MemLink.h"
#include "core/collab/net/Pairing.h"
#include "core/collab/net/TlsLink.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/Vault.h"

#include <QDateTime>
#include <QHash>
#include <QHostAddress>
#include <QObject>
#include <QPointer>
#include <QTimer>
#include <functional>
#include <memory>

namespace qb {
namespace collab {

class KeyAccess;
class ServiceStatus;

class Service : public QObject {
    Q_OBJECT
public:
    // the sentence shown when a device of another version of Live Sync (0.99.x) is met
    static QString wireVersionText();
    struct Config {
        QString dir;                 // Live Sync's folder (the registry, peers, device.json, replicas); default: DeviceIdentity::standardDir()
        net::DeviceIdentity *identity = nullptr; // not owned; default: this device's own (loaded at start)
        QString deviceName;          // "" = the identity's
        Clock *clock = nullptr;      // not owned; default: a SystemClock of the service
        bool listen = true;          // the TLS listener
        QHostAddress address = QHostAddress::AnyIPv4;
        quint16 port = net::TlsServer::kPreferredPort; // 0 = any free port
        bool discovery = true;       // mDNS
        mdns::UdpOptions discoveryUdp; // (a suite: another port, the loopback interface alone)
        bool localSocket = true;     // the socket of the windows
        QString localName;           // "" = LocalLink::serverName(dir)
        bool quitWhenIdle = false;   // the service process: ends after the last window unless it keeps hosting
        int idleMs = 10000;          // ... after this many milliseconds
        int aloneMs = 3000;          // 0.111.0: a device that has not reached the host for this long works by itself (-1: it waits)
        QString replicasDir;         // default <dir>/replicas
        // where and how many backups of a hosted project are kept: the writer's settings of the program, read when a backup is made
        // ("" = the default backup folder, 5)
        std::function<QString()> backupDir;
        std::function<int()> backupKeep;
        // 0.111.0: a hosted project is backed up by itself after this many milliseconds when something was committed (HostBackup.h);
        // no function: every hour; 0: never
        std::function<qint64()> backupIntervalMs;
        int replayMost = 0;          // (a suite) a device that missed more changes than this compares the files (0: HostSession.h, kReplayMost)
        bool wanOnly = false;        // (a suite) only the internet addresses (iroh) are dialed
        bool server = false;         // 0.111.0: this device is a Quillbinder server (nas-server/): the paired devices are told
        bool keys = true;            // 0.113.0: this service speaks for the device's key (a Quillbinder server has two services, and one of them has none)
        // 0.113.0, a server: whether a device that has no part in the project is told of it (projectsToOffer); not set: every device
        std::function<bool(const QString &device, const QString &uuid)> mayOffer;
    };
    explicit Service(const Config &config, QObject *parent = nullptr);
    ~Service() override;

    bool start(QString *error = nullptr);
    void stop();
    bool isRunning() const { return m_running; }

    // ---- this device
    net::DeviceIdentity *identity() const { return m_id; }
    net::PeerStore *peers() const { return m_peers.get(); }
    Registry *registry() const { return m_registry.get(); }
    Clock *clock() const { return m_clock; }
    quint16 port() const { return m_server ? m_server->port() : 0; }
    QString localName() const { return m_localName; }
    QString dir() const { return m_cfg.dir; }
    // the writer's choice "Keep hosting when the last window is closed"
    void setKeepHosting(bool on);
    bool keepHosting() const { return m_keepHosting; }

    // ---- pairing (the host opens its window, the other device pairs with it; both writers compare the code)
    bool openPairing(QString *why = nullptr);
    void closePairing();
    bool pairingOpen() { return m_pairWindow.isOpen(); }
    // the guest side: connects to a device whose window is open
    void pairWith(const QString &host, quint16 port);
    void confirmPairing(bool match);
    QString pairingCode() const { return m_pairCode; }

    // ---- hosting
    // makes the project in `folder` shared by this device; returns its uuid (empty with *error)
    QString shareProject(const QString &folder, QString *error = nullptr);
    // 0.114.0: what a sharing that this device knows nothing of left in the project's folder. shareProject() refuses such a folder: a device that
    // reaches it as well (in a cloud or on a network drive) may be the host. After Live Sync was set up anew it is this device itself, with the
    // identity it had before.
    struct EarlierSharing {
        bool there = false;      // the folder names a host that is not this device
        bool locked = false;     // ... or cannot be read: the project's key is not unlocked here
        bool paired = false;     // that host is paired with this device: it is another device, and there
        bool sameName = false;   // that host had this device's name
        QString hostId, hostName; // hostName "": not known
        QDateTime last;          // when the sharing wrote into the folder the last time
    };
    EarlierSharing earlierSharing(const QString &folder) const;
    // 0.114.0: what another program did in the folder of the project, in words for the writer; "" = nothing, or it was asked for already
    QString takeFolderNote(const QString &uuid);
    // The writer says that nobody shares it any more: the folder "livesync" is moved to livesync-local/earlier/<date and time> (nothing is deleted,
    // no other file is touched), and the project can be shared anew. False with *error: nothing was moved. Not for a paired host.
    bool putEarlierSharingAside(const QString &folder, QString *error = nullptr);
    // why such a folder cannot be shared, as a sentence
    static QString sharedElsewhereText(const EarlierSharing &s);
    // ends sharing of the project (the host) or leaves it (a client; the replica stays as an independent folder)
    bool stopSharing(const QString &uuid, QString *error = nullptr);
    // 0.115.0: the copies of other devices' projects that this device has joined and that cannot be opened here. A copy could be left only in the window
    // that had it open; so one that does not open stayed joined for good, and its project was offered to this device no more. stopSharing leaves it.
    struct JoinedTrouble {
        // its folder is not there; its files are encrypted and no key here opens them; they cannot be read; or nobody has let this device in yet (0.113.0)
        enum Why { Gone, NoKey, Damaged, Waiting };
        QString uuid, title, folder, hostName;
        Why why = Damaged;
    };
    QList<JoinedTrouble> joinedTrouble() const;
    // the program could not open the copy, or it could (`cannot` false): what is known only by opening it
    void noteCannotOpen(const QString &uuid, bool cannot = true);
    // who may do what in a hosted project; Role::None removes the access. It takes effect at once: the signed list of devices is
    // published without a device that has no access, the joined connections get their new role, and one without access loses its
    // locks, its connections and its direct links.
    void setAccess(const QString &uuid, const QString &deviceId, Role role);
    // Remove (File > Options > Live Sync): the pairing goes and the device loses its access to every project of this device at once
    // (as setAccess(None) for each); it may pair again later.
    void removeDevice(const QString &deviceId);
    // the host's whole people list is read from the registry
    bool isHosting(const QString &uuid) const;
    HostSession *hostSession(const QString &uuid) const;
    ClientSession *clientSession(const QString &uuid) const; // also the loopback session of a hosted project
    bool worksAlone(const QString &uuid) const; // the host is away, and this device goes on by itself: clientSession() is the loopback session then, and Ready

    // ---- joining
    // joins `uuid` hosted by the paired device `hostDeviceId`; the replica is made under the replicas folder. The address is where
    // to connect first (discovery fills in later). Returns the replica's folder (empty with *error).
    // 1.0 (card N4): `server` set: the project's own sync server (a join code's server that is not the program's)
    QString joinProject(const QString &hostDeviceId, const QString &uuid, const QString &title, const QString &address, quint16 port,
                        QString *error = nullptr, const WanServer &server = WanServer());

    // ---- for the screens (ui/LiveSyncServiceControl)
    struct DiscoveredPeer {
        QString key;       // the instance id
        QString name;      // the paired device's name; "" for an unpaired one (names show only while a pairing window is open)
        QString address;
        quint16 port = 0;
        bool pairingOpen = false;
        bool paired = false;
    };
    QList<DiscoveredPeer> discovered() const;
    // a project a paired device shares with this one (asked with PROJECT_LIST; fetchRemoteProjects() fills the list)
    struct RemoteProject {
        QString uuid, title, hostDeviceId, hostName;
        QString address;
        quint16 port = 0;
        bool encrypted = false; // 0.111.0: its files are encrypted (a host of before 0.111.0 does not say so)
        QStringList sealedFor;  // 0.112.0: ... to the keys of these servers as well, every file of it (device ids)
        bool ownKeys = false;   // 0.113.0: ... with keys of its own (crypto/ProjectKeys.h)
    };
    // ---- encrypted projects on a server (0.112.0, ServerKeys.h)
    // A project that this device hosts: its files are encrypted to this server's key as well from now on, those that are there one after the
    // other while everybody goes on writing; `sealing` says how far that is. False with a sentence when it cannot be done now.
    bool setServerKey(const QString &uuid, const crypto::ServerKey &key, QString *why = nullptr);
    // ... or not any more (setAccess(None) and removeDevice do it by themselves)
    bool removeServerKey(const QString &uuid, const QString &device, QString *why = nullptr);
    // 0.112.1, on a server: the keys of the writer's devices that may read this project beside its own two. They take the place of those that this
    // server entered before. False while it cannot be done (this server does not host it just now); true also when they are there already.
    // `added`: the fingerprints of those that could not read it until now.
    struct Reader {
        QString name, fingerprint;
        QByteArray publicKey;
        QString device; // the one that has this key; empty: not known
    };
    bool setReaders(const QString &uuid, const QList<Reader> &readers, QStringList *added = nullptr, QString *why = nullptr);
    // the copy on this server has the keys of these readers and no other ones (also while another device hosts the project)
    bool hasReaders(const QString &uuid, const QList<Reader> &readers) const;
    // A device that is connected ends its copy of a project that this device hosts, and keeps it as a project of its own. It may join anew.
    void letGo(const QString &uuid, const QString &device);
    struct Sealing {
        bool encrypted = false;
        QStringList servers;   // the device ids of the servers in the marker whose key this device trusts
        bool running = false;
        bool complete = false; // every file is encrypted to the keys that the marker names
        int done = 0, total = 0;
        QString problem;       // why it did not get to the end the last time (it is tried again)
    };
    Sealing sealing(const QString &uuid) const;

    // ---- 0.112.0: the locks of a server's encrypted projects (ServerLocks.h has the words that go to and fro; ServiceVault.cpp)
    // the server: what goes beside its question for projects to this device; an empty object: nothing
    void setVaultAsk(std::function<QJsonObject(const QString &deviceId)> ask) { m_vaultAsk = std::move(ask); }
    // a device: the writer's answer to vaultAsked(). A no to "open" counts until the program ends, one to "emergency" or "change" for this one question.
    void answerVault(const QString &server, const QString &kind, bool allow);
    // the questions that stand (a window that opens later shows them, too)
    struct VaultQuestion {
        QString server, name, kind, needsKey;
        serverlocks::LockChange change; // 0.115.0: of the kind "change"
    };
    QList<VaultQuestion> vaultQuestions() const;
    struct VaultInfo {
        QString peer;      // the device id of the server's other name, under which it hosts encrypted projects ("" = this device knows none)
        bool heard = false; // the server said something about its locks since this program started
        bool open = false;  // ... and they were open the last time
        bool ticked = true; // 0.113.0: ... and this device is one of those that may open them: only such a one has a part in encrypted projects without keys of their own
    };
    VaultInfo vaultOf(const QString &server) const;
    // that name's OpenPGP key, for setServerKey(); empty when the device is no such name
    crypto::ServerKey serverKeyOf(const QString &peer) const;

    // 0.113.0: who has access to the projects that have keys of their own, and what changes it (KeyAccess.h)
    KeyAccess *keyAccess() const { return m_keys.get(); }

    void fetchRemoteProjects();
    QList<RemoteProject> remoteProjects() const { return m_remote; }

    // ---- a paired device asks to join (0.103.0, item 214; the messages JOIN_ASK ... of proto/Messages.h)
    // the paired devices that answered fetchRemoteProjects() lately: their names only (a device learns no title of a project before the
    // host's writer gave it access)
    struct RemoteHost {
        QString deviceId, name, address;
        quint16 port = 0;
    };
    QList<RemoteHost> remoteHosts() const { return m_remoteHosts; }
    static constexpr qint64 kAskMs = 5 * 60 * 1000; // how long a question waits for the host's writer
    // asks the paired device to let this one join one of the projects it shares (its writer picks it); one question at a time; the result
    // comes as joinAskFinished. False with *why when it cannot be asked.
    bool askToJoin(const QString &deviceId, QString *why = nullptr);
    void cancelAskToJoin();
    bool askingToJoin() const { return m_ask != nullptr; }
    // the host: the device that asks (accessAsked) gets into `uuid` with this role, or not (Role::None)
    // 0.113.0 `right`: what it may do with the keys of a project that has its own (None: that is asked when it comes, KeyAccess::asked)
    void answerAccessAsk(const QString &deviceId, const QString &uuid, Role role, crypto::projectkeys::Right right = crypto::projectkeys::Right::None);
    // the projects this device hosts that the device has no access to (uuid, title): what the host's writer chooses from; with `uuid`
    // only that one
    QList<QPair<QString, QString>> projectsToOffer(const QString &deviceId) const;
    // 0.103.0 (item 213): the device that is paired next gets into this project with this role, in the same step ("" = no more)
    void setPairingAccess(const QString &uuid, Role role);
    QString fingerprint() const;           // the short form of this device's pin
    // the name shown to the others; sessions that exist already learn it (a signed presence message to every device of every
    // shared project, the host's lock table and lists change at once)
    void setDeviceName(const QString &name);
    // the order of priority of the devices that may host (the first one hosts when it can); published by the host
    bool setPriority(const QString &uuid, const QStringList &deviceIdsInOrder, QString *why = nullptr);
    void answerEditRequest(const QString &uuid, const QString &resource, bool handOver);
    // recovery drafts of a project (the outbox's kept changes and the authority's drafts), for the drafts dialog
    // (0.111.0: one entry for each document, mind map, object ... that was kept)
    struct DraftEntry {
        enum What { Other, Text, MindMap, Object, Snapshots } what = Other;
        QString id, uuid, docId, docTitle, reason;
        qint64 whenMs = 0;
    };
    QList<DraftEntry> drafts(const QString &uuid) const;
    // what a draft holds (the interface compares a text, keeps it as a copy, or takes over what the draft has)
    struct DraftContent {
        bool ok = false;
        DraftEntry::What what = DraftEntry::Other;
        QString uuid, docId, docTitle, reason, why; // `why`: the reason when not ok
        QString title;                              // the document's own title (docTitle says what the draft is, too)
        QByteArray text;                            // the document's text file as it was (Markdown, or RTF when `rtf`)
        bool rtf = false;
        QJsonArray ops;                             // what was changed in the project file (proto::toJson(Op))
        QList<QPair<QString, QByteArray>> files;    // every file, the text too, by its place in the project
        qint64 whenMs = 0;
    };
    DraftContent draftContent(const QString &id) const;
    // only on the writer's decision (the interface asks first); an unknown id is false
    bool deleteDraft(const QString &id);

    // ---- questions to the writer (0.111.0, Questions.h): two devices changed the same thing apart from each other
    QList<Conflict> questions(const QString &uuid) const;
    // the answer goes into the project like any other change, connected or not; false with a sentence when it cannot be given now
    // *later: only a change that is still on its way stands before it
    bool answerQuestion(const QString &uuid, const QString &id, Keep keep, const AnswerTexts &texts, QString *why = nullptr, bool *later = nullptr);

    // ---- who hosts (package 6 through the service)
    // where a paired device can be reached when discovery does not know it (a new host after a handover or a failover)
    void setPeerAddress(const QString &deviceId, const QString &host, quint16 port);
    Authority *authority(const QString &uuid) const;
    // the devices this one has a direct link to for the project (besides the main link to the host); and where the signed presence
    // messages said a device can be reached
    QStringList directLinks(const QString &uuid) const;
    // 0.111.0: the device said lately (beside its presence messages) that its copy of the project is complete, so that it could host it
    bool copyComplete(const QString &uuid, const QString &deviceId) const;
    void takeNoMore() { m_takesNoMore = true; } // 0.116.0: this server is about to end and hands its projects over: it is given none back
    bool isServer(const QString &deviceId) const; // 0.116.0: a Quillbinder server that this device is paired with, or this one itself
    // an address a device was reached at, or named in its signed presence messages: the newest first, four at most
    void learnAddress(const QString &device, const QString &address, quint16 port);
    QList<QPair<QString, quint16>> addressesOf(const QString &deviceId) const { return m_addrs.value(deviceId); }
    // "Transfer Hosting...": false with a reason when it cannot start
    bool transferHosting(const QString &uuid, const QString &targetDeviceId, QString *why = nullptr);

    // ---- windows
    // a window's link is Ready (a LocalLink from the socket, or one end of a MemLink pair in the same process)
    void attachWindow(net::Link *link);
    int windowCount() const { return m_windows.size(); }

    // ---- Live Sync over the internet (1.0, card N3; see collab/WanNode.h)
    struct WanConfig {
        bool on = false;
        QByteArray key;    // the device's internet key (32 bytes, from the key store)
        WanServer server;  // the program's sync server, with its secret
        // the secret of a project's own server (the key store), by its host
        std::function<QString(const QString &host)> secretFor;
        int testFlags = 0; // QBWAN_TEST_* (the suites)
    };
    // switches Live Sync over the internet on or off (it starts with the service when on); false with the reason when it
    // cannot start (it stays off then: the library is missing, the key is not there ...)
    bool setWan(const WanConfig &config, QString *error = nullptr);
    bool wanOn() const { return m_wan != nullptr; }
    struct WanState {
        bool on = false;
        QString id;               // this device's endpoint id
        QString server;           // the program's server ("" = none set)
        int relay = 0;            // QBWAN_OK when online at it, else a QBWAN_RELAY_* code
        QString relayText;        // the library's text (English, for a detail line)
        QString addresses;        // this device's direct addresses as iroh knows them
        bool publicV4 = false, publicV6 = false;
        QString noDirect;         // the device of the last connection that found no direct path ("" = none)
        qint64 noDirectAt = 0;    // when (the service's clock)
        QString error;            // why it could not start
    };
    WanState wanState() const;
    // a project's own sync server (`host` "" = the program's); its secret comes from WanConfig::secretFor
    bool setProjectServer(const QString &uuid, const QString &host, const QString &pin, QString *error = nullptr);
    // the server a project uses: its own or the program's
    WanServer serverFor(const QString &uuid) const;
    // the endpoint id a device's signed presence messages named ("" = none known)
    QString wanIdOf(const QString &deviceId) const { return m_wanIds.value(deviceId); }
    // where a joined project's link to its host runs now ("iroh:<id>" over the internet, an IP address in the local
    // network; "" when it is not connected)
    QString hostLinkAddress(const QString &uuid) const;
    // (1.0, card N4) the host: a joined device's link runs over the internet
    bool peerOverWan(const QString &uuid, const QString &deviceId) const;
    // (1.0, card N4) the network state for the status icons: {on, wan, online (at the project's server, or the program's), server,
    // and for a shared project: uuid, host, client, connected, overWan, peers (the host: devices connected), transfer}
    QJsonObject netJson(const QString &uuid) const;
    QJsonObject netMessage(const QString &uuid) const; // the same as the local message W_NET for a window
    // (a suite) only the internet addresses are dialed from now on, as Config::wanOnly
    void setWanOnlyForTest(bool on) { m_cfg.wanOnly = on; }

    // ---- a new device joins over the internet with a join code (1.0, card N4; JoinCode.h)
    static constexpr qint64 kInviteMs = kJoinCodeMs;     // an invitation's code is good this long, and for one device
    static constexpr int kMaxInvites = 5;               // open at a time
    // the host: an invitation for a project this device hosts (WAN on, a server for the project set): the code with a new
    // one-time secret; an invalid code with *why when it cannot be made
    JoinCode invite(const QString &uuid, QString *why = nullptr);
    // the invitation's window was closed: its code is good no more
    void endInvite(const QByteArray &secret);
    // the code is neither used nor expired
    bool inviteOpen(const QByteArray &secret) const;
    // the host's writer lets the device that asked (joinAsked) in with this role, or not
    void answerJoin(bool allow, Role role = Role::Editor);
    // the other device: pairs with the host the code names, over the internet, then joins the project (WAN must be on; the
    // code's server is the program's or becomes the project's own); the result comes as codeJoinFinished
    bool joinWithCode(const JoinCode &code, QString *why = nullptr);
    void cancelCodeJoin();
    bool codeJoinRunning() const { return m_codeJoin != nullptr; }

    // ---- status
    StatusModel *statusModel() const;
    StatusActions *statusActions() const;
    // the state of a project as the windows and the status model need it
    QJsonObject stateJson(const QString &uuid) const;
    bool windowsBehind(const QString &uuid) const; // (for the tests) a window has not taken in the newest changes yet
    int hostedCount() const;
    QStringList projectUuids() const { return m_projects.keys(); }

signals:
    void pairingCodeReady(const QString &code, const QString &peerName, bool hostSide);
    void pairingFinished(bool paired, const QString &reason);
    void projectsChanged();
    void projectChanged(const QString &uuid);
    void devicesChanged();
    void locksChanged(const QString &uuid);
    // nothing to do any more (no window for 10 s, not keeping the hosting): the service process ends
    void idle();
    void quitRequested();
    // a message line for the writer ("an unknown device tried ...", a hosting that could not start)
    void notice(const QString &text);
    void discoveredChanged();
    void remoteProjectsChanged();
    void sealingChanged(const QString &uuid); // 0.112.0
    // 0.112.0, a server: what a device answered to its question about the locks
    void vaultAnswered(const QString &deviceId, const QJsonObject &answer);
    // ... a device: the server asks for something that the writer has to allow ("open": from outside of the home network; "emergency"; "change", see VaultQuestion), or
    // that needs the passphrase of the writer's key (`needsKey`: the fingerprint). Answered with answerVault().
    void vaultAsked(const QString &server, const QString &serverName, const QString &kind, const QString &needsKey);
    void vaultAskEnded(const QString &server, const QString &kind);
    // 0.111.0: a paired device just asked which projects of this device it may join: it is there, and its address is known
    // (addressesOf). A Quillbinder server takes it as the call to look for projects that were given to it.
    void projectListAsked(const QString &deviceId);
    void editAsked(const QString &uuid, const QString &resource, const QString &askerName);
    void editAskEnded(const QString &uuid, const QString &resource);
    void unknownHostRefused(const QString &projectTitle);
    void folderTouched(const QString &uuid); // 0.114.0: takeFolderNote() has something
    // Live Sync over the internet: switched on or off, online at a server or not
    void wanChanged();
    // a connection to a device of a shared project found no direct path: no sync with it, and the writer gets the help window
    // (at most once a minute for the same device)
    void wanNoDirectPath(const QString &deviceName);
    // 1.0 (card N4) the host: a device with a join code asks to join `uuid`: the writer answers with answerJoin()
    void joinAsked(const QString &uuid, const QString &deviceName, const QString &projectTitle);
    // the host: that question is over (joined: the device paired and has its access)
    void joinAskEnded(const QString &uuid, const QString &deviceName, bool joined);
    // the other device: how far the join with a code is: CONNECTING, ASKING (the host's writer is asked), COPYING
    void codeJoinStep(const QString &step);
    // the other device: done (the project's folder; the copy follows as for any join) or not (a code: JOIN_EXPIRED,
    // JOIN_REFUSED, JOIN_PROOF, NO_DIRECT_PATH, CONNECT_FAILED, NO_ACCESS, LINK, PROTOCOL_VERSION ..., or a sentence)
    void codeJoinFinished(bool ok, const QString &uuid, const QString &folderOrReason);
    // 0.103.0 (item 214) the host: a paired device asks to join a project (`uuid` set: this one); the writer answers with answerAccessAsk()
    void accessAsked(const QString &deviceId, const QString &deviceName, const QString &uuid);
    // the host: that question is over
    void accessAskEnded(const QString &deviceId, bool joined);
    // the other device: done (the project's folder; the copy follows as for any join) or not (a code: REFUSED, TIMEOUT, NOTHING, BUSY,
    // OLD_VERSION, CANCELED, LINK ..., or a sentence)
    void joinAskFinished(bool ok, const QString &deviceId, const QString &uuid, const QString &folderOrReason);

private:
    friend class ServiceStatus;
    friend class ServiceHosting;
    friend class KeyAccess;
    struct Proj;
    struct Window;
    struct PendingSubmit {
        QString id, uuid;
        QJsonArray units;
        QHash<QString, qint64> sizes;
        QHash<QString, QByteArray> data;
        qint64 seen = -1; // (0.111.0) what its window had taken in when it made the change
    };

    Proj *openProject(const RegistryEntry &entry);
    // 0.113.0, for KeyAccess
    HostSession *servingHost(const QString &uuid) const;     // the session that serves the other devices, when this device hosts the project
    ClientSession *remoteSession(const QString &uuid) const; // ... the one with the host, when another one does
    QByteArray identityOf(const QString &uuid, const QString &device) const;
    void keysChanged(const QString &uuid);
    void noteReseal(const QString &folder);
    // 0.113.0: the key that the writer had for everything, when the project was encrypted with it the last time that this device looked: whoever has it may
    // give the project keys of its own ("": it always had some, or is not encrypted)
    QString keyBefore(const QString &folder) const;
    // 0.112.0
    bool takeOwnersKeys(const QString &folder); // 0.115.0: true when some were missing and are here now
    void refreshKeys(Proj *p);
    // 0.113.0: what Live Sync itself keeps in the folder is encrypted to the project's present key as well: a few files at a time, in between the other work
    void renewLocalFiles(const QString &uuid);
    QByteArray publicKeyOf(const Proj *p, const QString &device) const;
    void dropServerKeys(const QString &folder);
    void keepOwnKey(crypto::ProjectSettings *settings, const QList<crypto::ServerKey> &before) const;
    bool beginHost(Proj *p, qint64 epoch, QString *why, bool alone = false);
    // 0.111.0: this device works by itself while it does not reach the host, and meets it again
    bool mayGoAlone(const Proj &p) const;
    bool goAlone(Proj *p, bool inDoubt);
    void lookWhoIsAlone();
    void startMeeting(Proj *p);
    void endMeeting(Proj *p);
    void wireMeeting(Proj *p);
    void meetingDone(const QString &uuid);
    void tellBecame(const QString &uuid, const ClientSession::Became &became);
    void tellMeeting(const QString &uuid, const QList<Conflict> &conflicts, const QList<ReconcilePlan::Note> &notes);
    void tellMet(const QString &uuid);
    // 0.111.0: a change that waits in the outbox and that an open window has not read: it was made before the window opened the project
    bool notReadHere(const QString &uuid, const QString &opId) const;
    QString nameOfMember(const QString &uuid, const QString &device) const;
    VersionSite usedSite(const QString &uuid) const;
    void noteCount(const Proj *p);
    // 0.114.0: another program wrote into the folder of a shared project (KnownFiles.h): the writer is told, in plain words
    void tellStrangers(const QString &uuid, const KnownFiles::Strangers &found);
    bool lookForStrangers(Proj *p, const QStringList &docs);
    struct Kept;
    QList<Kept> keptParts(const QString &uuid, const QString &onlyId = QString()) const;
    void completeLedger(Proj *p);
    void failHost(Proj *p, const QString &why);
    void startAgain(const QString &uuid); // a project that could not be hosted: once more
    void joinOwnHost(Proj *p); // the loopback link of this device's windows to the project it hosts; made again when it ended
    void startClientPart(Proj *p);
    void makeAuthority(Proj *p);
    bool activateHost(Proj *p, qint64 epoch, QString *why, const QJsonArray &locks = QJsonArray(), bool tableLost = false);
    void retireHost(Proj *p);
    void followNewHost(Proj *p, const QString &hostDeviceId, qint64 epoch);
    bool authSend(const QString &uuid, const QString &deviceId, const QJsonObject &m);
    // this device handed `epoch` on by a planned hand-over whose proof starts from `seq` (its files are the new host's start)
    bool handedOnFromHere(const Proj *p, qint64 epoch, qint64 seq) const;
    Membership membershipFor(const RegistryEntry &e) const;
    void publishAccess(Proj *p);
    void refreshHostInfo(Proj *p);
    void startHost(const RegistryEntry &entry);
    void startClient(const RegistryEntry &entry);
    bool finishOwn(const QString &uuid, bool all, int ms);
    void stopProject(const QString &uuid, bool removeEntry);
    void wireClient(Proj *p);
    void wireToHost(Proj *p, ClientSession *c);
    void armRetry(Proj *p);
    void connectClient(Proj *p);
    void scheduleReconnect(Proj *p);
    // ---- direct links between the devices of one project (package 10)
    // Every device of a shared project keeps a link to each other member that the main link (client to host) does not cover:
    // the host (also an old host that was cut off) dials out to the members, the clients to each other. They carry the
    // messages of the authority (votes, proofs, announcements) and the signed presence messages (addresses and names).
    struct MeshPeer;
    void endPairingWith(net::TlsLink *link);
    void meshTick();
    void meshDial(Proj *p, const Member &m);
    bool meshAccept(net::TlsLink *link, const QJsonObject &first);
    bool meshAdopt(Proj *p, const QString &device, net::TlsLink *link, bool outgoing);
    void meshFrame(Proj *p, const QString &device, const net::Frame &f);
    bool meshReady(const Proj *p, const QString &device) const;
    bool mainReach(const Proj *p, const QString &device) const;
    void meshLost(Proj *p, const QString &device);
    void noteSeen(Proj *p, const QString &device, qint64 at); // (0.111.0) when another device was connected last (seconds since 1970)
    void keepSeen(Proj *p);                                   // ... kept for the next start
    void keepAddresses(Proj *p, const QString &device); // (0.111.0: in the registry, for the next start)
    QJsonObject presenceRecord(Proj *p);
    void sendPresence(Proj *p);
    void onPresence(Proj *p, const QString &from, const QJsonObject &m, const QString &seen);
    void applyDeviceName(Proj *p, const QString &device, const QString &name);
    QStringList ownAddresses() const;
    net::TrustPolicy memberTrust();
    bool blocked(const QString &device) const; // a test build's way to cut the network between two devices
    void noteWireRefusal(const QString &code);
    qint64 m_wireNoticeAt = 0;
    QHash<QString, QString> m_hostFailed; // (0.111.0) projects that could not be hosted: uuid -> why (tried again by a timer)
    QSet<QString> m_hostRetry;            // those with a timer running
    // ---- Live Sync over the internet (1.0, card N3)
    // a client link to `host`: TCP, or through the internet for an address "iroh:<id>" (nullptr when WAN is off or the server
    // cannot be reached; `p` says whose server: a project's own, else the program's)
    net::TlsLink *dialTo(const Proj *p, const QString &host, quint16 port, net::TrustPolicy trust);
    // where a device can be reached over the internet, added to a list of addresses to knock at (WAN on only), and only
    // those when the suite's switch says so
    void addWanTarget(const Proj *p, const QString &device, QList<std::pair<QString, quint16>> &where) const;
    WanServer serverOf(const Proj *p, bool toConnect = true) const; // toConnect: with the secret from the key store
    void syncWanServers();
    void startWan();
    void noteNoDirect(const QString &device, const QString &code);
    // ---- joining with a code (1.0, card N4)
    struct Invite {
        QByteArray secret;
        QString uuid;
        qint64 until = 0; // the service's clock
        bool used = false;
    };
    QList<Invite> m_invites;
    QList<QByteArray> openInviteSecrets() const;
    QString m_askUuid, m_askName; // the host: the join that waits for the writer's answer
    Role m_askRole = Role::Editor;
    struct CodeJoin;
    std::unique_ptr<CodeJoin> m_codeJoin;
    WanServer m_codeJoinServer;
    void codeJoinEnd(bool ok, const QString &folderOrReason);
    void codeJoinFetch(const QString &hostDevice, int attempt);
    void startJoinPairing(net::TlsLink *link);
    bool joinByPairing(const JoinCode &code, QString *why);
    // ---- a paired device asks to join (0.103.0, item 214)
    using Address = QPair<QString, quint16>;
    QList<Address> addressesOfPeer(const net::PeerRecord &r) const;
    void fetchFrom(const net::PeerRecord &r, QList<Address> at);
    bool askAt(const net::PeerRecord &r, QList<Address> at);
    // ---- the locks of a server (0.112.0)
    struct VaultTalk { // one question of one closing
        QString nonce;
        bool asking = false, allowed = false, refused = false, toldLocked = false;
        QString needsKey; // while it asks
        serverlocks::LockChange change;
    };
    struct VaultState {
        bool heard = false, open = false, ticked = true, refusedOpen = false, toldOther = false;
        qint64 heardAt = 0, askedAt = 0, pause = 0;
        QHash<QString, VaultTalk> talks; // by kind
    };
    QHash<QString, VaultState> m_vaults; // by the server's id
    std::function<QJsonObject(const QString &)> m_vaultAsk;
    QJsonObject vaultAnswer(net::TlsLink *link, const QJsonObject &vault);
    QJsonObject vaultAnswerOne(const net::PeerRecord &server, bool atHome, const QJsonObject &ask, VaultState *state);
    void takeVaultPeer(const net::PeerRecord &server, const QString &address, const QJsonObject &peer, VaultState *state);
    void tickVaults();
    void onJoinAsk(net::TlsLink *link, const QJsonObject &m);
    void endAccessAsk(const QString &deviceId, const QJsonObject &answer, bool joined);
    void tickAccessAsks();
    bool startAsk(const net::PeerRecord &r, net::TlsLink *link, const QString &address, quint16 port, const JoinCode &code);
    void askEnd(bool ok, const QString &uuid, const QString &folderOrReason);
    struct AccessAsk {            // the host: a question that waits for the writer
        QPointer<net::TlsLink> link;
        QJsonObject request;
        QString uuid;
        qint64 until = 0, lastWait = 0; // the service's clock
    };
    QHash<QString, AccessAsk> m_accessAsks; // by the device's id
    QHash<QString, qint64> m_askRefused;    // device id -> when the writer said no
    struct AskJoin;               // the other device: its question
    std::unique_ptr<AskJoin> m_ask;
    void pairedNow(const QString &deviceId);
    QString m_pairFor;            // (item 213) the project the next paired device gets into
    Role m_pairForRole = Role::None;
    std::unique_ptr<WanNode> m_wan;
    WanConfig m_wanCfg;
    QString m_wanError;
    QHash<QString, QString> m_wanIds;       // device id -> its endpoint id (its signed presence messages)
    QHash<QString, qint64> m_noDirectAt;    // device id -> when the writer was last told
    QString m_noDirect;
    qint64 m_noDirectLast = 0;
    void onTlsLink(net::TlsLink *link);
    void route(net::TlsLink *link, const net::Frame &first);
    void answerProjectList(net::TlsLink *link, const QJsonObject &m);
    void onWindowFrame(Window *w, const net::Frame &f);
    void onWindowMessage(Window *w, const QJsonObject &m);
    void onWindowClosed(Window *w);
    void windowLeft(const QString &uuid);
    void windowAttach(Window *w, const QJsonObject &m);
    void windowSubmit(Window *w, const QJsonObject &m);
    void windowRead(Window *w, const QString &uuid, const QJsonObject &files);
    void windowJob(Window *w, const QJsonObject &m);
    void windowLive(Window *w, const QJsonObject &m);                                   // 0.105.0 (item 250)
    void hostLive(Proj *p, const QString &device, net::Link *link, const QJsonObject &m); // 0.105.0 (item 250)
    void finishSubmit(Window *w, QString id);
    void sendWindow(Window *w, const QJsonObject &m);
    // (0.111.0) a message that changes the folder under the windows; `before`: the revisions it replaces
    void tellChange(const QString &uuid, const QJsonObject &m, const QHash<QString, qint64> &before, const ClientSession::Newer &newer);
    void tellWindows(const QString &uuid, const QJsonObject &m);
    void scheduleState(const QString &uuid);
    void emitState(const QString &uuid);
    void checkIdle();
    QString problemOf(const Proj &p) const; // what the writer has to know about (Problem); "" = nothing
    ShareState shareStateOf(const Proj &p) const;
    QString readOnlyReason(const Proj &p) const;
    void refreshDiscovery();
    QString replicaFolderFor(const QString &uuid, const QString &title) const;

    bool m_takesNoMore = false;
    Config m_cfg;
    bool m_running = false;
    bool m_keepHosting = false;
    net::DeviceIdentity *m_id = nullptr;
    std::unique_ptr<net::DeviceIdentity> m_ownId;
    std::unique_ptr<net::PeerStore> m_peers;
    std::unique_ptr<Registry> m_registry;
    Clock *m_clock = nullptr;
    std::unique_ptr<Clock> m_ownClock;
    std::unique_ptr<Clock> m_scopedClock; // the clock of the sessions: ticks are delivered inside a ServiceScope
    std::unique_ptr<net::TlsServer> m_server;
    std::unique_ptr<Discovery> m_discovery;
    std::unique_ptr<LocalServer> m_local;
    QString m_localName;
    // AU-23: the id this device announces on the network now (it changes every hour; see DeviceIdentity::announcedId)
    QList<Discovery::Pub> announcedNow();
    qint64 announceHour() const;
    bool peerAnnounces(const net::PeerRecord &r, const QString &id) const { return r.announces(id, announceHour()); }
    void refreshAnnouncedId();
    QStringList m_announced;   // the ids announced now (to be told apart from the other devices' in the list of what is found)
    QString m_announcedKey, m_pairId;
    net::PairingWindow m_pairWindow;
    QPointer<net::PairingSession> m_pairing;
    QPointer<net::TlsLink> m_pairLink;
    QString m_pairCode;
    QHash<QString, Proj *> m_projects;
    QList<Window *> m_windows;
    QTimer m_idleTimer;
    QSet<QString> m_statePending;
    QSet<QString> m_netPending; // (card N4) W_NET to send
    QSet<QString> m_asks; // "uuid|resource": an edit request of this device that is open
    QSet<QString> m_declined;
    QList<RemoteProject> m_remote;
    QSet<QString> m_cannotOpen; // 0.115.0: noteCannotOpen
    QList<RemoteHost> m_remoteHosts;
    QHash<QString, qint64> m_remoteSeen; // device id -> when it answered last (the service's clock)
    QHash<QString, QPointer<net::TlsLink>> m_fetching; // device id -> the connection that asks for its projects (0.110.0)
    QHash<QString, Address> m_answeredAt; // device id -> where it last told its projects: tried first the next time (0.110.0)
    QHash<QString, QPair<QString, quint16>> m_peerAddr; // device id -> where it was reached or told to be
    QHash<QString, QList<QPair<QString, quint16>>> m_addrs; // device id -> the addresses its signed presence messages named (newest first)
    qint64 m_lastPresence = 0;
    QTimer m_presence;                                  // once a second: the connected devices were heard of
    std::unique_ptr<ServiceStatus> m_status;
    std::unique_ptr<KeyAccess> m_keys; // 0.113.0
};

} // namespace collab
} // namespace qb
