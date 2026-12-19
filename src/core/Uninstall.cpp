#include "core/Uninstall.h"
#include "core/PathSafety.h"

#include "AppInfo.h"
#include "core/Launcher.h"
#include "core/Paths.h"
#include "core/SettingsLayer.h"
#include "core/TestSwitches.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

namespace qb {
namespace uninstall {

namespace {

QString clean(const QString &p) { return p.isEmpty() ? QString() : QDir::cleanPath(QFileInfo(p).absoluteFilePath()); }

bool inside(const QString &child, const QString &parent) { return child.startsWith(parent + QLatin1Char('/')); }

// a folder that goes, but holds places that stay: its entries go one by one, the ones that hold a kept place are entered
void planFolder(const QString &folder, const QStringList &keep, Plan &out)
{
    if (keep.contains(folder)) {
        if (!out.keep.contains(folder))
            out.keep << folder;
        return;
    }
    bool holds = false;
    for (const QString &k : keep)
        holds |= inside(k, folder);
    if (!holds) {
        if (!out.remove.contains(folder))
            out.remove << folder;
        return;
    }
    const QFileInfoList entries = QDir(folder).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot, QDir::Name);
    for (const QFileInfo &fi : entries) {
        const QString p = clean(fi.absoluteFilePath());
        if (fi.isDir() && !pathsafety::isLink(fi)) // (Windows 0.106.0, item 319: a junction is removed itself, as a link)
            planFolder(p, keep, out);
        else if (keep.contains(p)) {
            if (!out.keep.contains(p))
                out.keep << p;
        } else if (!out.remove.contains(p)) {
            out.remove << p;
        }
    }
}


} // namespace

Plan plan(const QStringList &keepInside)
{
    Plan out;
    const QString data = clean(dataDir());
    QStringList keep;
    for (const QString &k : keepInside)
        if (!clean(k).isEmpty())
            keep << clean(k);
    for (const char *name : {"Backups", "Emergency", "ScrivenerProjects"})
        keep << data + QLatin1Char('/') + QLatin1String(name);
    keep.removeDuplicates();
    // (only places that are there: a folder that holds none of them goes whole)
    QStringList there;
    for (const QString &k : std::as_const(keep))
        if (QFileInfo::exists(k))
            there << k;
    keep = there;

    QStringList roots = {data};
    // the settings file, and its folder when it is the program's own ("~/.config/Quillbinder")
    const QString settings = clean(settingslayer::programFile());
    if (!settings.isEmpty()) {
        const QString dir = QFileInfo(settings).absolutePath();
        roots << (QFileInfo(dir).fileName() == QLatin1String(QB_APP_NAME) ? dir : settings);
    }
    // (Windows keeps everything in the program folder's "data": dataDir)
    for (QStandardPaths::StandardLocation l : {QStandardPaths::AppLocalDataLocation, QStandardPaths::AppDataLocation, QStandardPaths::CacheLocation}) {
        const QString p = clean(QStandardPaths::writableLocation(l));
        // only a folder named after the program (never a parent such as ~/.local/share)
        if (!p.isEmpty() && p.contains(QLatin1String("/" QB_APP_NAME)))
            roots << (inside(p, data) ? QString() : p);
    }
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::GenericCacheLocation);
    if (!cache.isEmpty()) {
        roots << clean(cache + QLatin1String("/" QB_APP_ID)) << clean(cache + QLatin1String("/" QB_APP_NAME))
              << clean(cache + QLatin1String("/qb-ls"));
    }
    const QString run = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
    if (!run.isEmpty())
        roots << clean(run + QLatin1String("/" QB_APP_ID));
    roots.removeAll(QString());
    roots.removeDuplicates();
    // a safety: only places in the user's own folder (or the user's runtime folder) are ever planned
    {
        const QString home = clean(QDir::homePath());
        const QString runDir = clean(QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation));
        QStringList safe;
        for (const QString &r : std::as_const(roots))
            if ((!home.isEmpty() && home != QLatin1String("/") && inside(r, home)) || (!runDir.isEmpty() && inside(r, runDir)))
                safe << r;
        roots = safe;
    }
    // a root inside another root is planned with it
    QStringList top;
    for (const QString &r : roots) {
        bool under = false;
        for (const QString &o : roots)
            under |= o != r && inside(r, o);
        if (!under && QFileInfo::exists(r))
            top << r;
    }
    for (const QString &r : top) {
        if (QFileInfo(r).isDir())
            planFolder(r, keep, out);
        else if (!out.remove.contains(r))
            out.remove << r;
    }
#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)
    QString appimage = QB_TEST_ENV("QB_TEST_APPIMAGE");
    if (appimage.isEmpty())
        appimage = qEnvironmentVariable("APPIMAGE");
    if (!appimage.isEmpty() && QFileInfo(appimage).isFile()) {
        const QString before = clean(appimage + QLatin1String(".before-update"));
        if (QFileInfo::exists(before))
            out.remove << before;
        out.program = clean(appimage);
        out.remove << out.program;   // last
    }
#endif
    return out;
}

bool run(const Plan &plan, QStringList *failed)
{
    bool ok = true;
    for (const QString &p : plan.remove) {
        // never a kept place, nor anything above one (plan() never names such a path; this is the second look)
        bool guarded = plan.keep.contains(p);
        for (const QString &k : plan.keep)
            guarded |= inside(k, p);
        if (guarded) {
            if (failed)
                *failed << p;
            ok = false;
            continue;
        }
        const QFileInfo fi(p);
        if (!fi.exists() && !pathsafety::isLink(fi))
            continue;
        const bool gone = pathsafety::isLink(fi) ? pathsafety::removeLink(p) : fi.isDir() ? pathsafety::removeTree(p) : QFile::remove(p);
        if (!gone) {
            if (failed)
                *failed << p;
            ok = false;
        }
    }
    // the folders that stay may now stand in an otherwise empty data folder: it stays as their parent
    return ok;
}

QString programFolder(const Plan &plan)
{
    Q_UNUSED(plan)
    return QString();
}

bool finishAfterExit(const Plan &plan, QString *why)
{
    Q_UNUSED(plan)
    if (why)
        *why = QStringLiteral("only on Windows");
    return false;
}

} // namespace uninstall
} // namespace qb
