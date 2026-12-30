#include "core/collab/Registry.h"

#include "core/collab/KnownFiles.h"
#include "core/collab/net/RunningTime.h"

#include "core/SafeSave.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QThread>
#include <QUuid>
#include <filesystem>

namespace qb {
namespace collab {

namespace {
QString clean(const QString &p) { return p.isEmpty() ? p : QDir::cleanPath(QFileInfo(p).absoluteFilePath()); }
}

QJsonObject RegistryEntry::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("uuid"), uuid);
    o.insert(QStringLiteral("role"), host ? QStringLiteral("host") : QStringLiteral("client"));
    o.insert(QStringLiteral("folder"), folder);
    o.insert(QStringLiteral("title"), title);
    o.insert(QStringLiteral("hostDeviceId"), hostDeviceId);
    o.insert(QStringLiteral("hostName"), hostName);
    o.insert(QStringLiteral("lastAddress"), lastAddress);
    o.insert(QStringLiteral("lastPort"), lastPort);
    if (!hostWan.isEmpty())
        o.insert(QStringLiteral("hostWan"), hostWan);
    if (!wanHost.isEmpty()) {
        o.insert(QStringLiteral("wanHost"), wanHost);
        o.insert(QStringLiteral("wanPin"), wanPin);
    }
    if (!addresses.isEmpty())
        o.insert(QStringLiteral("addresses"), addresses);
    if (!seen.isEmpty())
        o.insert(QStringLiteral("seen"), seen);
    o.insert(QStringLiteral("epoch"), double(epoch));
    o.insert(QStringLiteral("stopped"), stopped);
    if (!access.isEmpty())
        o.insert(QStringLiteral("access"), access);
    if (!authority.isEmpty())
        o.insert(QStringLiteral("authority"), authority);
    return o;
}

RegistryEntry RegistryEntry::fromJson(const QJsonObject &o)
{
    RegistryEntry e;
    e.uuid = o.value(QStringLiteral("uuid")).toString();
    e.host = o.value(QStringLiteral("role")).toString() != QLatin1String("client");
    e.folder = o.value(QStringLiteral("folder")).toString();
    e.title = o.value(QStringLiteral("title")).toString();
    e.hostDeviceId = o.value(QStringLiteral("hostDeviceId")).toString();
    e.hostName = o.value(QStringLiteral("hostName")).toString();
    e.lastAddress = o.value(QStringLiteral("lastAddress")).toString();
    e.lastPort = o.value(QStringLiteral("lastPort")).toInt();
    e.hostWan = o.value(QStringLiteral("hostWan")).toString();
    e.wanHost = o.value(QStringLiteral("wanHost")).toString();
    e.wanPin = o.value(QStringLiteral("wanPin")).toString();
    e.addresses = o.value(QStringLiteral("addresses")).toObject();
    e.seen = o.value(QStringLiteral("seen")).toObject();
    e.epoch = qint64(o.value(QStringLiteral("epoch")).toDouble());
    e.stopped = o.value(QStringLiteral("stopped")).toBool();
    e.access = o.value(QStringLiteral("access")).toObject();
    e.authority = o.value(QStringLiteral("authority")).toObject();
    return e;
}

Registry::Registry(const QString &dir, QObject *parent) : QObject(parent), m_dir(dir), m_file(dir + QStringLiteral("/registry.json"))
{
    QDir().mkpath(m_dir);
    reload();
}

Registry::~Registry()
{
    for (auto it = m_locks.begin(); it != m_locks.end(); ++it)
        (*it)->unlock();
}

// (item 176, 0.102.0) a list that is there but cannot be read now (another program holds it, the drive) is no empty list: what is
// known stays, and nothing is written over the file meanwhile (upsert and remove fail with the reason)
bool Registry::reload(QString *error)
{
    QList<RegistryEntry> list;
    QFile f(m_file);
    if (f.open(QIODevice::ReadOnly)) {
        const QByteArray raw = f.readAll();
        const bool readError = f.error() != QFileDevice::NoError;
        f.close();
        if (readError) {
            if (error)
                *error = QStringLiteral("the list of shared projects cannot be read");
            return false;
        }
        QJsonParseError pe;
        const QJsonDocument d = QJsonDocument::fromJson(raw, &pe);
        if (pe.error != QJsonParseError::NoError || !d.isObject()) {
            // kept aside (never silently dropped), the list starts empty
            safesave::writeFile(m_file + QStringLiteral(".bad"), raw);
            safesave::removeFile(m_file);
        } else {
            for (const QJsonValue &v : d.object().value(QStringLiteral("projects")).toArray()) {
                const RegistryEntry e = RegistryEntry::fromJson(v.toObject());
                if (isUuid(e.uuid)) // (an id of another form would become a path: such an entry is not used)
                    list << e;
            }
        }
    } else if (QFile::exists(m_file)) {
        if (error)
            *error = QStringLiteral("the list of shared projects cannot be read: %1").arg(f.errorString());
        return false;
    }
    m_list = list;
    return true;
}

bool Registry::find(const QString &uuid, RegistryEntry *out) const
{
    for (const RegistryEntry &e : m_list)
        if (e.uuid == uuid) {
            if (out)
                *out = e;
            return true;
        }
    return false;
}

bool Registry::sameFolder(const QString &a, const QString &b)
{
    return clean(a).compare(clean(b), Qt::CaseInsensitive) == 0; // (Windows: upper and lower case are the same)
}

bool Registry::findByFolder(const QString &folder, RegistryEntry *out) const
{
    for (const RegistryEntry &e : m_list)
        if (!e.stopped && sameFolder(e.folder, folder)) {
            if (out)
                *out = e;
            return true;
        }
    return false;
}

bool Registry::save(const QList<RegistryEntry> &next, QString *error)
{
    QJsonArray a;
    for (const RegistryEntry &e : next)
        a.append(e.toJson());
    QJsonObject o;
    o.insert(QStringLiteral("v"), 1);
    o.insert(QStringLiteral("projects"), a);
    if (!safesave::writeFile(m_file, QJsonDocument(o).toJson(QJsonDocument::Indented), error))
        return false;
    return true;
}

bool Registry::upsert(const RegistryEntry &entry, QString *error)
{
    if (!isUuid(entry.uuid)) {
        if (error)
            *error = QStringLiteral("the project id is not valid");
        return false;
    }
    if (!reload(error)) // another program of this device may have written since
        return false;
    RegistryEntry e = entry;
    e.folder = clean(e.folder);
    QList<RegistryEntry> next = m_list;
    bool known = false;
    for (RegistryEntry &x : next)
        if (x.uuid == e.uuid) {
            x = e;
            known = true;
        }
    if (!known)
        next << e;
    if (!save(next, error))
        return false;
    m_list = next;
    emit changed();
    return true;
}

QJsonObject Registry::counts(const QString &uuid) const
{
    QFile f(sideFile(QStringLiteral("count-"), uuid));
    return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
}

void Registry::writeCounts(const QString &uuid, const QJsonObject &o) const
{
    // (after every commit: in one step, and without waiting for the drive. A number that is too low after a power loss does no harm.)
    if (!isUuid(uuid))
        return;
    const QString path = sideFile(QStringLiteral("count-"), uuid), next = path + QStringLiteral(".new");
    QFile f(next);
    const QByteArray b = QJsonDocument(o).toJson(QJsonDocument::Compact);
    if (!f.open(QIODevice::WriteOnly) || f.write(b) != b.size() || !f.flush()) {
        f.remove();
        return;
    }
    f.close();
    std::error_code ec;
    std::filesystem::rename(QFileInfo(next).filesystemFilePath(), QFileInfo(path).filesystemFilePath(), ec);
#ifdef Q_OS_WIN
    // (a file that another program looks at, the virus scanner for one, cannot be replaced at that moment: a few more tries, 0.2 s at most)
    for (int n = 0; ec && n < 10; ++n) {
        QThread::msleep(20);
        std::filesystem::rename(QFileInfo(next).filesystemFilePath(), QFileInfo(path).filesystemFilePath(), ec);
    }
#endif
}

void Registry::noteCount(const QString &uuid, qint64 epoch, qint64 seq, const QJsonObject &site) const
{
    writeCounts(uuid, QJsonObject{{QStringLiteral("epoch"), double(epoch)}, {QStringLiteral("seq"), double(seq)}, {QStringLiteral("site"), site}});
}

void Registry::noteSite(const QString &uuid, const QJsonObject &site) const
{
    QJsonObject o = counts(uuid);
    o.insert(QStringLiteral("site"), site);
    writeCounts(uuid, o);
}

QJsonObject Registry::lastSite(const QString &uuid) const { return counts(uuid).value(QStringLiteral("site")).toObject(); }

bool Registry::lastCount(const QString &uuid, qint64 *epoch, qint64 *seq) const
{
    const QJsonObject o = counts(uuid);
    if (!o.contains(QStringLiteral("seq")))
        return false;
    *epoch = qint64(o.value(QStringLiteral("epoch")).toDouble());
    *seq = qint64(o.value(QStringLiteral("seq")).toDouble());
    return true;
}

bool Registry::remove(const QString &uuid, QString *error)
{
    if (!reload(error))
        return false;
    QList<RegistryEntry> next;
    for (const RegistryEntry &x : m_list)
        if (x.uuid != uuid)
            next << x;
    if (next.size() == m_list.size())
        return true;
    if (!save(next, error))
        return false;
    forgetState(uuid);
    m_list = next;
    emit changed();
    return true;
}

void Registry::forgetState(const QString &uuid) const
{
    if (!isUuid(uuid))
        return;
    for (const char *n : {"count-", "authority-"})
        QFile::remove(sideFile(QLatin1String(n), uuid));
    KnownFiles::remove(knownFiles(uuid));
}

bool Registry::isCopy(const QString &folder, const QString &uuid) const
{
    RegistryEntry e;
    if (!find(uuid, &e))
        return false; // unknown here: this device never shared it; the caller decides (a foreign folder is no copy of ours)
    return !e.stopped && !sameFolder(e.folder, folder);
}

bool Registry::lockHost(const QString &uuid, QString *error)
{
    if (m_locks.contains(uuid))
        return true;
    auto lock = std::make_shared<QLockFile>(m_dir + QStringLiteral("/host-") + uuid + QStringLiteral(".lock"));
    lock->setStaleLockTime(0); // a crashed program's lock is detected by its process id, never by its age
    bool locked = lock->tryLock(0);
    // (0.111.0) A lock file that names no program (the device lost its power while it was written) counts as somebody's for ever. One that
    // is still so some seconds later is nobody's.
    qint64 pid = 0;
    QString host, app;
    if (!locked && lock->error() == QLockFile::LockFailedError && !lock->getLockInfo(&pid, &host, &app)) {
        const qint64 now = m_now ? m_now() : net::runningMs();
        if (now - m_emptyLocks.value(uuid, now) >= 5000 && QFile::remove(lock->fileName()))
            locked = lock->tryLock(0);
        else if (!m_emptyLocks.contains(uuid))
            m_emptyLocks.insert(uuid, now);
    }
    if (!locked) {
        if (error)
            *error = lock->error() == QLockFile::LockFailedError ? QStringLiteral("another program of this device already hosts this project")
                                                                 : QStringLiteral("a file could not be written (is the drive full?)");
        return false;
    }
    m_emptyLocks.remove(uuid);
    m_locks.insert(uuid, lock);
    return true;
}

void Registry::releaseHost(const QString &uuid)
{
    auto it = m_locks.find(uuid);
    if (it == m_locks.end())
        return;
    (*it)->unlock();
    m_locks.erase(it);
}

QString Registry::newUuid() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

bool Registry::isUuid(const QString &id)
{
    static const QRegularExpression form(QStringLiteral("^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$"));
    return id.size() == 36 && form.match(id).hasMatch();
}

} // namespace collab
} // namespace qb
