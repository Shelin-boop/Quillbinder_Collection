#include "core/SyncSafety.h"
#include "core/TestSwitches.h"
#include "core/SafeSave.h"

#include "AppInfo.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QCryptographicHash>
#include <QSysInfo>
#include <QJniObject>
#include <QUrl>
#include <QUuid>
#include <QtCore/qcoreapplication_platform.h>
#include <algorithm>

namespace qb {
namespace syncsafe {

static QString &ownDeviceName()
{
    static QString name;
    return name;
}

// (Android)
static bool namesNothing(const QString &name)
{
    return name.isEmpty() || name.compare(QLatin1String("localhost"), Qt::CaseInsensitive) == 0 || name.startsWith(QLatin1String("localhost."), Qt::CaseInsensitive);
}

QString systemName()
{
    const QString h = QSysInfo::machineHostName();
    return namesNothing(h) ? QStringLiteral("Android Device") : h;
}

QString givenName(const QString &kept)
{
    const QString n = kept.trimmed();
    return namesNothing(n) ? QString() : n;
}

void setDeviceName(const QString &name)
{
    QString n = givenName(name.simplified());
    // one line of the lock file; at most 64 characters
    n.remove(QLatin1Char('\n'));
    ownDeviceName() = n.left(64);
}

QString deviceName()
{
    const QString env = QB_TEST_ENV("QB_DEVICE_NAME"); // tests: two "computers" on one machine
    if (!env.isEmpty())
        return env;
    if (!ownDeviceName().isEmpty())
        return ownDeviceName();
    return systemName();
}

static QString keyOf(const QByteArray &id)
{
    return QString::fromLatin1(QCryptographicHash::hash("quillbinder-lock:" + id, QCryptographicHash::Sha256).toHex().left(16));
}

static QByteArray androidId()
{
    const QJniObject app(QNativeInterface::QAndroidApplication::context());
    if (!app.isValid())
        return QByteArray();
    const QJniObject resolver = app.callObjectMethod("getContentResolver", "()Landroid/content/ContentResolver;");
    const QJniObject id = QJniObject::callStaticObjectMethod("android/provider/Settings$Secure", "getString", "(Landroid/content/ContentResolver;Ljava/lang/String;)Ljava/lang/String;",
                                                             resolver.object(), QJniObject::fromString(QStringLiteral("android_id")).object<jstring>());
    return id.isValid() ? id.toString().toUtf8() : QByteArray();
}

// when this version of the app was installed (or put over the last one)
static QDateTime lastUpdate()
{
    const QJniObject app(QNativeInterface::QAndroidApplication::context());
    if (!app.isValid())
        return QDateTime();
    const QJniObject packages = app.callObjectMethod("getPackageManager", "()Landroid/content/pm/PackageManager;");
    const QJniObject info = packages.callObjectMethod("getPackageInfo", "(Ljava/lang/String;I)Landroid/content/pm/PackageInfo;",
                                                      app.callObjectMethod("getPackageName", "()Ljava/lang/String;").object<jstring>(), jint(0));
    return info.isValid() ? QDateTime::fromMSecsSinceEpoch(info.getField<jlong>("lastUpdateTime")) : QDateTime();
}

QString machineKey()
{
    const QString env = QB_TEST_ENV("QB_DEVICE_NAME"); // tests: two "computers" on one machine
    if (!env.isEmpty())
        return keyOf(env.toUtf8());
    static const QString key = [] {
        const QByteArray id = androidId();
        return id.isEmpty() ? sharedMachineKey() : keyOf("android:" + id);
    }();
    return key;
}

QString sharedMachineKey()
{
    // (as 0.64.1 to 0.113.0 made it)
    static const QString key = keyOf(QSysInfo::machineUniqueId().isEmpty() ? QSysInfo::machineHostName().toUtf8() : QSysInfo::machineUniqueId());
    return key;
}

bool fromHere(const QString &key, const QDateTime &when)
{
    if (key == machineKey())
        return true;
    if (key != sharedMachineKey())
        return false;
    static const QDateTime since = lastUpdate();
    return !when.isValid() || !since.isValid() || when < since;
}

QString userName()
{
    if (!ownDeviceName().isEmpty())
        return QString(); // the writer chose a name of their own: the system's user name stays out
    QString u = qEnvironmentVariable("USER");
    if (u.isEmpty())
        u = qEnvironmentVariable("USERNAME");
    return u;
}

QString instanceId()
{
    static const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    return id;
}

Stamp stampOf(const QString &path)
{
    Stamp s;
    s.known = true;
    const QFileInfo fi(path);
    s.exists = fi.exists();
    if (s.exists) {
        s.size = fi.size();
        s.modifiedMs = fi.lastModified().toMSecsSinceEpoch();
    }
    return s;
}

bool changedSince(const Stamp &before, const QString &path)
{
    return before.known && !before.sameAs(stampOf(path));
}

QString keepCopy(const QString &file, const QString &settingsDir, const QString &what)
{
    if (!QFileInfo::exists(file))
        return QString();
    const QString dir = settingsDir + QStringLiteral("/conflicts");
    if (!QDir().mkpath(dir))
        return QString(); // nothing kept (0.64.1: the caller then does not write over the file)
    QString name = what;
    // 0.99.0: in an encrypted project the copy is named by the file's place in the project (the document's number), not by
    // the document's title
    {
        const vault::Place place = vault::placeOf(file);
        if (place.reads()) {
            name = QDir(place.folder).relativeFilePath(file);
            name.replace(QLatin1Char('/'), QLatin1Char('-'));
            const int dot = name.lastIndexOf(QLatin1Char('.'));
            if (dot > 0)
                name.truncate(dot);
        }
    }
    for (const QChar c : {QLatin1Char('/'), QLatin1Char('\\'), QLatin1Char(':'), QLatin1Char('*'), QLatin1Char('?'),
                          QLatin1Char('"'), QLatin1Char('<'), QLatin1Char('>'), QLatin1Char('|')})
        name.replace(c, QLatin1Char('-'));
    const QString ext = QFileInfo(file).suffix();
    const QString when = QFileInfo(file).lastModified().toString(QStringLiteral("yyyy-MM-dd HH-mm-ss"));
    QString target;
    for (int n = 1;; ++n) {
        target = dir + QLatin1Char('/') + name + QStringLiteral(" (other version %1%2)").arg(when, n > 1 ? QStringLiteral(" %1").arg(n) : QString())
                 + (ext.isEmpty() ? QString() : QLatin1Char('.') + ext);
        if (!QFileInfo::exists(target))
            break;
    }
    // 0.81.0 (audit of 0.80.0, F-07): copied through a synced temporary file (QFile::copy does not sync, so after a
    // power failure the replacement could be on the disk while the kept copy was empty)
    return safesave::copyFile(file, target) ? target : QString();
}

bool isCopyNameOf(const QString &name, const QString &of)
{
    const qsizetype a = name.lastIndexOf(QLatin1Char('.')), b = of.lastIndexOf(QLatin1Char('.'));
    return b > 0 && a > b && name.startsWith(of.left(b)) && !name.at(b).isLetterOrNumber() && name.mid(a).compare(of.mid(b), Qt::CaseInsensitive) == 0;
}

QStringList withoutCopies(const QStringList &names)
{
    QStringList l;
    for (const QString &n : names)
        if (std::none_of(names.cbegin(), names.cend(), [&](const QString &of) { return isCopyNameOf(n, of); }))
            l << n;
    return l;
}

QString projectFileIn(const QString &folder)
{
    const QDir dir(folder);
    const QStringList l = dir.entryList({QStringLiteral("*.qbx")}, QDir::Files | QDir::Hidden, QDir::Name);
    const QString own = dir.dirName() + QStringLiteral(".qbx");
    return l.contains(own) ? own : withoutCopies(l).value(0);
}

// ---------------------------------------------------------------- the lock

namespace {
QString enc(const QString &s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); }
QString dec(const QString &s) { return QUrl::fromPercentEncoding(s.toLatin1()); }
} // namespace

LockInfo readLock(const QString &file)
{
    LockInfo l;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly))
        return l;
    const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
    f.close();
    const QString first = lines.value(0).trimmed();
    if (first.isEmpty())
        return l;
    const int sp = int(first.lastIndexOf(QLatin1Char(' ')));
    l.device = sp > 0 ? first.left(sp) : first;
    l.pid = sp > 0 ? first.mid(sp + 1).toLongLong() : 0;
    for (int i = 1; i < lines.size(); ++i) {
        const QString line = lines[i].trimmed();
        const int eq = int(line.indexOf(QLatin1Char('=')));
        if (eq <= 0)
            continue;
        const QString k = line.left(eq), v = line.mid(eq + 1);
        if (k == QLatin1String("device"))
            l.device = dec(v);
        else if (k == QLatin1String("user"))
            l.user = dec(v);
        else if (k == QLatin1String("instance"))
            l.instance = v;
        else if (k == QLatin1String("program"))
            l.program = dec(v);
        else if (k == QLatin1String("key"))
            l.key = v;
        else if (k == QLatin1String("opened"))
            l.opened = QDateTime::fromString(v, Qt::ISODate);
        else if (k == QLatin1String("alive"))
            l.alive = QDateTime::fromString(v, Qt::ISODate);
    }
    if (!l.alive.isValid())
        l.alive = QFileInfo(file).lastModified().toUTC();
    l.exists = !l.device.isEmpty();
    return l;
}

bool writeLock(const QString &file, const QDateTime &opened)
{
    QDir().mkpath(QFileInfo(file).absolutePath());
    const QString text = QStringLiteral("%1 %2\n").arg(deviceName()).arg(QCoreApplication::applicationPid())
                         + QStringLiteral("device=") + enc(deviceName()) + QLatin1Char('\n')
                         + QStringLiteral("user=") + enc(userName()) + QLatin1Char('\n')
                         + QStringLiteral("instance=") + instanceId() + QLatin1Char('\n')
                         + QStringLiteral("key=") + machineKey() + QLatin1Char('\n')
                         + QStringLiteral("program=") + enc(QStringLiteral(QB_APP_NAME " " QB_APP_VERSION)) + QLatin1Char('\n')
                         + QStringLiteral("opened=") + opened.toUTC().toString(Qt::ISODate) + QLatin1Char('\n')
                         + QStringLiteral("alive=") + QDateTime::currentDateTimeUtc().toString(Qt::ISODate) + QLatin1Char('\n');
    QSaveFile f(file);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    safesave::write(f, text.toUtf8());
    return safesave::commit(f);
}

void removeOwnLock(const QString &file)
{
    const LockInfo l = readLock(file);
    if (!l.exists)
        return;
    // a lock without an instance (written before 0.64) is ours when it names this computer and process
    const bool ours = l.instance.isEmpty() ? (l.device == deviceName() && l.pid == QCoreApplication::applicationPid())
                                           : l.instance == instanceId();
    if (ours)
        QFile::remove(file);
}

LockState judge(const LockInfo &l, qint64 staleAfterSecs, const std::function<bool(qint64)> &processAlive)
{
    if (!l.exists)
        return LockState::None;
    if (!l.instance.isEmpty() && l.instance == instanceId())
        return LockState::Ours;
    // the same computer: by its key where the lock has one (two computers may carry the same name)
    if (l.key.isEmpty() ? l.device == deviceName() : fromHere(l.key, l.alive)) {
        if (l.pid == QCoreApplication::applicationPid())
            return LockState::Ours;
        return processAlive && processAlive(l.pid) ? LockState::OtherWindow : LockState::LeftOverHere;
    }
    const qint64 age = l.alive.isValid() ? l.alive.secsTo(QDateTime::currentDateTimeUtc()) : staleAfterSecs + 1;
    return age <= staleAfterSecs ? LockState::OtherDevice : LockState::OtherDeviceStale;
}

int renewIntervalMs()
{
    bool ok = false;
    const int v = QB_TEST_ENV_INT("QB_LOCK_RENEW_MS", &ok);
    return ok && v > 0 ? v : 5 * 60 * 1000;
}

qint64 staleAfterSeconds()
{
    bool ok = false;
    const int v = QB_TEST_ENV_INT("QB_LOCK_STALE_S", &ok);
    return ok && v > 0 ? v : 15 * 60;
}

} // namespace syncsafe
} // namespace qb
