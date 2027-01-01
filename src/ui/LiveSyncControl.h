#pragma once
// Live Sync's interface to the program (0.99.0, work package 7): what the windows and dialogs of Live Sync ask of the
// service beyond the read-only StatusModel and its StatusActions (core/collab/StatusModel.h): the switch, the device's
// name, pairing, joining, access of the hosted projects, recovery drafts and the answers to edit requests.
//
// The service of a program (work package 5) implements LiveSyncControl and hands it to the interface with
// setLiveSyncControl(); until then the built-in stand-in answers: it keeps only the switch, the device's name and the
// hosting option (settings of this program, Live Sync off), and every other call does nothing. A call returns at once;
// the result shows in the model's signals or in the signals below.
#include "core/collab/StatusModel.h"
#include "core/collab/JoinCode.h"
#include "core/collab/ServerLocks.h"
#include "core/collab/WanNode.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

class QWidget;

namespace qb {
namespace collab {
class KeyAccess;
}
namespace livesync {

// A device found in the network (a paired one or one with an open pairing window).
struct DiscoveredDevice {
    QString key;       // what pairWith() takes (an instance id or an address)
    QString name;      // "" while its pairing window is closed (names are shown only then)
    QString address;
    bool pairingOpen = false;
    bool paired = false;
};

// A project shared by a paired device, as the join dialog lists it.
struct RemoteProject {
    QString uuid;
    QString title;
    QString hostDeviceId;
    QString hostName;
    bool hostOnline = false;
};

// One device's access to a hosted project.
struct AccessEntry {
    enum Role { None, Editor, Reader };
    QString deviceId;
    QString name;
    Role role = None;
    bool online = false;
    bool mayHost = true;  // may become host (desktops by default; Android and readers only when allowed)
};

// A recovery draft: changes kept on this device that were not accepted by the host.
struct DraftInfo {
    QString id;
    QString uuid;
    QString docId;
    QString docTitle;
    QDateTime when;
    QString reason;   // "not sent before the takeover", "made after the split" (translated)
    // (0.111.0) a document's text can be compared, kept as a copy and taken over; snapshots can be kept as documents; anything else (a
    // mind map, an object, an entry of the binder ...) can be taken over
    enum What { Text, Snapshots, Other } what = Text;
};

// What a window is asked to do with the text of a recovery draft (Compare, Keep as Copy, Take Over). The window that has the draft's
// project open sets `handled` and carries it out; when none does, the interface tells the writer to open the project first.
struct DraftAction {
    enum Kind { Compare, KeepAsCopy, TakeOver } kind = Compare;
    QString uuid;
    QString docId;
    QString docTitle;
    QString title;     // the document's title in the draft
    DraftInfo::What what = DraftInfo::Text;
    QByteArray text;   // the draft's text file (Markdown, or RTF when `rtf`)
    QJsonArray ops;    // (0.111.0) what the draft has of the project file
    QList<QPair<QString, QByteArray>> files; // all its files by their place in the project
    bool rtf = false;
    bool handled = false;
};

// 1.0 (card N3): Live Sync over the internet, as the options page and the help window show it
struct WanInfo {
    bool on = false;
    QString id;             // this device's endpoint id
    QString server;         // the program's server ("" = none set)
    int relay = 0;          // 0 (QBWAN_OK) = online at the server, else a QBWAN_RELAY_* code
    QString relayText;      // the library's text (English)
    QString addresses;      // this device's direct addresses as iroh knows them
    bool publicV4 = false, publicV6 = false;
    QString noDirect;       // the device of the last connection without a direct path ("" = none)
    QString error;          // why it could not be switched on
};

class LiveSyncControl : public QObject
{
    Q_OBJECT
public:
    explicit LiveSyncControl(QObject *parent = nullptr) : QObject(parent) {}

    // 0.113.0: the keys of encrypted projects: who may open them, the questions about it (null: without a service)
    virtual collab::KeyAccess *keys() { return nullptr; }
    virtual collab::StatusModel *model() = 0;
    virtual collab::StatusActions *actions() = 0;

    // ---- the options page
    virtual bool enabled() const = 0;
    virtual void setEnabled(bool on) = 0;
    // why it cannot be switched on here ("" when it can)
    virtual QString unavailableReason() const { return QString(); }
    // 0.103.0 (item 212): Live Sync is switched on and has not started in this session yet: it starts (and asks for what it needs, the
    // key store's password or the PIN) when a shared project is opened or the writer uses it, with wake(); enabled() is true meanwhile.
    // 0.112.0: on a device that knows a server with locks, a moment after the program
    virtual bool waiting() const { return false; }
    // starts it now if it waits; true when it runs. False: it waits on (unavailableReason() says why)
    virtual bool wake() { return true; }
    virtual QString deviceName() const = 0;
    virtual void setDeviceName(const QString &name) = 0;
    virtual bool keepHosting() const = 0;
    virtual void setKeepHosting(bool on) = 0;
    virtual QStringList addresses() const { return {}; }
    virtual int port() const { return 0; }
    virtual QString fingerprint() const { return QString(); }
    virtual QString protocolText() const { return QString(); }
    virtual QString roundTripText() const { return QString(); }
    virtual void removeDevice(const QString &deviceId) { Q_UNUSED(deviceId) }

    // ---- Live Sync over the internet (1.0, card N3): off by default; the settings below say which server
    virtual bool wanEnabled() const { return false; }
    virtual void setWanEnabled(bool on) { Q_UNUSED(on) }
    virtual WanInfo wanInfo() const { return WanInfo(); }
    // the program's server settings changed (the address, the login, a pasted server code): used from now on
    virtual void wanSettingsChanged() {}
    // a project's own server ("" = the program's) and its key fingerprint
    virtual collab::WanServer projectServer(const QString &uuid) const { Q_UNUSED(uuid) return collab::WanServer(); }
    virtual bool setProjectServer(const QString &uuid, const collab::WanServer &server, QString *error)
    {
        Q_UNUSED(uuid) Q_UNUSED(server)
        if (error)
            *error = tr("Live Sync is not running.");
        return false;
    }

    // ---- pairing
    virtual QList<DiscoveredDevice> discovered() const { return {}; }
    virtual void openPairingWindow() {}                       // the host's side: 120 s
    virtual void closePairingWindow() {}
    virtual bool pairingWindowOpen() const { return false; }
    virtual void pairWith(const QString &key) { Q_UNUSED(key) }
    virtual void pairWithAddress(const QString &address) { Q_UNUSED(address) }
    virtual void answerPairing(bool codesMatch) { Q_UNUSED(codesMatch) }
    virtual void cancelPairing() {}

    // ---- sharing and joining
    virtual bool shareProject(const QString &folder, QString *error)
    {
        Q_UNUSED(folder)
        if (error)
            *error = tr("Live Sync is not running.");
        return false;
    }
    // 0.114.0: a sharing that this device knows nothing of is in the project's folder, and the writer can say that nobody shares it any more
    // (core/collab/Service.h: EarlierSharing). `there` false: nothing to ask; what else keeps the project from being shared, shareProject says.
    struct EarlierSharing {
        bool there = false, sameName = false;
        QString hostName;
        QDateTime last;
    };
    virtual EarlierSharing earlierSharing(const QString &folder) const { Q_UNUSED(folder) return EarlierSharing(); }
    // 0.114.0: what another program (a sync program) did in the folder of a shared project, once; "" = nothing
    virtual QString takeFolderNote(const QString &uuid) { Q_UNUSED(uuid) return QString(); }
    // ... what it left is put aside in the project's folder
    virtual bool putEarlierSharingAside(const QString &folder, QString *error) { Q_UNUSED(folder) Q_UNUSED(error) return true; }
    virtual QList<RemoteProject> remoteProjects() const { return {}; }
    virtual void join(const QString &deviceId, const QString &uuid) { Q_UNUSED(deviceId) Q_UNUSED(uuid) }
    // 0.115.0: the copies of other devices' projects that cannot be opened on this device (core/collab/Service.h: JoinedTrouble). The Join window lists
    // them, so that they can be left and joined once more.
    struct CannotOpen {
        enum Why { Gone, NoKey, Damaged, Waiting };
        QString uuid, title, folder, hostName;
        Why why = Damaged;
    };
    virtual QList<CannotOpen> cannotOpen() const { return {}; }
    virtual void noteCannotOpen(const QString &uuid, bool cannot) { Q_UNUSED(uuid) Q_UNUSED(cannot) }
    virtual void leaveCopy(const QString &uuid) { actions()->stopSharing(uuid); }

    // ---- 0.103.0 (item 214): a paired device asks to join, without being paired again
    // the paired devices that can be reached now (id, name)
    virtual QList<QPair<QString, QString>> reachableHosts() const { return {}; }
    // asks that device's writer; the result comes as for any join (joinProgress, joinFinished)
    virtual void askToJoin(const QString &deviceId) { Q_UNUSED(deviceId) }
    virtual void cancelAskToJoin() {}
    // the host: the projects a device that asked (accessAsked) may be let into (uuid, title), and the writer's answer (None: no)
    virtual QList<QPair<QString, QString>> projectsToOffer(const QString &deviceId) const { Q_UNUSED(deviceId) return {}; }
    virtual void answerAccessAsk(const QString &deviceId, const QString &uuid, AccessEntry::Role role)
    {
        Q_UNUSED(deviceId) Q_UNUSED(uuid) Q_UNUSED(role)
    }
    // 0.103.0 (item 213): the device that is paired next gets into this project in the same step ("" = no more)
    virtual void setPairingAccess(const QString &uuid, AccessEntry::Role role) { Q_UNUSED(uuid) Q_UNUSED(role) }

    // ---- 1.0 (card N4): a new device joins over the internet with a join code (core/collab/JoinCode.h)
    // the host: an invitation for a project this device hosts (an invalid code with *error when it cannot be made)
    virtual collab::JoinCode invite(const QString &uuid, QString *error)
    {
        Q_UNUSED(uuid)
        if (error)
            *error = tr("Live Sync is not running.");
        return collab::JoinCode();
    }
    // the invitation's window closed: its code is good no more
    virtual void endInvite(const collab::JoinCode &code) { Q_UNUSED(code) }
    // the host's writer lets the device that asked (joinAsked) in, as an editor or a reader, or not
    virtual void answerJoin(bool allow, AccessEntry::Role role) { Q_UNUSED(allow) Q_UNUSED(role) }
    // the other device: joins with a pasted code, a link or a scanned QR code (sync over the internet is switched on for it);
    // the steps and the end come as joinProgress and joinFinished (the copy as for any join)
    virtual void joinWithCode(const QString &codeOrLink) { Q_UNUSED(codeOrLink) }
    virtual void cancelCodeJoin() {}
    // the state of the network for the status icons (1.0, card N4): Live Sync on, sync over the internet on, and for a project
    // (uuid "" = none): hosted here, joined, connected over the internet or in the local network, data under way
    struct NetState {
        bool on = false, wan = false, online = false;   // online: at the sync server (WAN)
        QString server;                                   // that server's host
        bool host = false, client = false;
        bool connected = false, overWan = false, transfer = false;
        int peers = 0;                                    // the host: devices connected
    };
    virtual NetState netState(const QString &uuid) const { Q_UNUSED(uuid) return NetState(); }

    // ---- hosted projects
    virtual QList<AccessEntry> access(const QString &uuid) const { Q_UNUSED(uuid) return {}; }
    virtual void setAccess(const QString &uuid, const QString &deviceId, AccessEntry::Role role)
    {
        Q_UNUSED(uuid) Q_UNUSED(deviceId) Q_UNUSED(role)
    }
    virtual void setPriority(const QString &uuid, const QStringList &deviceIdsInOrder) { Q_UNUSED(uuid) Q_UNUSED(deviceIdsInOrder) }
    virtual void transferHosting(const QString &uuid, const QString &deviceId) { Q_UNUSED(uuid) Q_UNUSED(deviceId) }
    // 0.116.0: the name of the Quillbinder server that hosts the project whenever it is there; empty: no server has this place
    virtual QString mainServer(const QString &uuid) const { Q_UNUSED(uuid) return QString(); }

    // ---- 0.111.0: "Put on the Server" (core/collab/PutOnServer.h; the server: nas-server/)
    // the paired devices that are Quillbinder servers (also while Live Sync waits to be used)
    struct ServerDevice {
        QString deviceId, name;
    };
    virtual QList<ServerDevice> servers() const { return {}; }
    // why the project in `folder` cannot be put on that server, as a sentence ("" = it can)
    virtual QString putOnServerRefusal(const QString &folder, const QString &deviceId) const
    {
        Q_UNUSED(folder) Q_UNUSED(deviceId)
        return tr("Live Sync is not running.");
    }
    // begins it; how far it is and how it ended come as putOnServerStep and putOnServerFinished. False with *error when it cannot begin
    virtual bool putOnServer(const QString &folder, const QString &deviceId, QString *error)
    {
        *error = putOnServerRefusal(folder, deviceId);
        return false;
    }
    // while a project is being put on a server: its uuid ("" = none), and the step (0 the server is called, 1 it copies, 2 it takes over;
    // 0.112.0: 3 it is encrypted to the server's key as well, puttingFiles() of how many)
    virtual QString puttingOnServer(int *step = nullptr) const { Q_UNUSED(step) return QString(); }
    virtual QPair<int, int> puttingFiles() const { return {0, 0}; }

    // ---- 0.112.0: a server asks this device to open the locks of its encrypted projects (Service::vaultAsked)
    struct VaultQuestion {
        QString server, name; // its id and its name
        QString kind;         // "open" (this device is not at home), "emergency", or "change" (0.115.0: other locks)
        QString needsKey;     // the key whose passphrase is needed for it ("" = none)
        collab::serverlocks::LockChange change = {}; // of the kind "change": what they would be
    };
    virtual QList<VaultQuestion> vaultQuestions() const { return {}; }
    virtual void answerVault(const QString &server, const QString &kind, bool allow) { Q_UNUSED(server) Q_UNUSED(kind) Q_UNUSED(allow) }

    // ---- recovery drafts (uuid "" = of all projects)
    virtual QList<DraftInfo> drafts(const QString &uuid) const { Q_UNUSED(uuid) return {}; }
    virtual void compareDraft(const QString &id) { Q_UNUSED(id) }
    virtual void keepDraftAsCopy(const QString &id) { Q_UNUSED(id) }
    virtual void takeOverDraft(const QString &id) { Q_UNUSED(id) }
    virtual void deleteDraft(const QString &id) { Q_UNUSED(id) }

    // ---- an edit request of another device for a document this device holds
    virtual void handOver(const QString &uuid, const QString &resource) { Q_UNUSED(uuid) Q_UNUSED(resource) }
    virtual void decline(const QString &uuid, const QString &resource) { Q_UNUSED(uuid) Q_UNUSED(resource) }

signals:
    void enabledChanged();
    // 0.103.1 (item 222): Live Sync is switched on and starts in this program now; a window that holds a project this device
    // hosts, opened while Live Sync was off, closes it first (a direct connection), so that the service finds every change on the disk
    void aboutToStart();
    // rc8 (item 274, found by S-F13): Live Sync is switched off and stops in this program now; a window that holds a project of the
    // service (a follower) closes it first (a direct connection), so that what was typed there is handed to the service while it
    // still runs, and opens it again afterwards: a project this device hosts as any project, a copy read-only
    void aboutToStop();
    void discoveredChanged();
    void pairingWindowChanged();
    void pairingCode(const QString &otherName, const QString &code);   // show the code, ask "Codes Match / They Differ"
    void pairingFinished(bool ok, const QString &text);
    void joinProgress(const QString &uuid, int percent, const QString &text);
    void joinFinished(const QString &uuid, bool ok, const QString &folderOrError);
    void accessChanged(const QString &uuid);
    void draftsChanged();
    // a window is asked to carry out a draft action (see DraftAction); a direct connection: the receiver sets `handled`
    void draftActionRequested(qb::livesync::DraftAction *action);
    // a sentence for the writer about a draft action (it could not be done, or what was done)
    void draftNote(const QString &text);
    void editAsked(const QString &uuid, const QString &resource, const QString &askerName);
    void editAskEnded(const QString &uuid, const QString &resource);
    void foundUnknownHostRefused(const QString &projectTitle);   // "An unknown device tried to take over hosting ..."
    void folderTouched(const QString &uuid);                     // 0.114.0: takeFolderNote() has something
    // Live Sync over the internet: switched on or off, online at the server or not
    void wanChanged();
    // a connection to a device found no direct path: the help window
    void wanNoDirectPath(const QString &deviceName);
    // 1.0 (card N4) the host: a device with a join code asks to join; the question is over (joined or not)
    void joinAsked(const QString &uuid, const QString &deviceName, const QString &projectTitle);
    void joinAskEnded(const QString &uuid, const QString &deviceName, bool joined);
    // 0.103.0 (item 214) the host: a paired device asks to join a project (`uuid` "" = the writer picks it); the question is over
    void accessAsked(const QString &deviceId, const QString &deviceName, const QString &uuid);
    void accessAskEnded(const QString &deviceId, bool joined);
    // the network state of the status icons changed
    void netChanged();
    // 0.112.0: a server's question about its locks; it is over (answered here or on another device, or taken back)
    void vaultAsked(const qb::livesync::LiveSyncControl::VaultQuestion &question);
    void vaultAskEnded(const QString &server, const QString &kind);
    // 0.111.0: putOnServer(): the step it is at (0 to 3), and its end (`text`: a sentence for the writer)
    void putOnServerStep(int step);
    void putOnServerFinished(bool ok, const QString &text);
};

// 1.0 (card N4): the network state from the service's JSON (Service::netJson, or a W_NET message in another process)
LiveSyncControl::NetState netStateFromJson(const QJsonObject &o);
// 1.0 (card N4): a link (quillbinder://join?...) or a scanned code for the Join window; the window that opens takes it
void setPendingJoinCode(const QString &codeOrLink);
QString takePendingJoinCode();
// the tablet's camera scanner (android/MobileScan.cpp sets it; elsewhere none): opens it and calls `done` with the code read
// ("" when the writer closed it)
using QrScanner = std::function<void(QWidget *parent, std::function<void(const QString &)> done)>;
void setQrScanner(QrScanner scanner);
const QrScanner &qrScanner();
// the sentence for a join's end code (JOIN_EXPIRED, JOIN_REFUSED, NO_DIRECT_PATH ...); a sentence stays as it is
QString codeJoinReasonText(const QString &code);
// 0.113.0: what stopped a shared project (collab::ProjectStatus::problemText, "CODE: what" when the copy's session ended by itself) as a sentence; a
// sentence stays as it is
QString problemSentence(const QString &problemText);
// 0.103.0 (item 214): the same for a paired device that asked to join (REFUSED, TIMEOUT, NOTHING, BUSY, OLD_VERSION ...); "" = no
// sentence is needed (the writer stopped it)
QString askReasonText(const QString &code);
// 0.103.0 (item 212): Live Sync is started for something the writer does with it, if it waits; false (and a box says why) when it
// could not start
bool readyForUse(QWidget *parent);

// The control the interface uses: the service's once it is set, else the stand-in. Never null. The service owns its control.
LiveSyncControl &liveSyncControl();
bool hasLiveSyncControl();                            // a control of the service (or of a suite) is set
void setLiveSyncControl(LiveSyncControl *control);   // nullptr: the stand-in again

// This program's three settings of Live Sync (File > Options > Live Sync), for the stand-in and for the service.
bool prefEnabled();
// (0.102.0) Live Sync is switched on, but at a start of the program it could not start (the key store's password was not given in time):
// it is off until the next start, which tries again. Switching it on or off by hand ends that.
bool prefTryAgain();
void setPrefTryAgain(bool on);
// 0.99.0 (AU-15): whether Live Sync may run on this device: the switch is on (the suites' switch QB_LS_SWITCH_ON stands in for it)
bool switchOn();
void setPrefEnabled(bool on);
QString prefDeviceName();   // the host's name when none was set
void setPrefDeviceName(const QString &name);
bool prefKeepHosting();
void setPrefKeepHosting(bool on);

// 1.0 (card N3): the settings of Live Sync over the internet. WAN is off by default and off again when the program starts,
// unless "keep it on after a restart" is set; the server is a host name or address (empty at installation). A server's key
// fingerprint and the user name of its login are kept with its address; its secret (the login's key, or that of a server code) in
// the key store ("Live Sync server secret <host>"), never in a settings file. The password itself is kept nowhere.
bool prefWanOn();
void setPrefWanOn(bool on);
bool prefWanKeep();
void setPrefWanKeep(bool on);
// the server's address ("" = none). Up to 0.114 the project's public server was a choice of its own ("livesync/wanOfficial"): a device
// that has it still reads as that server's address, and the old choice goes with the first address set here
QString prefWanServer();
void setPrefWanServer(const QString &host);
QString prefWanPin(const QString &host);   // "" = none kept
void setPrefWanPin(const QString &host, const QString &pin);
QString prefWanUser(const QString &host);  // 0.115.0: the user name of the login kept for that server; "" = none (or a server code's)
void setPrefWanUser(const QString &host, const QString &user);
QString wanSecretEntry(const QString &host);
QString wanSecret(const QString &host);    // "" = none kept
bool setWanSecret(const QString &host, const QString &secret, QString *error = nullptr);
// the program's server with its pin and secret ("" host when none is set)
// the server's address and key fingerprint, for every display and check: never asks the key store (item 198: a wallet that is
// locked asked for its password when the options opened)
collab::WanServer programWanServer();
// the same with the server's secret from the key store: only for connecting
collab::WanServer programWanServerToConnect();
// takes a server code (the field becomes its host, the fingerprint and the secret are kept); false with a sentence
bool applyServerCode(const QString &code, QString *why = nullptr);
// 0.115.0: works out a login's key on a thread of its own and calls `done` with it in `context`'s thread (not when that is gone)
void workOutLogin(const QString &user, const QString &password, QObject *context, const std::function<void(const QString &key)> &done);
// keeps a login for a server: the name in the settings, the key in the key store; false with a sentence
bool keepWanLogin(const QString &host, const QString &user, const QString &key, QString *why = nullptr);
// forgets the login of a server (its key too)
void forgetWanLogin(const QString &host);
// called once when the program starts: WAN off unless it is to stay on after a restart
void resetWanAtStart();

// A control filled by hand, for the suites of the interface: the calls are noted, the signals are fired by the suite.
class FakeLiveSyncControl : public LiveSyncControl
{
    Q_OBJECT
public:
    explicit FakeLiveSyncControl(QObject *parent = nullptr) : LiveSyncControl(parent) {}
    collab::StatusModel *model() override { return &status; }
    collab::StatusActions *actions() override { return &status; }
    bool enabled() const override { return on; }
    void setEnabled(bool v) override
    {
        on = v;
        calls << QStringLiteral("enabled:%1").arg(v);
        emit enabledChanged();
    }
    QString unavailableReason() const override { return unavailable; }
    QString deviceName() const override { return name; }
    void setDeviceName(const QString &n) override { name = n; calls << QStringLiteral("name:") + n; }
    bool keepHosting() const override { return keep; }
    void setKeepHosting(bool v) override { keep = v; calls << QStringLiteral("keep:%1").arg(v); }
    QStringList addresses() const override { return addr; }
    int port() const override { return portNumber; }
    QString fingerprint() const override { return QStringLiteral("AB12 CD34"); }
    QString protocolText() const override { return QStringLiteral("Live Sync 1, TLS 1.3"); }
    QString roundTripText() const override { return QStringLiteral("3 ms"); }
    void removeDevice(const QString &id) override { calls << QStringLiteral("remove:") + id; }
    bool wanEnabled() const override { return wanOn; }
    void setWanEnabled(bool v) override
    {
        wanOn = v;
        calls << QStringLiteral("wan:%1").arg(v);
        emit wanChanged();
    }
    WanInfo wanInfo() const override { return wan; }
    void wanSettingsChanged() override { calls << QStringLiteral("wansettings"); }
    QList<DiscoveredDevice> discovered() const override { return found; }
    void openPairingWindow() override { calls << QStringLiteral("openwindow"); windowOpen = true; emit pairingWindowChanged(); }
    void closePairingWindow() override { calls << QStringLiteral("closewindow"); windowOpen = false; emit pairingWindowChanged(); }
    bool pairingWindowOpen() const override { return windowOpen; }
    void pairWith(const QString &key) override { calls << QStringLiteral("pair:") + key; }
    void pairWithAddress(const QString &a) override { calls << QStringLiteral("pairaddr:") + a; }
    void answerPairing(bool m) override { calls << QStringLiteral("answer:%1").arg(m); }
    void cancelPairing() override { calls << QStringLiteral("cancelpair"); }
    bool shareProject(const QString &folder, QString *error) override
    {
        calls << QStringLiteral("share:") + folder;
        if (!shareOk && error)
            *error = QStringLiteral("refused");
        return shareOk;
    }
    EarlierSharing earlierSharing(const QString &) const override { return earlier; }
    bool putEarlierSharingAside(const QString &folder, QString *error) override
    {
        calls << QStringLiteral("aside:") + folder;
        if (!asideOk && error)
            *error = QStringLiteral("cannot be moved");
        if (asideOk)
            earlier = EarlierSharing();
        return asideOk;
    }
    QList<RemoteProject> remoteProjects() const override { return remote; }
    QList<CannotOpen> cannotOpen() const override { return broken; }
    void leaveCopy(const QString &u) override
    {
        calls << QStringLiteral("leavecopy:") + u;
        broken.removeIf([&u](const CannotOpen &c) { return c.uuid == u; });
    }
    void join(const QString &d, const QString &u) override { calls << QStringLiteral("join:%1:%2").arg(d, u); }
    QList<QPair<QString, QString>> reachableHosts() const override { return hosts; }
    void askToJoin(const QString &d) override { calls << QStringLiteral("ask:") + d; }
    void cancelAskToJoin() override { calls << QStringLiteral("cancelask"); }
    QList<QPair<QString, QString>> projectsToOffer(const QString &) const override { return offers; }
    void answerAccessAsk(const QString &d, const QString &u, AccessEntry::Role r) override
    {
        calls << QStringLiteral("answerask:%1:%2:%3").arg(d, u).arg(int(r));
    }
    void setPairingAccess(const QString &u, AccessEntry::Role r) override { calls << QStringLiteral("pairaccess:%1:%2").arg(u).arg(int(r)); }
    bool waiting() const override { return waits; }
    bool wake() override
    {
        calls << QStringLiteral("wake");
        if (wakes)
            waits = false;
        return wakes;
    }
    QList<AccessEntry> access(const QString &uuid) const override { return accessList.value(uuid); }
    void setAccess(const QString &uuid, const QString &d, AccessEntry::Role r) override
    {
        calls << QStringLiteral("access:%1:%2:%3").arg(uuid, d).arg(int(r));
    }
    void setPriority(const QString &uuid, const QStringList &o) override { calls << QStringLiteral("priority:%1:%2").arg(uuid, o.join(QLatin1Char(','))); }
    void transferHosting(const QString &uuid, const QString &d) override { calls << QStringLiteral("transfer:%1:%2").arg(uuid, d); }
    QList<DraftInfo> drafts(const QString &uuid) const override
    {
        QList<DraftInfo> out;
        for (const DraftInfo &d : draftList)
            if (uuid.isEmpty() || d.uuid == uuid)
                out << d;
        return out;
    }
    void compareDraft(const QString &id) override { calls << QStringLiteral("compare:") + id; }
    void keepDraftAsCopy(const QString &id) override { calls << QStringLiteral("keep:") + id; }
    void takeOverDraft(const QString &id) override { calls << QStringLiteral("takedraft:") + id; }
    void deleteDraft(const QString &id) override
    {
        calls << QStringLiteral("deletedraft:") + id;
        for (int i = 0; i < draftList.size(); ++i)
            if (draftList.at(i).id == id) {
                draftList.removeAt(i);
                break;
            }
        emit draftsChanged();
    }
    void handOver(const QString &u, const QString &r) override { calls << QStringLiteral("handover:%1:%2").arg(u, r); }
    void decline(const QString &u, const QString &r) override { calls << QStringLiteral("decline:%1:%2").arg(u, r); }
    collab::JoinCode invite(const QString &uuid, QString *error) override
    {
        calls << QStringLiteral("invite:") + uuid;
        if (!inviteError.isEmpty() && error)
            *error = inviteError;
        return inviteError.isEmpty() ? inviteCode : collab::JoinCode();
    }
    void endInvite(const collab::JoinCode &c) override { calls << QStringLiteral("endinvite:") + c.uuid; }
    void answerJoin(bool allow, AccessEntry::Role role) override { calls << QStringLiteral("answerjoin:%1:%2").arg(allow).arg(int(role)); }
    void joinWithCode(const QString &code) override { calls << QStringLiteral("joincode:") + code; }
    void cancelCodeJoin() override { calls << QStringLiteral("canceljoin"); }
    NetState netState(const QString &uuid) const override { return nets.value(uuid, net); }
    QList<ServerDevice> servers() const override { return serverList; }
    QString putOnServerRefusal(const QString &, const QString &) const override { return serverRefusal; }
    bool putOnServer(const QString &folder, const QString &d, QString *error) override
    {
        calls << QStringLiteral("putonserver:%1:%2").arg(folder, d);
        *error = serverRefusal;
        return serverRefusal.isEmpty();
    }
    QString puttingOnServer(int *step = nullptr) const override
    {
        if (step)
            *step = putStep;
        return putting;
    }
    QPair<int, int> puttingFiles() const override { return putFiles; }
    QList<VaultQuestion> vaultQuestions() const override { return vaultQuestionList; }
    void answerVault(const QString &s, const QString &k, bool allow) override { calls << QStringLiteral("vault:%1:%2:%3").arg(s, k).arg(allow); }
    QPair<int, int> putFiles;
    QList<VaultQuestion> vaultQuestionList;

    QList<ServerDevice> serverList;
    QString serverRefusal, putting;
    int putStep = 0;
    collab::FakeStatusModel status;
    bool on = false;
    QString unavailable;
    QString name = QStringLiteral("This Computer");
    bool keep = false;
    QStringList addr;
    int portNumber = 0;
    QList<DiscoveredDevice> found;
    QList<RemoteProject> remote;
    QList<CannotOpen> broken;
    QList<QPair<QString, QString>> hosts, offers;
    bool waits = false, wakes = true;
    QHash<QString, QList<AccessEntry>> accessList;
    QList<DraftInfo> draftList;
    bool windowOpen = false;
    bool shareOk = true, asideOk = true;
    EarlierSharing earlier;
    bool wanOn = false;
    WanInfo wan;
    collab::JoinCode inviteCode;
    QString inviteError;
    NetState net;
    QHash<QString, NetState> nets;
    QStringList calls;
};

} // namespace livesync
} // namespace qb
