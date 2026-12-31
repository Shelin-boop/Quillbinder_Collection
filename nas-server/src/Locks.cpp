#include "Locks.h"
#include "KeyFile.h"
#include "PagePassword.h"

#include "core/PathSafety.h"
#include "core/TestSwitches.h"
#include "core/collab/ServerKeys.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"

#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QMetaEnum>
#include <QSet>

#include <algorithm>
#include <utility>

#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>

using namespace qb;
using namespace qb::collab;
namespace sl = qb::collab::serverlocks;
namespace pk = qb::crypto::projectkeys;

namespace qbns {

namespace {
constexpr qint64 kKeysWantedMs = 60000;
constexpr int kMostDevices = 12; // (a project's marker names 16 keys at most: the server's, the project's own two, and these)

// The keys, and the texts while they are encrypted or decrypted, are in this process's memory: they must not get to the NAS's drive by way
// of its swap space, nor into the picture of a crashed program. The first needs a right that a container has only when its compose file
// says so (ulimits: memlock); without it, only the pages that the encryption libraries lock themselves stay where they are.
bool keepMemoryOffTheDrive()
{
    static const bool kept = [] {
        ::prctl(PR_SET_DUMPABLE, 0);
        rlimit l{};
        return ::getrlimit(RLIMIT_MEMLOCK, &l) == 0 && l.rlim_cur == RLIM_INFINITY && ::mlockall(MCL_CURRENT | MCL_FUTURE | MCL_ONFAULT) == 0;
    }();
    return kept;
}

LockBox::Owner ownerOf(const QJsonObject &o)
{
    LockBox::Owner w;
    w.fingerprint = o.value(QStringLiteral("fingerprint")).toString();
    w.name = o.value(QStringLiteral("name")).toString().left(200);
    w.publicKey = o.value(QStringLiteral("publicKey")).toString().toLatin1();
    // (taken only when the key is the one it is said to be)
    crypto::KeyRing ring;
    if (w.publicKey.size() > 64 * 1024 || !ring.importKeys(w.publicKey).imported.contains(w.fingerprint))
        return {};
    return w;
}
} // namespace

Locks::Locks(NasServer *server, const Config &config, QObject *parent)
    : QObject(parent), m_server(server), m_cfg(config), m_folder(server->config().data + QStringLiteral("/encrypted")), m_box(m_folder + QStringLiteral("/locks.json")),
      m_tokenLink(config.token)
{
    m_look.setInterval(m_cfg.lookMs);
    connect(&m_look, &QTimer::timeout, this, &Locks::look);
    connect(&m_tokenLink, &TokenLink::answered, this, &Locks::onToken);
    connect(&m_tokenLink, &TokenLink::asked, this, &Locks::onTokensAsked);
    connect(&m_tokenLink, &TokenLink::pairingChanged, this, &Locks::changed);
    connect(&m_tokenLink, &TokenLink::paired, this, [this](const Token &t) {
        const auto same = [&](const TokenView &v) { return v.token.publicKey == t.publicKey; };
        const auto it = std::find_if(m_tokens.begin(), m_tokens.end(), same);
        TokenView &v = it != m_tokens.end() ? *it : m_tokens.emplaceBack();
        v.token = t; // (with a new common key when it was paired before)
        v.isNew = true;
        v.off = false;
        if (!v.isLock)
            v.state = TokenState::There;
        v.seen = QDateTime::currentDateTime();
        m_pairedNow = t.name();
        emit logged(QStringLiteral("The token %1 at %2 was paired.").arg(t.name(), t.address));
        emit changed();
    });
    m_tokenGone.setSingleShot(true);
    m_tokenGone.setInterval(m_cfg.goneMs);
    connect(&m_tokenGone, &QTimer::timeout, this, [this] {
        if (m_state == State::Open && !m_byEmergency)
            close(QStringLiteral("the token is gone"));
    });
    connect(&m_place, &KeyPlace::done, this, &Locks::onFile);
    m_gone.setSingleShot(true);
    m_gone.setInterval(m_cfg.goneMs);
    connect(&m_gone, &QTimer::timeout, this, [this] {
        if (m_state == State::Open && !m_byEmergency)
            close(QStringLiteral("the key file is gone"));
    });
    m_emergencyEnd.setSingleShot(true);
    m_emergencyEnd.setInterval(m_cfg.askMs);
    connect(&m_emergencyEnd, &QTimer::timeout, this, &Locks::stopEmergency);
    m_again.setSingleShot(true);
    m_again.setInterval(m_cfg.lookMs);
    connect(&m_again, &QTimer::timeout, this, &Locks::tryToOpen);
    connect(&m_setUpPlace, &KeyPlace::done, this, [this](KeyPlace::Result r, const QByteArray &content) {
        if (m_setUp != SetUpResult::Running)
            return;
        m_setUpFile = stateOf(r);
        if (r != KeyPlace::Result::Read)
            return endSetUp(SetUpResult::FileNotRead);
        const QByteArray secret = LockBox::secretOfKeyFile(content);
        if (secret.isEmpty())
            return endSetUp(SetUpResult::OtherFile);
        setUpWith(secret);
    });
    m_changeEnd.setSingleShot(true);
    m_changeEnd.setInterval(m_cfg.askMs);
    connect(&m_changeEnd, &QTimer::timeout, this, [this] {
        if (m_setUp != SetUpResult::Asking)
            return;
        emit logged(QStringLiteral("Nobody answered the question whether the locks may be changed. They stay as they are."));
        endSetUp(SetUpResult::NoAnswer);
    });
}

Locks::~Locks()
{
    m_vault.reset();
    forget();
}

bool Locks::isMemoryKept() { return keepMemoryOffTheDrive(); }

// From the start on where there are locks, and before new ones are made: a share of the secret can wait here for hours until the other lock is
// open, too. (Not for a server without locks: its memory may go to the swap space like any other program's.)
void Locks::keepMemory()
{
    if (std::exchange(m_memoryAsked, true))
        return;
    emit logged(keepMemoryOffTheDrive()
                    ? QStringLiteral("The server's memory with the keys is never written to a drive.")
                    : QStringLiteral("The NAS may write parts of the server's memory to a drive (swap). To rule that out, add the lines \"ulimits\" of the current compose text "
                                     "to yours."));
}

bool Locks::hasProjects() const
{
    return !QDir(m_folder + QStringLiteral("/projects")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).isEmpty();
}

void Locks::setState(State s)
{
    m_state = s;
    emit changed();
}

void Locks::start()
{
    Service *s = m_server->service();
    s->setVaultAsk([this](const QString &device) { return askOf(device); });
    connect(s, &Service::vaultAnswered, this, &Locks::onAnswer);
    // a device was let in or let go, or is somewhere else now
    const auto devices = [this] {
        if (m_state == State::Open)
            takeDevices();
    };
    connect(s->peers(), &net::PeerStore::changed, this, devices, Qt::QueuedConnection);
    connect(s, &Service::projectListAsked, this, devices, Qt::QueuedConnection);
    switch (m_box.load()) {
    case LockBox::State::Missing:
        setState(hasProjects() ? State::Lost : State::NotSetUp);
        break;
    case LockBox::State::Damaged:
        keepMemory();
        setState(State::Lost);
        break;
    case LockBox::State::Ok:
        keepMemory();
        m_nonce = QString::fromLatin1(randomBytes(16).toHex());
        setState(State::Closed);
        emit logged(QStringLiteral("The locks of the encrypted projects are closed. The server looks for: %1.").arg(m_box.kinds().join(QStringLiteral(", "))));
        takeTokensOfBox();
        if (m_box.has(LockBox::kFile) || m_box.has(LockBox::kToken)) {
            m_look.start();
            look();
        }
        break;
    }
    if (m_state == State::Lost)
        emit logged(QStringLiteral("The file %1 with the locks of the encrypted projects is gone or damaged. The projects stay as they are and are not opened. Put the file back "
                                   "from a copy of the data folder.").arg(m_box.path()));
    askNow();
}

// ---------------------------------------------------------------- the devices

void Locks::askNow()
{
    if (!m_ending && m_server->service() && m_server->service()->isRunning())
        m_server->service()->fetchRemoteProjects();
}

// With which key the locks allow this device. An entry without a device (LockBox::Allowed) stands for every device that has its key.
std::optional<LockBox::Allowed> Locks::allowedAs(const QString &device) const
{
    const QList<LockBox::Allowed> l = m_box.allowed();
    for (const LockBox::Allowed &a : l)
        if (a.device == device)
            return a;
    const auto told = m_keysOf.constFind(device);
    for (const LockBox::Allowed &a : l)
        if (a.device.isEmpty() && (told == m_keysOf.constEnd() || told->writer.fingerprint == a.writer.fingerprint))
            return a;
    return std::nullopt;
}

// (locks of 0.112.1 know the writer's key of a device that has one of its own by now)
bool Locks::sameKey(const LockBox::Allowed &a, const Keys &k)
{
    if (!a.own.fingerprint.isEmpty() && !k.own.fingerprint.isEmpty())
        return a.own.fingerprint == k.own.fingerprint;
    return !a.writer.fingerprint.isEmpty() && a.writer.fingerprint == k.writer.fingerprint;
}

NasServer::Tick Locks::tickOf(const QString &device) const
{
    if (!m_box.namesDevices() || m_box.allows(device)) // (locks of 0.112.0: every device of this server)
        return NasServer::Tick::Yes;
    const std::optional<LockBox::Allowed> as = allowedAs(device);
    if (as && !m_keysOf.contains(device)) // (the locks know a key and not whose it is, and this device has not told its key yet)
        return NasServer::Tick::Unknown;
    return as ? NasServer::Tick::Yes : NasServer::Tick::No;
}

// 0.113.0: a device that has a key of its own comes in without a tick (which projects are for it: NasServer::letIntoProjects)
bool Locks::mayCome(const QString &device) const
{
    if (tickOf(device) == NasServer::Tick::Yes)
        return true;
    if (const auto k = m_keysOf.constFind(device); k != m_keysOf.constEnd())
        return !k->own.fingerprint.isEmpty();
    // (one that has not told its key since the start stays in)
    const QList<net::PeerRecord> in = m_vault->service()->peers()->peers();
    return std::any_of(in.begin(), in.end(), [&](const net::PeerRecord &r) { return r.deviceId() == device; });
}

void Locks::takeDevices()
{
    if (m_vault && m_vault->takeDevicesOf(*m_server, [this](const QString &d) { return mayCome(d); }))
        askNow(); // (a device that is new there learns of the other name)
}

// the server for the encrypted projects learns which devices may come in, and which keys may read
void Locks::tellVault()
{
    if (!m_vault || m_state == State::Closing)
        return;
    QList<Service::Reader> readers;
    for (const LockBox::Allowed &a : m_box.allowed())
        readers.append({a.name.isEmpty() ? a.reads().name : a.name, a.reads().fingerprint, a.reads().publicKey, a.device});
    // (locks of 0.112.0: nobody was chosen, so nothing is encrypted to more keys than before)
    m_vault->setReaders(m_box.namesDevices() ? readers : QList<Service::Reader>());
    takeDevices();
}

QJsonObject Locks::askOf(const QString &device)
{
    QJsonObject o;
    if (m_ending)
        return o;
    QJsonArray asks;
    const std::optional<LockBox::Allowed> as = allowedAs(device);
    if (m_state == State::Closed && m_box.has(LockBox::kDevices) && !isThere(LockBox::kDevices) && as)
        asks.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("open")}, {QStringLiteral("id"), m_box.id()}, {QStringLiteral("nonce"), m_nonce},
                                {QStringLiteral("writer"), as->key().fingerprint}, {QStringLiteral("message"), QString::fromLatin1(m_box.messageForDevices())}});
    if (m_state == State::Closed && isEmergencyAsked()) {
        // (every device, also one that was not allowed: it may be a new one that got the writer's keys. The writer is asked there, and without one of
        // the keys it can give nothing)
        // (a question names two keys. A device that has neither of them is asked for those of the next allowed device the next time)
        QList<LockBox::Allowed> l = m_box.allowed();
        if (as)
            l.prepend(*as);
        const LockBox::Allowed a = l.at(m_emergencyTry.value(device) % l.size());
        asks.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("emergency")}, {QStringLiteral("id"), m_box.id()}, {QStringLiteral("nonce"), m_emergency},
                                {QStringLiteral("writer"), a.key().fingerprint}, {QStringLiteral("recovery"), a.recovery.fingerprint},
                                {QStringLiteral("message"), QString::fromLatin1(m_box.messageForEmergency())}});
    }
    // 0.115.0: may the locks be changed? Only a device that they allow is asked, for the key with which they allow it
    if (m_state == State::Open && m_setUp == SetUpResult::Asking && as)
        asks.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("change")}, {QStringLiteral("id"), m_box.id()}, {QStringLiteral("nonce"), m_change.nonce},
                                {QStringLiteral("writer"), as->key().fingerprint}, {QStringLiteral("recovery"), as->own.fingerprint.isEmpty() ? as->recovery.fingerprint : QString()},
                                {QStringLiteral("message"), QString::fromLatin1(m_change.message)}, {QStringLiteral("what"), m_change.what.toJson()}});
    // (0.113.0: which device has a key of its own is asked once, while the locks are open)
    const bool unclear = !m_keysOf.contains(device) && (m_state == State::Open || (m_state != State::NotSetUp && as && as->device.isEmpty()));
    if (unclear || (m_keysWanted.isValid() && m_keysWanted.elapsed() < kKeysWantedMs))
        asks.append(QJsonObject{{QStringLiteral("kind"), QStringLiteral("keys")}});
    if (m_state == State::NotSetUp && asks.isEmpty() && m_setAside.isEmpty()) // (when they were set aside, the devices learn that nothing is open any more)
        return o;
    if (!asks.isEmpty())
        o.insert(QStringLiteral("asks"), asks);
    o.insert(QStringLiteral("open"), m_state == State::Open);
    if (m_state == State::Open)
        o.insert(QStringLiteral("ticked"), tickOf(device) != NasServer::Tick::No);
    if (m_state != State::Open || !m_vault || !m_vault->service())
        return o;
    // the other name, and this device's half of the pairing with it
    const Service *v = m_vault->service();
    for (const net::PeerRecord &r : v->peers()->peers())
        if (r.deviceId() == device && !r.server) {
            sl::VaultPeer p;
            p.publicKey = v->identity()->publicKeyDer();
            p.name = m_vault->config().name;
            p.port = v->port();
            p.announce = r.myKey;
            p.mine = r.discoveryKey;
            p.key = m_serverKey;
            o.insert(QStringLiteral("peer"), p.toJson());
        }
    return o;
}

void Locks::onAnswer(const QString &device, const QJsonObject &answer)
{
    bool news = false, keysCame = false;
    // (0.115.0: the page says of a device with an earlier version that it cannot be asked)
    const bool first = !m_answered.contains(device), knew = m_knowsChange.contains(device);
    m_answered.insert(device);
    if (answer.value(QStringLiteral("knowsAsks")).toArray().contains(QLatin1String("change")))
        m_knowsChange.insert(device);
    else
        m_knowsChange.remove(device);
    if (m_setUp == SetUpResult::Asking && (first || knew != m_knowsChange.contains(device)))
        news = true;
    std::optional<bool> mayChange; // (what it says to it, when this is over)
    // (0.113.0: it has another key of its own than the one it told)
    if (const QString own = answer.value(QStringLiteral("deviceKey")).toString().left(64);
        !own.isEmpty() && m_keysOf.contains(device) && m_keysOf.value(device).own.fingerprint != own && m_otherKey.value(device) != own) {
        m_otherKey.insert(device, own);
        m_keysOf.remove(device);
        QMetaObject::invokeMethod(this, &Locks::askNow, Qt::QueuedConnection);
    }
    for (const QJsonValue &v : answer.value(QStringLiteral("answers")).toArray()) {
        const QJsonObject a = v.toObject();
        const QString kind = a.value(QStringLiteral("kind")).toString(), nonce = a.value(QStringLiteral("nonce")).toString(), state = a.value(QStringLiteral("state")).toString();
        QByteArray secret = QByteArray::fromBase64(a.value(QStringLiteral("secret")).toString().toLatin1());
        if (kind == QLatin1String("keys")) {
            const QJsonObject k = a.value(QStringLiteral("keys")).toObject();
            Keys keys;
            keys.writer = ownerOf(k.value(QStringLiteral("writer")).toObject());
            keys.recovery = ownerOf(k.value(QStringLiteral("recovery")).toObject());
            if (keys.writer.fingerprint.isEmpty() || keys.recovery.fingerprint.isEmpty() || keys.writer.fingerprint == keys.recovery.fingerprint)
                keys = Keys();
            keys.own = ownerOf(k.value(QStringLiteral("device")).toObject());
            m_keysOf.insert(device, keys);
            news = keysCame = true;
        } else if (kind == QLatin1String("open") && nonce == m_nonce && m_state == State::Closed && allowedAs(device)) {
            m_said.insert(device, state);
            news = true;
            if (state == QLatin1String("given") && m_box.fits(LockBox::kDevices, secret)) {
                m_shares.insert(QLatin1String(LockBox::kDevices), secret);
                emit logged(QStringLiteral("The lock \"devices\" is open."));
                tryToOpen();
            }
        } else if (kind == QLatin1String("change") && m_setUp == SetUpResult::Asking && nonce == m_change.nonce && m_state == State::Open && allowedAs(device)) {
            m_change.said.insert(device, state);
            news = true;
            if (state == QLatin1String("given") && sameBytes(secret, m_change.secret))
                mayChange = true;
            else if (state == QLatin1String("refused"))
                mayChange = false;
        } else if (kind == QLatin1String("emergency") && isEmergencyAsked() && nonce == m_emergency && m_state == State::Closed) {
            m_saidEmergency.insert(device, state);
            news = true;
            if (state == QLatin1String("nokey") && ++m_emergencyTry[device] <= m_box.allowed().size())
                askNow();
            if (state == QLatin1String("given"))
                if (const std::optional<LockBox::Secrets> s = m_box.openWithKey(secret)) {
                    QString why;
                    m_byEmergency = true;
                    stopEmergency();
                    if (open(*s, &why)) {
                        m_server->addNotice(NasServer::tr("The encrypted projects were opened by an Emergency Opening. The locks count again when the server starts the next time."));
                    } else {
                        m_byEmergency = false;
                        emit logged(QStringLiteral("The encrypted projects could not be opened: %1").arg(why));
                    }
                }
        }
        crypto::wipe(secret);
    }
    if (keysCame && m_state == State::Open)
        takeDevices();
    if (news)
        emit changed();
    if (!mayChange)
        return;
    QString name = device;
    for (const net::PeerRecord &r : m_server->service()->peers()->peers())
        if (r.deviceId() == device)
            name = r.name;
    if (*mayChange) {
        emit logged(QStringLiteral("The change of the locks was allowed on \"%1\".").arg(name));
        const QByteArray fileSecret = m_choice.fileSecret;
        finishSetUp(fileSecret);
    } else {
        m_refusedBy = name;
        emit logged(QStringLiteral("The change of the locks was refused on \"%1\". They stay as they are.").arg(name));
        m_server->addNotice(NasServer::tr("Somebody wanted to change the locks of the encrypted projects on this page, and \"%1\" said no. The locks are as they were. If it was not you, somebody "
                                          "knows the password of this page: set another one.").arg(name));
        endSetUp(SetUpResult::Refused);
    }
}

QList<QPair<QString, QString>> Locks::deviceStates(bool emergency) const
{
    QList<QPair<QString, QString>> l;
    const QHash<QString, QString> &said = emergency ? m_saidEmergency : m_said;
    for (const net::PeerRecord &r : m_server->service()->peers()->peers())
        if (said.contains(r.deviceId()))
            l.append({r.name, said.value(r.deviceId())});
    return l;
}

void Locks::askForEmergency()
{
    if (m_state != State::Closed || m_ending)
        return;
    m_emergency = QString::fromLatin1(randomBytes(16).toHex());
    m_saidEmergency.clear();
    m_emergencyTry.clear();
    m_emergencyEnd.start();
    emit logged(QStringLiteral("An Emergency Opening was asked for on the setup page."));
    askNow();
    emit changed();
}

void Locks::stopEmergency()
{
    m_emergency.clear();
    m_saidEmergency.clear();
    m_emergencyEnd.stop();
    emit changed();
}

void Locks::askForKeys()
{
    const bool first = !m_keysWanted.isValid() || m_keysWanted.elapsed() >= kKeysWantedMs;
    m_keysWanted.start();
    if (first)
        askNow();
}

QList<Locks::Device> Locks::devices() const
{
    QList<Device> l;
    // (locks that can be changed: those that are open, not those that are lost)
    const QList<LockBox::Allowed> now = m_state == State::Open ? m_box.allowed() : QList<LockBox::Allowed>();
    QSet<QString> told;
    for (const net::PeerRecord &r : m_server->service()->peers()->peers()) {
        if (r.legacy || r.server)
            continue;
        const QString id = r.deviceId();
        Device d;
        d.id = id;
        d.name = r.name;
        const auto k = m_keysOf.constFind(id);
        if (k != m_keysOf.constEnd()) {
            d.writer = k->writer;
            d.recovery = k->recovery;
            d.own = k->own;
            d.keyless = !d.canBeAllowed();
        }
        for (const LockBox::Allowed &a : now) {
            const bool same = sameKey(a, {d.writer, d.recovery, d.own});
            if (a.device != id && !(a.device.isEmpty() && same))
                continue;
            d.allowed = true;
            d.newKey = d.canBeAllowed() && !same;
            if (!d.canBeAllowed()) { // (it is not connected now, or it has lost its key: the locks know it)
                d.writer = a.writer;
                d.recovery = a.recovery;
                d.own = a.own;
            }
            break;
        }
        told.insert(d.writer.fingerprint);
        l << d;
    }
    for (const LockBox::Allowed &a : now)
        if (a.device.isEmpty() && !told.contains(a.writer.fingerprint))
            l.append({QStringLiteral("key-") + a.writer.fingerprint, QString(), a.writer, a.recovery, a.own, true, false, false});
    return l;
}

QStringList Locks::namesOf(const LockBox::Allowed &a) const
{
    if (!a.name.isEmpty())
        return {a.name};
    QStringList l;
    for (const net::PeerRecord &r : m_server->service()->peers()->peers())
        if (const auto k = m_keysOf.constFind(r.deviceId()); k != m_keysOf.constEnd() && k->writer.fingerprint == a.writer.fingerprint)
            l << r.name;
    return l;
}

QStringList Locks::removedButAllowed() const
{
    QStringList l;
    if (m_state != State::Open)
        return l;
    const QList<net::PeerRecord> there = m_server->service()->peers()->peers();
    for (const LockBox::Allowed &a : m_box.allowed())
        if (!a.device.isEmpty() && std::none_of(there.begin(), there.end(), [&](const net::PeerRecord &r) { return r.deviceId() == a.device; }))
            l << a.name;
    return l;
}

// ---------------------------------------------------------------- the key file

Locks::FileState Locks::stateOf(KeyPlace::Result r)
{
    switch (r) {
    case KeyPlace::Result::Read: return FileState::There;
    case KeyPlace::Result::NoAddress: return FileState::NoAddress;
    case KeyPlace::Result::NotAtHome: return FileState::NotAtHome;
    case KeyPlace::Result::NotReached: return FileState::NotReached;
    case KeyPlace::Result::NotLetIn: return FileState::NotLetIn;
    case KeyPlace::Result::NoFile: return FileState::NoFile;
    case KeyPlace::Result::Failed: break;
    }
    return FileState::Failed;
}

void Locks::look()
{
    lookForFile();
    lookForToken();
}

void Locks::lookForFile()
{
    if (!m_ending && (m_state == State::Closed || m_state == State::Open) && m_box.has(LockBox::kFile) && !m_place.isReading())
        m_place.read(m_box.place());
}

void Locks::onFile(KeyPlace::Result r, const QByteArray &content)
{
    if (m_ending || !m_box.has(LockBox::kFile))
        return;
    const FileState before = m_fileState;
    m_fileState = stateOf(r);
    QByteArray share;
    if (r == KeyPlace::Result::Read) {
        QByteArray secret = LockBox::secretOfKeyFile(content);
        share = m_box.shareOfFile(secret);
        crypto::wipe(secret);
        if (share.isEmpty())
            m_fileState = FileState::OtherFile;
    }
    if (share.isEmpty()) {
        if (m_state != State::Open)
            m_shares.remove(QLatin1String(LockBox::kFile));
        else if (!m_gone.isActive())
            m_gone.start();
        if (before != m_fileState)
            emit logged(QStringLiteral("The key file is not there (%1).").arg(QMetaEnum::fromType<KeyPlace::Result>().valueToKey(int(r))));
    } else {
        m_gone.stop();
        m_fileSeenAt = QDateTime::currentDateTime();
        m_shares.insert(QLatin1String(LockBox::kFile), share);
        if (before != m_fileState)
            emit logged(QStringLiteral("The lock \"file\" is open."));
        tryToOpen();
    }
    if (before != m_fileState)
        emit changed();
}

// ---------------------------------------------------------------- the token

namespace {
enum Round { Looks = 1, SetsUp = 2 };
}

void Locks::takeTokensOfBox()
{
    m_tokens.clear();
    for (const TokenLink::Ask &a : m_box.tokens())
        m_tokens.append({a.token, TokenState::NotLooked, QDateTime(), true, false, false});
}

void Locks::lookForToken()
{
    if (m_ending || (m_state != State::Closed && m_state != State::Open) || !m_box.has(LockBox::kToken) || m_tokenLink.isAsking())
        return;
    QList<TokenLink::Ask> l = m_box.tokens();
    for (TokenLink::Ask &a : l)
        for (const TokenView &v : std::as_const(m_tokens))
            if (v.token.publicKey == a.token.publicKey)
                a.token = v.token; // (with the address where it was the last time, and the key of the last pairing)
    m_tokenAnswered = false;
    m_tokenLink.ask(Looks, l);
}

void Locks::onToken(int tag, const QByteArray &id, const QByteArray &shared, const QString &address)
{
    if (m_ending)
        return;
    const auto it = std::find_if(m_tokens.begin(), m_tokens.end(), [&](const TokenView &v) { return v.token.id() == id; });
    if (tag == SetsUp) {
        if (m_setUp == SetUpResult::Running && it != m_tokens.end() && m_setUpExpects.value(id) == shared) {
            m_tokenAnswered = true;
            it->token.address = address;
            for (Token &t : m_choice.tokens)
                if (t.id() == id)
                    t.address = address;
        }
        return;
    }
    const TokenState before = tokenState();
    const QByteArray share = m_box.shareOfToken(id, shared);
    if (it != m_tokens.end()) {
        it->state = share.isEmpty() ? TokenState::Other : TokenState::There;
        if (!share.isEmpty()) {
            it->token.address = address;
            it->seen = QDateTime::currentDateTime();
        }
    }
    if (!share.isEmpty()) {
        m_tokenAnswered = true;
        m_tokenGone.stop();
        m_shares.insert(QLatin1String(LockBox::kToken), share);
        if (before != TokenState::There)
            emit logged(QStringLiteral("The lock \"token\" is open."));
        tryToOpen();
    }
    if (before != tokenState())
        emit changed();
}

void Locks::onTokensAsked(int tag)
{
    if (m_ending)
        return;
    if (tag == SetsUp) {
        for (QByteArray &s : m_setUpExpects)
            crypto::wipe(s);
        m_setUpExpects.clear();
        if (m_setUp == SetUpResult::Running)
            m_tokenAnswered ? readFileForSetUp() : endSetUp(SetUpResult::TokenNotThere);
        return;
    }
    const TokenState before = tokenState();
    const QDateTime now = QDateTime::currentDateTime();
    for (TokenView &v : m_tokens)
        if (v.isLock && v.state != TokenState::Other && (!v.seen.isValid() || v.seen.msecsTo(now) > m_cfg.token.askMs + 1000))
            v.state = TokenState::NotThere;
    if (!m_tokenAnswered) {
        if (m_state != State::Open)
            m_shares.remove(QLatin1String(LockBox::kToken));
        else if (!m_tokenGone.isActive())
            m_tokenGone.start();
        if (before != tokenState())
            emit logged(QStringLiteral("No token answers."));
    }
    if (before != tokenState())
        emit changed();
}

Locks::TokenState Locks::tokenState() const
{
    TokenState s = TokenState::NotLooked;
    for (const TokenView &v : m_tokens) {
        if (!v.isLock)
            continue;
        if (v.state == TokenState::There)
            return v.state;
        if (s != TokenState::Other)
            s = v.state;
    }
    return s;
}

QDateTime Locks::tokenSeen() const
{
    QDateTime at;
    for (const TokenView &v : m_tokens)
        if (v.isLock && v.seen.isValid() && (!at.isValid() || v.seen > at))
            at = v.seen;
    return at;
}

void Locks::pairToken(const QString &address)
{
    if (m_ending || m_state == State::Closed || m_state == State::Closing)
        return;
    m_pairedNow.clear();
    stopChange(); // (another token: other locks than those that were asked about)
    if (m_setUp != SetUpResult::Running) // (what the last try brought is not said any more)
        m_setUp = SetUpResult::None;
    // (by this the token knows its server again; nothing hangs on it)
    m_tokenLink.pair(QByteArray::fromHex(m_server->service()->identity()->deviceId().toLatin1()), address);
}

void Locks::takeOff(const QString &tokenName, bool off)
{
    m_tokens.removeIf([&](const TokenView &v) { return off && !v.isLock && v.token.name() == tokenName; });
    for (TokenView &v : m_tokens)
        if (v.token.name() == tokenName)
            v.off = off;
    m_pairedNow.clear();
    stopChange();
    if (m_setUp != SetUpResult::Running)
        m_setUp = SetUpResult::None;
    m_tokenLink.stopPairing();
    emit changed();
}

// ---------------------------------------------------------------- opening and closing

void Locks::tryToOpen()
{
    if (m_state != State::Closed || m_ending)
        return;
    const std::optional<LockBox::Secrets> s = m_box.open(m_shares);
    if (!s) {
        if (m_box.isListChanged() && !std::exchange(m_saidChanged, true))
            emit logged(QStringLiteral("The locks fit, but the list of the allowed devices in %1 is not the one that you set up on the page: somebody has changed the file. The encrypted "
                                       "projects stay closed. Put the file back from a copy of the data folder.").arg(m_box.path()));
        return;
    }
    QString why;
    if (open(*s, &why))
        return;
    emit logged(QStringLiteral("The encrypted projects could not be opened: %1").arg(why));
    m_again.start();
}

bool Locks::open(const LockBox::Secrets &secrets, QString *why)
{
    if (static bool once = QB_TEST_ENV_SET("QB_TEST_NAS_VAULT_FAILS"); std::exchange(once, false)) {
        *why = QStringLiteral("a test's switch");
        return false;
    }
    {
        std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
        crypto::KeyRing &ring = crypto::KeyRing::device();
        const crypto::Error e = ring.hasSecret(secrets.fingerprint) ? ring.unlock(secrets.fingerprint, secrets.passphrase) : crypto::Error::UnknownKey;
        if (e != crypto::Error::None) {
            *why = QStringLiteral("the server's key %1: %2").arg(secrets.fingerprint, crypto::errorText(e));
            return false;
        }
        m_serverKey.fingerprint = secrets.fingerprint;
        m_serverKey.publicKey = ring.exportPublicKey(secrets.fingerprint);
    }
    pk::setDeviceKey(secrets.fingerprint); // (0.113.0: with it the server opens the projects that have keys of their own)
    m_keys = crypto::KeyStore::memory();
    m_keys->write(net::DeviceIdentity::keyEntry(), secrets.deviceKey);
    NasServer::Config c = m_server->config();
    c.data = m_folder;
    c.vault = true;
    c.keys = m_keys.get();
    c.discovery = false;
    c.port = m_cfg.port;
    c.name = NasServer::cleanName(m_server->config().name + QLatin1Char(' ') + m_box.addition());
    m_vault = std::make_unique<NasServer>(c);
    connect(m_vault.get(), &NasServer::logged, this, &Locks::logged);
    connect(m_vault.get(), &NasServer::noticed, m_server, &NasServer::addNotice);
    connect(m_vault.get(), &NasServer::ended, this, &Locks::onVaultEnded, Qt::QueuedConnection);
    if (!m_vault->start(why)) {
        m_vault.reset();
        forget();
        return false;
    }
    m_serverKey = serverkeys::make(*m_vault->service()->identity(), c.name, secrets.fingerprint, m_serverKey.publicKey);
    m_secrets = secrets;
    m_said.clear();
    m_gone.stop();
    m_tokenGone.stop();
    m_state = State::Open;
    m_vault->setTicks([this](const QString &d) { return tickOf(d); });
    tellVault();
    setState(State::Open);
    emit logged(QStringLiteral("The encrypted projects are open (port %1).").arg(m_vault->service()->port()));
    askNow(); // (so that the devices learn of it now)
    return true;
}

void Locks::close(const QString &why)
{
    if (m_state != State::Open)
        return;
    emit logged(QStringLiteral("The encrypted projects are being closed: %1.").arg(why));
    m_gone.stop();
    m_tokenGone.stop();
    if (m_setUp == SetUpResult::Asking)
        endSetUp(SetUpResult::StillOpenOnly);
    setState(State::Closing);
    m_vault->shutDown();
}

void Locks::onVaultEnded()
{
    if (m_state != State::Closing)
        return;
    m_vault.reset();
    forget();
    m_byEmergency = false;
    for (const char *kind : {LockBox::kFile, LockBox::kToken}) // (that of the devices stays: they are asked once after a start)
        m_shares.remove(QLatin1String(kind));
    m_nonce = QString::fromLatin1(randomBytes(16).toHex());
    emit logged(QStringLiteral("The encrypted projects are closed."));
    setState(State::Closed);
    if (m_ending) {
        for (QByteArray &s : m_shares)
            crypto::wipe(s);
        m_shares.clear();
        emit ended();
    } else if (m_startOver) {
        finishStartOver();
    } else {
        askNow();
    }
}

// the keys go out of the memory
void Locks::forget()
{
    if (!m_secrets.fingerprint.isEmpty() || !m_serverKey.fingerprint.isEmpty()) {
        std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
        crypto::KeyRing::device().lock(m_secrets.fingerprint.isEmpty() ? m_serverKey.fingerprint : m_secrets.fingerprint);
        pk::lockProjects();
        pk::setDeviceKey(QString());
    }
    m_secrets = LockBox::Secrets();
    m_serverKey = crypto::ServerKey();
    m_keys.reset();
}

void Locks::shutDown()
{
    if (m_ending)
        return;
    m_ending = true;
    m_look.stop();
    m_gone.stop();
    m_tokenGone.stop();
    m_tokenLink.stop();
    m_again.stop();
    m_emergencyEnd.stop();
    m_place.stop();
    m_setUpPlace.stop();
    if (m_state == State::Open)
        close(QStringLiteral("the server stops"));
    else if (m_state != State::Closing)
        QMetaObject::invokeMethod(this, &Locks::ended, Qt::QueuedConnection);
}

// ---------------------------------------------------------------- setting the locks up

void Locks::setUp(bool token, bool devices, bool file, const LockBox::Place &place, const QStringList &allowed, const QString &addition)
{
    if (m_setUp == SetUpResult::Running || m_startOver || m_ending)
        return;
    if (m_setUp == SetUpResult::Asking) // (other choices take the place of those that were asked about)
        stopChange();
    m_setUpProblem.clear();
    m_setUpAt = place;
    if (!token && !devices && !file)
        return endSetUp(SetUpResult::NoLock);
    if (m_state != State::Open && m_state != State::NotSetUp && m_state != State::Lost)
        return endSetUp(SetUpResult::StillOpenOnly);
    m_choice = LockBox::Choice();
    m_choice.devices = devices;
    m_choice.file = file;
    if (token)
        for (const TokenView &v : std::as_const(m_tokens))
            if (!v.off)
                m_choice.tokens.append(v.token);
    m_choice.place = place;
    m_choice.server = m_server->service()->identity()->deviceId();
    m_choice.addition = m_state == State::Open ? m_box.addition() : addition;
    for (const Device &d : this->devices())
        if (d.canBeAllowed() && allowed.contains(d.id) && m_choice.allowed.size() < kMostDevices)
            m_choice.allowed.append({d.name.isEmpty() ? QString() : d.id, d.name, d.writer, d.recovery, d.own});
    if (m_choice.allowed.isEmpty())
        return endSetUp(SetUpResult::NoKeys);
    if (token && m_choice.tokens.isEmpty())
        return endSetUp(SetUpResult::NoToken);
    m_tokenLink.stopPairing();
    keepMemory();
    m_setUp = SetUpResult::Running;
    emit changed();
    if (!token)
        return readFileForSetUp();
    // (a trial with a lock of its own: does the token bring what it has to bring?)
    QList<TokenLink::Ask> l;
    for (const Token &t : std::as_const(m_choice.tokens)) {
        const tokenwire::Lock trial = tokenwire::newLock(t);
        m_setUpExpects.insert(t.id(), trial.shared);
        l.append({t, trial.point});
    }
    m_tokenAnswered = false;
    m_tokenLink.ask(SetsUp, l);
}

void Locks::readFileForSetUp()
{
    if (!m_choice.file)
        return setUpWith(QByteArray());
    const KeyPlace::Parts p = KeyPlace::parse(m_choice.place.address);
    if (p.kind != KeyPlace::Parts::None)
        m_choice.place.address = p.address;
    m_setUpPlace.read(m_choice.place);
}

// ---- 0.115.0: a change of the locks needs a yes

void Locks::setUpWith(const QByteArray &fileSecret)
{
    m_choice.fileSecret = fileSecret;
    if (m_state == State::Open)
        askForChange();
    else
        finishSetUp(fileSecret);
}

void Locks::askForChange()
{
    const QList<net::PeerRecord> there = m_server->service()->peers()->peers();
    if (std::none_of(there.begin(), there.end(), [this](const net::PeerRecord &r) { return !r.legacy && !r.server && allowedAs(r.deviceId()); }))
        return endSetUp(SetUpResult::NobodyToAsk);
    Change c;
    c.nonce = QString::fromLatin1(randomBytes(16).toHex());
    c.secret = randomBytes(32);
    QString why;
    c.message = m_box.messageForChange(m_choice.server, c.secret, &why);
    if (c.message.isEmpty())
        return endSetUp(SetUpResult::Failed, why);
    if (!m_choice.tokens.isEmpty())
        c.what.locks << QLatin1String(LockBox::kToken);
    if (m_choice.devices)
        c.what.locks << QLatin1String(LockBox::kDevices);
    if (m_choice.file)
        c.what.locks << QLatin1String(LockBox::kFile);
    // (by the keys: a device that has a new one could not open the locks until now)
    const QList<LockBox::Allowed> now = m_box.allowed();
    const auto nameOf = [this](const LockBox::Allowed &a) {
        const QString name = namesOf(a).join(QStringLiteral(", ")).simplified();
        return name.isEmpty() ? a.key().name + QLatin1Char(' ') + a.key().fingerprint.left(16) : name;
    };
    const auto has = [](const QList<LockBox::Allowed> &l, const LockBox::Allowed &a) {
        return std::any_of(l.begin(), l.end(), [&](const LockBox::Allowed &x) { return sameKey(x, {a.writer, a.recovery, a.own}); });
    };
    for (const LockBox::Allowed &a : std::as_const(m_choice.allowed))
        (has(now, a) ? c.what.devices : c.what.added) << nameOf(a);
    for (const LockBox::Allowed &a : now)
        if (!has(m_choice.allowed, a))
            c.what.removed << nameOf(a);
    m_change = c;
    m_setUp = SetUpResult::Asking;
    m_changeEnd.start();
    emit logged(QStringLiteral("Other locks were chosen on the setup page. The server asks the allowed devices whether they may be changed."));
    emit changed();
    askNow();
}

void Locks::stopChange()
{
    if (m_setUp == SetUpResult::Asking)
        endSetUp(SetUpResult::None);
}

QList<QPair<QString, QString>> Locks::changeStates() const
{
    QList<QPair<QString, QString>> l;
    if (m_setUp != SetUpResult::Asking)
        return l;
    for (const net::PeerRecord &r : m_server->service()->peers()->peers()) {
        const QString id = r.deviceId();
        if (r.legacy || r.server || !allowedAs(id))
            continue;
        l.append({r.name, m_change.said.contains(id) ? m_change.said.value(id) : m_answered.contains(id) && !m_knowsChange.contains(id) ? QStringLiteral("old") : QString()});
    }
    return l;
}

// ---- 0.115.0: none of the allowed devices is left

void Locks::startOver()
{
    if (m_startOver || m_ending || m_setUp == SetUpResult::Running || (m_state != State::Open && m_state != State::Closed))
        return;
    stopChange();
    stopEmergency();
    m_startOver = true;
    emit logged(QStringLiteral("On the setup page it was asked to set the encrypted projects and their locks aside."));
    if (m_state == State::Open)
        close(QStringLiteral("they are set aside"));
    else
        finishStartOver();
}

void Locks::finishStartOver()
{
    m_startOver = false;
    QString why;
    if (!putAside(&why)) { // (everything is where it was, and the locks go on)
        m_server->addNotice(NasServer::tr("The encrypted projects could not be set aside: %1").arg(why));
        emit logged(QStringLiteral("The encrypted projects could not be set aside: %1").arg(why));
        askNow();
        look();
        emit changed();
        return;
    }
    m_look.stop();
    m_again.stop();
    m_place.stop();
    for (QByteArray &s : m_shares)
        crypto::wipe(s);
    m_shares.clear();
    m_said.clear();
    (void)m_box.load(); // (it is gone)
    takeTokensOfBox();
    m_fileState = FileState::NotLooked;
    m_setUp = SetUpResult::None;
    m_server->addNotice(NasServer::tr("The encrypted projects and their locks were set aside on this page. They are in the folder \"%1\" of the server's data folder, whole and still encrypted.").arg(m_setAside));
    setState(State::NotSetUp);
    askNow();
}

// Nothing of the encrypted projects that are here stays in the way of new locks, and nothing of them is deleted.
bool Locks::putAside(QString *why)
{
    if (!QFileInfo::exists(m_folder) || QDir(m_folder).isEmpty())
        return true;
    const QString aside = m_folder + QLatin1Char(' ') + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH-mm-ss"));
    if (!QDir().rename(m_folder, aside)) {
        *why = QStringLiteral("the folder %1 cannot be renamed").arg(m_folder);
        return false;
    }
    m_setAside = QFileInfo(aside).fileName();
    emit logged(QStringLiteral("The folder %1 of earlier locks was set aside as %2.").arg(m_folder, aside));
    return true;
}

void Locks::endSetUp(SetUpResult r, const QString &problem)
{
    crypto::wipe(m_choice.fileSecret);
    m_choice = LockBox::Choice();
    crypto::wipe(m_change.secret);
    const bool asked = !m_change.nonce.isEmpty();
    m_change = Change();
    m_changeEnd.stop();
    m_setUp = r;
    m_setUpProblem = problem;
    if (!problem.isEmpty())
        emit logged(QStringLiteral("The locks could not be set up: %1").arg(problem));
    emit changed();
    if (asked && r != SetUpResult::Done) // (the windows that still ask close)
        askNow();
}

void Locks::finishSetUp(const QByteArray &fileSecret)
{
    m_choice.fileSecret = fileSecret;
    const bool first = m_state != State::Open;
    if (first && m_state != State::NotSetUp && m_state != State::Lost) // (it was closed while the key file was read)
        return endSetUp(SetUpResult::StillOpenOnly);
    // (a device that was removed from the server while the question stood)
    const QList<net::PeerRecord> there = m_server->service()->peers()->peers();
    m_choice.allowed.removeIf([&](const LockBox::Allowed &a) {
        return !a.device.isEmpty() && std::none_of(there.begin(), there.end(), [&](const net::PeerRecord &r) { return r.deviceId() == a.device; });
    });
    if (m_choice.allowed.isEmpty())
        return endSetUp(SetUpResult::NoKeys);
    LockBox::Secrets secrets = m_secrets;
    QString why;
    if (first) {
        // Nothing of an earlier try stays, or a key that no lock box knows would lie there: the folder is set aside, never deleted.
        if (!putAside(&why))
            return endSetUp(SetUpResult::Failed, why);
        const QString livesync = m_folder + QStringLiteral("/livesync");
        if (!QDir().mkpath(livesync))
            return endSetUp(SetUpResult::Failed, QStringLiteral("the folder %1 cannot be made").arg(livesync));
        for (const QString &d : {m_folder, livesync})
            QFile::setPermissions(d, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        const std::unique_ptr<crypto::KeyStore> store = crypto::KeyStore::memory();
        if (!net::DeviceIdentity::loadOrCreate(livesync, *store, &why) || store->read(net::DeviceIdentity::keyEntry(), &secrets.deviceKey) != crypto::KeyStore::Status::Ok)
            return endSetUp(SetUpResult::Failed, why.isEmpty() ? QStringLiteral("no device key") : why);
        secrets.passphrase = randomBytes(32).toHex();
        std::lock_guard<std::recursive_mutex> g(crypto::deviceRingLock());
        crypto::KeyRing &ring = crypto::KeyRing::device();
        crypto::Error e = crypto::Error::None;
        secrets.fingerprint = ring.createKey(QStringLiteral("Quillbinder Server"), secrets.passphrase, &e);
        if (secrets.fingerprint.isEmpty())
            return endSetUp(SetUpResult::Failed, crypto::errorText(e));
        ring.lock(secrets.fingerprint);
        if (!ring.save(crypto::KeyRing::deviceDir(), &why))
            return endSetUp(SetUpResult::Failed, why);
    }
    QHash<QString, QByteArray> shares;
    if (!m_box.make(m_choice, secrets, &shares, &why))
        return endSetUp(SetUpResult::Failed, why);
    m_shares = shares;
    m_byEmergency = false;
    m_gone.stop();
    m_tokenGone.stop();
    m_fileState = m_choice.file ? FileState::There : FileState::NotLooked;
    if (m_choice.file)
        m_fileSeenAt = QDateTime::currentDateTime();
    const QHash<QByteArray, QDateTime> seen = [&] {
        QHash<QByteArray, QDateTime> h;
        for (const TokenView &v : std::as_const(m_tokens))
            h.insert(v.token.publicKey, v.seen);
        return h;
    }();
    takeTokensOfBox();
    for (TokenView &v : m_tokens)
        v.seen = seen.value(v.token.publicKey);
    m_pairedNow.clear();
    if (m_choice.file || !m_choice.tokens.isEmpty())
        m_look.start();
    else
        m_look.stop();
    QStringList names;
    for (const LockBox::Allowed &a : m_box.allowed())
        names << (a.name.isEmpty() ? a.key().fingerprint.left(16) : a.name);
    emit logged(QStringLiteral("The locks of the encrypted projects were set up: %1. Allowed devices: %2.").arg(m_box.kinds().join(QStringLiteral(", ")), names.join(QStringLiteral(", "))));
    if (first) {
        m_nonce = QString::fromLatin1(randomBytes(16).toHex());
        m_state = State::Closed;
        if (!open(secrets, &why)) {
            m_again.start(); // (the locks are there and open: it is tried again)
            return endSetUp(SetUpResult::Failed, why);
        }
    } else {
        tellVault();
        askNow(); // (a device that was allowed just now learns of the other name)
    }
    endSetUp(SetUpResult::Done);
    lookForToken(); // (which of them are there)
}

} // namespace qbns
