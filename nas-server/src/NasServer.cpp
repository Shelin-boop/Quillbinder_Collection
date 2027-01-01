#include "NasServer.h"

#include "core/OldVersion.h"
#include "core/PathSafety.h"
#include "core/SafeSave.h"
#include "core/collab/KeyAccess.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStorageInfo>
#include <QTemporaryFile>

#include <algorithm>
#include <sys/file.h>

using namespace qb::collab;
namespace oldversion = qb::oldversion;
namespace pathsafety = qb::pathsafety;

namespace qbns {

namespace {
QStringList pairedIds(const Service &s)
{
    QStringList l;
    for (const net::PeerRecord &r : s.peers()->peers())
        if (!r.legacy)
            l << r.deviceId();
    return l;
}
QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}
void forThisUserAlone(const QString &dir) { QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner); }
} // namespace

QString NasServer::cleanName(const QString &name)
{
    QString n;
    for (const QChar c : name)
        n += c.unicode() < 32 || c.unicode() == 127 ? QLatin1Char(' ') : c;
    n = n.simplified().left(60).trimmed();
    return n.isEmpty() ? QStringLiteral("Quillbinder Server") : n;
}

NasServer::NasServer(const Config &config, QObject *parent) : QObject(parent), m_cfg(config)
{
    m_cfg.data = QDir::cleanPath(QFileInfo(m_cfg.data).absoluteFilePath());
    m_cfg.backups = QDir::cleanPath(QFileInfo(m_cfg.backups).absoluteFilePath());
    m_cfg.name = cleanName(m_cfg.name);
    connect(&m_look, &QTimer::timeout, this, [this] { m_service->fetchRemoteProjects(); });
    connect(&m_leave, &QTimer::timeout, this, &NasServer::leaveWhereNotWanted);
    connect(&m_end, &QTimer::timeout, this, &NasServer::finishShutDown);
}

NasServer::~NasServer()
{
    if (m_service)
        m_service->stop();
}

bool NasServer::isMounted(const QString &path, const QByteArray &mountInfo)
{
    // "36 35 98:0 /mnt1 /mnt2 rw,noatime ...": the fifth field is the place; spaces and the like as \040
    for (const QByteArray &line : mountInfo.split('\n')) {
        const QList<QByteArray> f = line.split(' ');
        if (f.size() < 5)
            continue;
        QByteArray at = f.at(4);
        at.replace("\\040", " ").replace("\\011", "\t").replace("\\012", "\n").replace("\\134", "\\");
        if (QFile::decodeName(at) == path)
            return true;
    }
    return false;
}

NasServer::Space NasServer::spaceOf(const QString &folder)
{
    Space s;
    const QStorageInfo i(folder);
    if (i.isValid() && i.isReady()) {
        s.free = i.bytesAvailable();
        s.total = i.bytesTotal();
    }
    const QFileInfo fi(folder);
    s.writable = fi.isDir() && fi.isWritable() && !(i.isValid() && i.isReadOnly());
    return s;
}

// One server for one folder. The kernel gives the lock back when the process ends, however it ends.
bool NasServer::lockFolder(QString *error)
{
    m_lock.setFileName(m_cfg.data + QStringLiteral("/server.lock"));
    if (!m_lock.open(QIODevice::ReadWrite)) {
        *error = QStringLiteral("The folder %1 cannot be written (%2). The user this container runs as (PUID and PGID in the compose file) needs "
                                "the right to read and write it.").arg(m_cfg.data, m_lock.errorString());
        return false;
    }
    if (::flock(m_lock.handle(), LOCK_EX | LOCK_NB) != 0) {
        *error = QStringLiteral("Another Quillbinder Server uses the folder %1 already. Two servers must never share one folder.").arg(m_cfg.data);
        return false;
    }
    return true;
}

// The program's own lock files name the process that holds them. In a container that says nothing: every start has the same process id
// (so a lock that a crash left looks held by the new server itself), and a container that was made again has another host name (so the
// lock would never be given back). The server holds the lock of the whole folder now, so nobody else works in it: what lies there is
// left over. (Not in the backup folder: other devices may keep their backups there too.)
void NasServer::removeOldLocks()
{
    const QDir ls(m_cfg.data + QStringLiteral("/livesync"));
    for (const QString &f : ls.entryList({QStringLiteral("host-*.lock")}, QDir::Files | QDir::Hidden))
        QFile::remove(ls.filePath(f));
    QDirIterator it(m_cfg.data + QStringLiteral("/state"), {QStringLiteral("*.lock")}, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext())
        QFile::remove(it.next());
}

bool NasServer::start(QString *error)
{
    QString why;
    if (!error)
        error = &why;
    if (!QDir().mkpath(m_cfg.data)) {
        *error = QStringLiteral("The folder %1 is not there and cannot be made.").arg(m_cfg.data);
        return false;
    }
    if (QB_TEST_ENV_SET("QB_TEST_NAS_LEAVING_MS"))
        m_cfg.leavingMs = QB_TEST_ENV("QB_TEST_NAS_LEAVING_MS").toInt();
    if (!lockFolder(error))
        return false;
    const QString keys = m_cfg.data + QStringLiteral("/keys"), livesync = m_cfg.data + QStringLiteral("/livesync");
    for (const QString &d : {keys, livesync, m_cfg.data + QStringLiteral("/projects"), m_cfg.data + QStringLiteral("/state")})
        if (!QDir().mkpath(d)) {
            *error = QStringLiteral("The folder %1 cannot be made.").arg(d);
            return false;
        }
    forThisUserAlone(keys);
    forThisUserAlone(livesync);
    forThisUserAlone(m_cfg.data + QStringLiteral("/projects")); // (the writer's texts: other users of the NAS have no business there)
    forThisUserAlone(m_cfg.data + QStringLiteral("/state"));
    QDir().mkpath(m_cfg.data + QStringLiteral("/state/run")); // (Qt's runtime folder: main.cpp)
    forThisUserAlone(m_cfg.data + QStringLiteral("/state/run"));
    removeOldLocks();

    // A key that is gone is never replaced silently: every device would refuse the server without a word.
    const QString keyFile = keys + QStringLiteral("/device.key");
    if (!m_cfg.keys && !QFileInfo::exists(keyFile) && QFileInfo::exists(livesync + QStringLiteral("/device.json"))) {
        *error = QStringLiteral("The server's key, the file %1, is gone. Put it back from a copy of the data folder. If there is none, delete the "
                                "file %2: the server then begins with a new key, and every device has to be paired with it again.")
                     .arg(keyFile, livesync + QStringLiteral("/device.json"));
        return false;
    }
    if (!m_cfg.keys)
        m_keys = std::make_unique<KeyFile>(keyFile);
    m_id = net::DeviceIdentity::loadOrCreate(livesync, m_cfg.keys ? *m_cfg.keys : *m_keys, error);
    if (!m_id)
        return false;

    Service::Config c;
    c.dir = livesync;
    c.identity = m_id.get();
    c.deviceName = m_cfg.name;
    c.address = m_cfg.address;
    c.port = m_cfg.port;
    c.discovery = m_cfg.discovery;
    c.discoveryUdp = m_cfg.udp;
    c.localSocket = false;
    c.replicasDir = m_cfg.data + QStringLiteral("/projects");
    const QString backups = m_cfg.backups;
    const int keep = m_cfg.keepBackups;
    c.backupDir = [backups] { return backups; };
    c.backupKeep = [keep] { return keep; };
    c.server = true;
    c.keys = m_cfg.vault;
    if (m_cfg.vault) // (0.113.0: a device without a tick is not told of a project that is only for the ticked ones)
        c.mayOffer = [this](const QString &device, const QString &uuid) { return hasOwnKeys(uuid) || tickOf(device) == Tick::Yes; };
    m_service = std::make_unique<Service>(c);
    Service *s = m_service.get();
    connect(s, &Service::notice, this, &NasServer::note);
    connect(s, &Service::pairingCodeReady, this, [this](const QString &code, const QString &device, bool) {
        m_pairCode = code;
        m_pairDevice = device;
        m_answered = false;
    });
    connect(s, &Service::pairingFinished, this, &NasServer::onPairingFinished);
    connect(s, &Service::remoteProjectsChanged, this, &NasServer::takeOffered);
    connect(s, &Service::projectListAsked, this, [this] {
        if (m_ending)
            return;
        m_service->fetchRemoteProjects();
        keepPlaces();
    });
    // (later, when the service is done with what it does now)
    connect(s, &Service::projectsChanged, this, &NasServer::letIntoProjects, Qt::QueuedConnection);
    connect(s, &Service::projectChanged, this, &NasServer::letIntoProjects, Qt::QueuedConnection);
    if (m_cfg.vault)
        s->keyAccess()->setKeeper([this](const QString &uuid, const std::function<void(const QString &)> &done) { keepOldVersion(uuid, done); });
    if (m_cfg.vault) // (a project has been encrypted for a device that was allowed: now it may come in)
        connect(s, &Service::sealingChanged, this, [this](const QString &uuid) {
            if (!m_service->sealing(uuid).running)
                letIntoProjects();
        }, Qt::QueuedConnection);
    connect(s, &Service::projectsChanged, this, &NasServer::watchHosts, Qt::QueuedConnection);
    connect(s, &Service::projectChanged, this, &NasServer::watchHosts, Qt::QueuedConnection);
    // a paired device asks to join a project that it has no part in yet: whoever was let in may. (0.113.0: in a project with keys of its own that says
    // only that it may ask for access: one of the project's devices gives it, never the server)
    connect(s, &Service::accessAsked, this, [this](const QString &device, const QString &, const QString &uuid) {
        const QList<QPair<QString, QString>> offer = m_service->projectsToOffer(device);
        const QString one = !uuid.isEmpty() ? uuid : offer.isEmpty() ? QString() : offer.first().first;
        m_service->answerAccessAsk(device, one, one.isEmpty() ? Role::None : Role::Editor);
    }, Qt::QueuedConnection);
    if (!s->start(error)) {
        m_service.reset();
        return false;
    }
    const QStringList paired = pairedIds(*s);
    m_known = QSet<QString>(paired.begin(), paired.end());
    if (m_cfg.port && s->port() != m_cfg.port)
        emit logged(QStringLiteral("Port %1 is in use by another program: the server listens on port %2 until it is started again.")
                        .arg(m_cfg.port).arg(s->port()));
    watchHosts();
    // (0.112.0: where the devices were the last time: the locks of the encrypted projects need them soon after the start)
    const QJsonObject places = QJsonDocument::fromJson(readAll(placesFile())).object();
    for (const QString &d : paired)
        if (const QJsonArray at = places.value(d).toArray(); at.size() == 2)
            s->setPeerAddress(d, at.at(0).toString(), quint16(at.at(1).toInt()));
    const QJsonObject unread = QJsonDocument::fromJson(readAll(unreadFile())).object();
    for (auto it = unread.constBegin(); it != unread.constEnd(); ++it)
        for (const QJsonValue &d : it.value().toArray())
            m_unread[it.key()].insert(d.toString(), 0);
    if (!m_cfg.vault)
        for (const QJsonValue &d : QJsonDocument::fromJson(readAll(leavingFile())).array())
            if (paired.contains(d.toString()))
                m_leaving[d.toString()].start();
    m_look.start(m_cfg.lookMs);
    m_leave.start(2000);
    s->fetchRemoteProjects();
    letIntoProjects();
    return true;
}

QString NasServer::placesFile() const { return m_cfg.data + QStringLiteral("/livesync/places.json"); }

void NasServer::keepPlaces()
{
    // (0.112.1: a device that did not call since the start keeps its place; before, it was forgotten, and after the next start nobody asked it)
    const QByteArray before = readAll(placesFile());
    const QJsonObject last = QJsonDocument::fromJson(before).object();
    QJsonObject o;
    for (const QString &d : pairedIds(*m_service))
        if (const auto at = m_service->addressesOf(d); !at.isEmpty())
            o.insert(d, QJsonArray{at.first().first, int(at.first().second)});
        else if (last.contains(d))
            o.insert(d, last.value(d));
    const QByteArray now = QJsonDocument(o).toJson(QJsonDocument::Compact);
    if (!m_cfg.vault && now != before)
        qb::safesave::writeFile(placesFile(), now, nullptr);
}

void NasServer::note(const QString &text)
{
    if (m_cfg.vault) {
        emit noticed(text);
        return;
    }
    // (the same sentence again: only its time is new)
    m_notices.removeIf([&](const Notice &n) { return n.text == text; });
    m_notices.append({QDateTime::currentDateTime(), text});
    if (m_notices.size() > 20)
        m_notices.removeFirst();
    emit logged(text);
}

// A full NAS: the device that writes is told by Live Sync and keeps its change, but the writer looks for the reason here.
void NasServer::watchHosts()
{
    if (!m_service || !m_service->isRunning())
        return;
    for (const QString &uuid : m_service->projectUuids())
        if (HostSession *h = m_service->hostSession(uuid)) {
            connect(h, &HostSession::refused, this, &NasServer::onRefused, Qt::UniqueConnection);
            connect(h, &HostSession::committed, this, &NasServer::onCommitted, Qt::UniqueConnection);
            if (m_cfg.vault) {
                connect(h, &HostSession::peerJoined, this, &NasServer::onJoined, Qt::UniqueConnection);
                connect(h, &HostSession::peerHas, this, &NasServer::onHas, Qt::UniqueConnection);
            }
        } else if (const ClientSession *c = m_service->clientSession(uuid)) {
            if (c->state() == ClientSession::State::Ready)
                m_out.remove(uuid);
            else if (c->state() == ClientSession::State::Failed && c->failure().startsWith(QLatin1String("NO_ACCESS")) && !m_out.contains(uuid))
                m_out[uuid].start();
        }
}

// A project was taken off the server: its host gives it no access any more. On a writer's device a person then chooses Leave; here the
// server does it by itself, once the host has kept to it for a while. Nothing is deleted: the last copy stays in the data folder.
void NasServer::leaveWhereNotWanted()
{
    watchHosts();
    letLeavingGo();
    const QStringList out = m_out.keys();
    for (const QString &uuid : out) {
        const ClientSession *c = m_service->clientSession(uuid);
        if (c && (m_service->isHosting(uuid) || c->state() == ClientSession::State::Ready)) {
            m_out.remove(uuid);
        } else if (m_out.value(uuid).elapsed() >= m_cfg.leaveMs) {
            const QString title = m_service->statusModel()->project(uuid).title;
            m_out.remove(uuid);
            if (c && m_service->stopSharing(uuid))
                note(tr("\"%1\" was taken off the server by the device that hosts it. Its last copy and its backups stay on the NAS.").arg(title));
        }
    }
}

QString NasServer::projectOf(const QObject *hostSession) const
{
    for (const QString &uuid : m_service->projectUuids())
        if (m_service->hostSession(uuid) == hostSession)
            return uuid;
    return QString();
}

// 0.112.1. A device that got a copy of an encrypted project before its key was allowed (0.112.0 gave one to every device) could not read it, and has no
// way to bring it up to date: it lacks the public parts of the project's own keys, with which it would have to encrypt what comes, and they come with the
// project. It comes, stops, and comes again. So its copy is ended there, as when sharing ends, and it can join the project anew. A device that gets on by
// itself (it had the project's key all the time) is left alone, and so is one that was allowed before it got its copy.
void NasServer::onJoined(const QString &device)
{
    constexpr int kTries = 3;
    const QString uuid = projectOf(sender());
    const auto it = m_unread.find(uuid);
    if (it == m_unread.end() || !it->contains(device) || m_service->sealing(uuid).running || ++(*it)[device] <= kTries)
        return;
    it->remove(device);
    keepUnread();
    QTimer::singleShot(0, this, [this, uuid, device] { // (this is the middle of its greeting)
        if (!m_service || !m_service->isRunning() || m_ending)
            return;
        const QString title = m_service->statusModel()->project(uuid).title;
        m_service->letGo(uuid, device);
        for (const net::PeerRecord &r : m_service->peers()->peers())
            if (r.deviceId() == device)
                emit logged(QStringLiteral("\"%1\" had a copy of \"%2\" from before it was allowed and could not go on with it. The copy was ended there: join the project anew.").arg(r.name, title));
        letIntoProjects();
    });
}

void NasServer::onHas(const QString &device)
{
    const auto it = m_unread.find(projectOf(sender()));
    if (it != m_unread.end() && it->remove(device))
        keepUnread();
}

QString NasServer::unreadFile() const { return m_cfg.data + QStringLiteral("/livesync/unread.json"); }

void NasServer::keepUnread()
{
    QJsonObject o;
    for (auto it = m_unread.constBegin(); it != m_unread.constEnd(); ++it)
        if (!it->isEmpty())
            o.insert(it.key(), QJsonArray::fromStringList(it->keys()));
    if (o.isEmpty())
        QFile::remove(unreadFile());
    else
        qb::safesave::writeFile(unreadFile(), QJsonDocument(o).toJson(QJsonDocument::Compact), nullptr);
}

void NasServer::onRefused(const QString &, const QString &code)
{
    if (code != QLatin1String("NO_SPACE") && code != QLatin1String("STORAGE_FAILED"))
        return;
    const QString uuid = projectOf(sender());
    if (uuid.isEmpty() || m_full.contains(uuid))
        return;
    m_full.insert(uuid);
    note(tr("The server cannot take changes to \"%1\" now, because there is no space left on the NAS (or its folder cannot be written). The devices keep the changes and "
            "send them again until there is space.").arg(m_service->statusModel()->project(uuid).title));
}

void NasServer::onCommitted()
{
    if (m_full.isEmpty())
        return;
    const QString uuid = projectOf(sender());
    if (m_full.remove(uuid))
        note(tr("The server takes changes to \"%1\" again.").arg(m_service->statusModel()->project(uuid).title));
}

// ---------------------------------------------------------------- letting a device in

NasServer::PairState NasServer::pairState()
{
    if (!m_pairCode.isEmpty())
        return m_answered ? PairState::Answered : PairState::Compare;
    return m_service && m_service->pairingOpen() ? PairState::Waiting : PairState::Closed;
}

void NasServer::letDeviceIn()
{
    if (m_ending || pairState() != PairState::Closed)
        return;
    QString why;
    m_pairDevice.clear();
    m_pairResult = m_service->openPairing(&why) ? PairResult::None : PairResult::TooOften;
}

bool NasServer::answerCode(const QString &code, bool match)
{
    if (pairState() != PairState::Compare || code != m_pairCode)
        return false;
    m_answered = true;
    m_service->confirmPairing(match);
    return true;
}

void NasServer::stopPairing()
{
    if (pairState() == PairState::Compare)
        answerCode(m_pairCode, false);
    m_service->closePairing();
}

void NasServer::onPairingFinished(bool ok, const QString &reason)
{
    m_pairCode.clear();
    m_answered = false;
    if (!ok) {
        m_pairResult = reason == QLatin1String("MISMATCH") || reason == QLatin1String("COMMITMENT") ? PairResult::Differ : PairResult::Failed;
        emit logged(QStringLiteral("A device was not let in (%1).").arg(reason));
        return;
    }
    m_pairResult = PairResult::LetIn;
    m_service->closePairing(); // (one device for one press of the button)
    for (const net::PeerRecord &r : m_service->peers()->peers())
        if (!m_known.contains(r.deviceId())) {
            m_known.insert(r.deviceId());
            m_pairDevice = r.name;
        }
    emit logged(QStringLiteral("The device \"%1\" was let in.").arg(m_pairDevice));
    letIntoProjects();
    m_service->fetchRemoteProjects();
}

// 0.112.1: a device can host a project of the server for a while: when the server stops, it hands its projects to a device that is there, and gets
// them back after a minute. Cut off in that minute, the device never gave the project back: it went on as its host for the other devices, and the
// server had no part in it any more (found with a tick that was taken away right after a start).
void NasServer::removeDevice(const QString &deviceId)
{
    if (!m_service || deviceId.isEmpty())
        return;
    if (m_service->isRunning() && !m_ending && hostsHere(deviceId)) {
        if (!m_leaving.contains(deviceId)) {
            m_leaving[deviceId].start();
            keepLeaving();
            emit logged(QStringLiteral("A device that is to be removed hosts a project just now. It is removed when the server hosts the project again."));
        }
        if (m_leaving.value(deviceId).elapsed() < m_cfg.leavingMs)
            return;
    }
    if (m_leaving.remove(deviceId))
        keepLeaving();
    m_service->removeDevice(deviceId);
    m_known.remove(deviceId);
}

bool NasServer::hostsHere(const QString &deviceId) const
{
    for (const QString &uuid : m_service->projectUuids())
        if (const Authority *a = m_service->authority(uuid); a && !a->isHost() && a->host() == deviceId) {
            // (only if it gives it back: not when it was made the first in the order on the server's page or on a device)
            const QStringList order = a->membership().hostCandidates();
            if (!order.isEmpty() && order.first() == m_id->deviceId())
                return true;
        }
    return false;
}

void NasServer::letLeavingGo()
{
    const QStringList l = m_leaving.keys();
    for (const QString &d : l)
        removeDevice(d);
}

QString NasServer::leavingFile() const { return m_cfg.data + QStringLiteral("/livesync/leaving.json"); }

void NasServer::keepLeaving()
{
    if (m_cfg.vault) // (whom it lets in is asked anew at every start: takeDevicesOf)
        return;
    if (m_leaving.isEmpty())
        QFile::remove(leavingFile());
    else
        qb::safesave::writeFile(leavingFile(), QJsonDocument(QJsonArray::fromStringList(m_leaving.keys())).toJson(QJsonDocument::Compact), nullptr);
}

bool NasServer::hasOwnKeys(const QString &uuid) const { return m_service && m_service->keyAccess()->hasOwnKeys(uuid); }

// 0.113.0. Every device may ask for access to it, and the project's own files say which one has it. So the server only opens the door: without access a
// device gets nothing but the question. One whose access was taken away stays out until somebody there asks to join again.
void NasServer::letIntoProjectWithKeys(const QString &uuid, const RegistryEntry &e, const QStringList &devices)
{
    const qb::crypto::projectkeys::Info keys = qb::crypto::projectkeys::read(e.folder);
    const Authority *a = m_service->authority(uuid);
    if (!keys.ok || !a)
        return;
    for (const QString &d : devices)
        if (!e.access.contains(d) && !a->membership().isMember(d) && !keys.out.contains(d))
            m_service->setAccess(uuid, d, Role::Editor);
}

// Every device that was let in may open and change every project the server leads. One that has a part in the project already keeps it:
// a device that may only read stays a reader.
void NasServer::letIntoProjects()
{
    if (!m_service || !m_service->isRunning() || m_ending || (m_cfg.vault && !m_readersTold))
        return;
    QStringList devices;
    for (const net::PeerRecord &r : m_service->peers()->peers())
        if (!r.legacy && !r.server && !m_leaving.contains(r.deviceId()))
            devices << r.deviceId();
    for (const QString &uuid : m_service->projectUuids()) {
        const Authority *a = m_service->authority(uuid);
        RegistryEntry e;
        if (!a || !a->isHost() || a->handoverRunning() || !m_service->isHosting(uuid) || !m_service->registry()->find(uuid, &e))
            continue;
        if (m_cfg.vault && hasOwnKeys(uuid)) {
            letIntoProjectWithKeys(uuid, e, devices);
            continue;
        }
        if (m_cfg.vault) {
            // (0.113.0: the devices without a tick are paired here as well, for the projects with keys of their own)
            for (const QString &d : std::as_const(devices))
                if (tickOf(d) == Tick::No && (e.access.contains(d) || a->membership().isMember(d))) {
                    m_unread[uuid].remove(d);
                    m_service->setAccess(uuid, d, Role::None);
                }
            QStringList added;
            const bool set = m_service->setReaders(uuid, m_readers, &added);
            for (const Service::Reader &r : std::as_const(m_readers))
                if (added.contains(r.fingerprint) && a->membership().isMember(r.device))
                    m_unread[uuid].insert(r.device, 0);
            if (!added.isEmpty())
                keepUnread();
            // (a device that is allowed anew would otherwise get files that it cannot read yet)
            if (const Service::Sealing now = m_service->sealing(uuid); !set || now.running || !now.problem.isEmpty())
                continue;
        }
        for (const QString &d : std::as_const(devices))
            if (tickOf(d) == Tick::Yes && !e.access.contains(d) && !a->membership().isMember(d))
                m_service->setAccess(uuid, d, Role::Editor);
    }
    letLeavingGo();
}

void NasServer::setReaders(const QList<Service::Reader> &readers)
{
    m_readers = readers;
    m_readersTold = true;
    letIntoProjects();
}

bool NasServer::waitsForReaders(const QString &uuid) const
{
    if (!m_cfg.vault || !m_readersTold || !m_service || !m_service->isRunning() || m_service->isHosting(uuid) || hasOwnKeys(uuid))
        return false;
    const Authority *a = m_service->authority(uuid);
    return (a && (m_leaving.contains(a->host()) || tickOf(a->host()) == Tick::No)) || !m_service->hasReaders(uuid, m_readers);
}

bool NasServer::takeDevicesOf(const NasServer &server, const std::function<bool(const QString &)> &may)
{
    if (!m_service || !m_service->isRunning() || m_ending || !server.service())
        return false;
    const auto known = [](const NasServer &s, const QByteArray &pin, net::PeerRecord *out) {
        for (const net::PeerRecord &r : s.service()->peers()->peers())
            if (r.pin == pin && !r.legacy && !r.server && !r.publicKey.isEmpty()) {
                *out = r;
                return true;
            }
        return false;
    };
    net::PeerRecord there, here;
    bool isNew = false;
    for (const net::PeerRecord &r : m_service->peers()->peers())
        if (!known(server, r.pin, &there) || !may(r.deviceId()))
            removeDevice(r.deviceId());
    for (const net::PeerRecord &r : server.service()->peers()->peers()) {
        if (!known(server, r.pin, &there) || !may(r.deviceId()))
            continue;
        m_leaving.remove(r.deviceId());
        if (!known(*this, r.pin, &here)) {
            net::PeerRecord others; // (the device's half: told to it by the other server, Locks.cpp)
            here = net::PeerRecord();
            here.pin = r.pin;
            here.publicKey = r.publicKey;
            here.name = r.name;
            net::PeerRecord::makeKeys(here, others);
            m_service->peers()->add(here);
            m_known.insert(r.deviceId());
            isNew = true;
        } else if (here.name != r.name) {
            here.name = r.name;
            m_service->peers()->add(here);
        }
        if (const auto at = server.service()->addressesOf(r.deviceId()); !at.isEmpty())
            m_service->setPeerAddress(r.deviceId(), at.first().first, at.first().second);
    }
    letIntoProjects();
    if (isNew)
        m_service->fetchRemoteProjects();
    return isNew;
}

// ---------------------------------------------------------------- the projects

void NasServer::takeOffered()
{
    if (m_ending)
        return;
    QList<QPair<QString, QString>> encrypted;
    const QList<Service::RemoteProject> offered = m_service->remoteProjects();
    for (const Service::RemoteProject &p : offered) {
        if (m_cfg.vault ? !p.encrypted || !p.sealedFor.contains(m_id->deviceId()) : p.encrypted) {
            if (p.encrypted)
                encrypted.append({p.title, p.hostName});
            continue;
        }
        if (m_cfg.vault && !p.ownKeys && tickOf(p.hostDeviceId) == Tick::No) // (0.113.0: it would lose its part in it as soon as the server hosts it)
            continue;
        RegistryEntry known;
        if (m_service->registry()->find(p.uuid, &known) && !known.stopped)
            continue;
        QString why;
        if (m_service->joinProject(p.hostDeviceId, p.uuid, p.title, p.address, p.port, &why).isEmpty()) {
            if (!m_refused.contains(p.uuid))
                emit logged(QStringLiteral("The project \"%1\" could not be taken: %2").arg(p.title, why));
            m_refused.insert(p.uuid);
        } else {
            m_refused.remove(p.uuid);
            emit logged(QStringLiteral("The project \"%1\" of \"%2\" is being copied.").arg(p.title, p.hostName));
        }
    }
    m_encrypted = encrypted;
}

QStringList NasServer::readyToLead(const QString &uuid) const
{
    const Authority *a = m_service->authority(uuid);
    const HostSession *h = m_service->hostSession(uuid);
    if (!a || !a->isHost() || !h)
        return {};
    QStringList l;
    for (const QString &d : a->membership().hostCandidates(m_id->deviceId()))
        for (const HostSession::PeerSummary &p : h->joinedPeers())
            if (p.deviceId == d && !m_leaving.contains(d) && !l.contains(d) && m_service->copyComplete(uuid, d))
                l << d;
    return l;
}

bool NasServer::giveLead(const QString &uuid, const QString &deviceId, QString *why)
{
    if (m_ending || !readyToLead(uuid).contains(deviceId)) {
        if (why)
            *why = QStringLiteral("the device is not connected, or its copy is not complete");
        return false;
    }
    return m_service->setPriority(uuid, {deviceId}, why) && m_service->transferHosting(uuid, deviceId, why);
}

// ---------------------------------------------------------------- the end

void NasServer::shutDown()
{
    if (m_ending)
        return;
    m_ending = true;
    m_look.stop();
    m_leave.stop();
    if (!m_service || !m_service->isRunning()) {
        m_end.start(0);
        return;
    }
    stopPairing();
    m_service->takeNoMore();
    m_endClock.start();
    for (const QString &uuid : m_service->projectUuids())
        if (const Authority *a = m_service->authority(uuid); a && !a->handoverRunning())
            handOn(uuid);
    m_end.start(50);
}

// (0.116.0: one after the other. Before, only the first one was asked: a PC that had just been switched off, or was asleep, so that the tablet in the writer's hands did not
// become the host)
bool NasServer::handOn(const QString &uuid)
{
    for (const QString &d : readyToLead(uuid))
        if (!m_asked.value(uuid).contains(d)) {
            m_asked[uuid] << d;
            m_askedAt[uuid] = m_endClock.elapsed();
            if (m_service->transferHosting(uuid, d))
                return true;
        }
    return false;
}

namespace {
QString oldPlace(const QString &data, const QString &uuid = QString()) { return data + QStringLiteral("/before") + (uuid.isEmpty() ? QString() : QLatin1Char('/') + uuid); }
}

void NasServer::keepOldVersion(const QString &uuid, const std::function<void(const QString &)> &done)
{
    RegistryEntry e;
    if (m_ending || !m_service || !pathsafety::isSafeId(uuid) || !m_service->registry()->find(uuid, &e) || !QFileInfo(e.folder).isDir())
        return done(tr("The project is not on this server."));
    if (m_keeping.contains(uuid))
        return done(tr("The server is still making a copy of the old version."));
    // (one is enough: an earlier one is of a change that was not finished, because the project has its old key still)
    const QString place = oldPlace(m_cfg.data, uuid), folder = e.folder, name = QFileInfo(folder).fileName(), title = e.title;
    auto why = std::make_shared<QString>();
    QThread *t = QThread::create([place, folder, name, why] {
        const QString next = place + QStringLiteral("/new/") + name;
        if (QFileInfo::exists(place + QStringLiteral("/new")))
            pathsafety::removeTree(place + QStringLiteral("/new"));
        QString problem;
        if (!oldversion::putAside(folder, next, {}, &problem)) {
            *why = problem.isEmpty() ? QStringLiteral("?") : problem;
            return;
        }
        for (const QFileInfo &f : QDir(place).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (f.fileName() != QLatin1String("new"))
                pathsafety::removeTree(f.absoluteFilePath());
        if (!QDir().rename(next, place + QLatin1Char('/') + name))
            *why = name;
        QDir().rmdir(place + QStringLiteral("/new"));
    });
    m_keeping.insert(uuid, t);
    connect(t, &QThread::finished, this, [this, uuid, t, why, done, title] {
        m_keeping.remove(uuid);
        t->deleteLater();
        emit logged(why->isEmpty() ? QStringLiteral("A copy of the project \"%1\" was put aside, before its keys are changed.").arg(title)
                                   : QStringLiteral("A copy of the project \"%1\" could not be put aside: %2").arg(title, *why));
        done(*why);
    });
    t->start(QThread::LowPriority);
}

QList<NasServer::OldVersion> NasServer::oldVersions() const
{
    QList<OldVersion> out;
    for (const QFileInfo &d : QDir(oldPlace(m_cfg.data)).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
        for (const QFileInfo &f : QDir(d.absoluteFilePath()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (f.fileName() != QLatin1String("new"))
                out << OldVersion{d.fileName(), f.completeBaseName(), f.absoluteFilePath(), f.lastModified()};
    return out;
}

bool NasServer::deleteOldVersion(const QString &uuid, QString *why)
{
    if (m_keeping.contains(uuid)) {
        if (why)
            *why = tr("The server is still making a copy of the old version.");
        return false;
    }
    for (const OldVersion &o : oldVersions())
        if (o.uuid == uuid) {
            if (!oldversion::remove(o.folder, why))
                return false;
            QDir().rmdir(oldPlace(m_cfg.data, uuid));
            emit logged(QStringLiteral("The old version of \"%1\" was deleted on the setup page.").arg(o.title));
            return true;
        }
    return false;
}

void NasServer::finishShutDown()
{
    if (m_isEnded)
        return;
    if (!m_keeping.isEmpty() && !(m_endClock.isValid() && m_endClock.elapsed() >= m_cfg.handOverMs)) // (a copy that is being made is finished first)
        return;
    for (QThread *t : std::as_const(m_keeping))
        t->wait(30000);
    if (m_service && m_service->isRunning()) {
        const bool late = !m_endClock.isValid() || m_endClock.elapsed() >= m_cfg.handOverMs;
        bool waits = false;
        for (const QString &uuid : m_service->projectUuids()) {
            Authority *a = m_service->authority(uuid);
            if (!a)
                continue;
            if (!late && a->handoverRunning() && a->state() != AuthState::Retired && m_endClock.elapsed() - m_askedAt.value(uuid) >= m_cfg.handOverMs / 3) {
                const QStringList ready = readyToLead(uuid), asked = m_asked.value(uuid);
                if (std::any_of(ready.begin(), ready.end(), [&](const QString &d) { return !asked.contains(d); }))
                    a->abortHandover(QStringLiteral("no answer, and another device is there"));
            }
            if (a->handoverRunning() && late)
                a->abortHandover(QStringLiteral("the server stops")); // (nothing is lost: the server leads it again when it starts)
            else if (a->handoverRunning() || (!late && handOn(uuid)))
                waits = true;
        }
        if (waits)
            return;
        m_service->stop();
    }
    m_end.stop();
    m_isEnded = true;
    emit ended();
}

} // namespace qbns
