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

#ifdef Q_OS_WIN
// Windows 0.104.0 (item 235): the program folder when it is one the program may remove: it holds the program file, and it is
// no drive's top and none of the user's own folders (home, Documents, Desktop, Downloads)
QString windowsProgramFolder()
{
    const QString forced = QB_TEST_ENV("QB_TEST_UNINSTALL_PROGRAM_DIR");
    const QString dir = clean(forced.isEmpty() ? launcher::appDir() : QDir::fromNativeSeparators(forced));
    if (dir.isEmpty() || QDir(dir).isRoot() || !QFileInfo::exists(dir + QLatin1String("/" QB_APP_ID ".exe")))
        return QString();
    for (QStandardPaths::StandardLocation l : {QStandardPaths::HomeLocation, QStandardPaths::DocumentsLocation,
                                               QStandardPaths::DesktopLocation, QStandardPaths::DownloadLocation})
        if (dir.compare(clean(QStandardPaths::writableLocation(l)), Qt::CaseInsensitive) == 0)
            return QString();
    return dir;
}

// a project folder inside the program folder (one or two levels down): it stays
bool isProjectFolder(const QString &dir)
{
    if (dir.endsWith(QLatin1String(".scriv"), Qt::CaseInsensitive))
        return true;
    return !QDir(dir).entryList({QStringLiteral("*") + QLatin1String(QB_PROJECT_FILE_SUFFIX), QStringLiteral("*.scrivx")},
                                QDir::Files | QDir::Hidden).isEmpty();
}

QStringList projectFoldersIn(const QString &folder)
{
    QStringList out;
    const QFileInfoList top = QDir(folder).entryInfoList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot);
    for (const QFileInfo &a : top) {
        if (pathsafety::isLink(a))
            continue;
        if (isProjectFolder(a.absoluteFilePath())) {
            out << clean(a.absoluteFilePath());
            continue;
        }
        for (const QFileInfo &b : QDir(a.absoluteFilePath()).entryInfoList(QDir::Dirs | QDir::Hidden | QDir::NoDotAndDotDot))
            if (!pathsafety::isLink(b) && isProjectFolder(b.absoluteFilePath()))
                out << clean(b.absoluteFilePath());
    }
    return out;
}
#endif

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
#ifdef Q_OS_WIN
    // Windows 0.104.0 (item 235): the program folder goes as well (the data folder is inside it); projects in it stay
    const QString programDir = windowsProgramFolder();
    if (!programDir.isEmpty()) {
        keep << projectFoldersIn(programDir);
        keep.removeDuplicates();
    }
#endif

    QStringList roots = {data};
    // the settings file, and its folder when it is the program's own ("~/.config/Quillbinder")
    const QString settings = clean(settingslayer::programFile());
    if (!settings.isEmpty()) {
        const QString dir = QFileInfo(settings).absolutePath();
        roots << (QFileInfo(dir).fileName() == QLatin1String(QB_APP_NAME) ? dir : settings);
    }
#ifndef Q_OS_WIN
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
#endif
#ifdef Q_OS_WIN
    if (!programDir.isEmpty())
        roots << programDir;
#endif
    roots.removeAll(QString());
    roots.removeDuplicates();
#ifndef Q_OS_WIN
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
#endif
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
#ifdef Q_OS_WIN
    if (!programDir.isEmpty()) {
        // the program file last (the plan named it among the folder's entries)
        out.program = programDir + QLatin1String("/" QB_APP_ID ".exe");
        out.remove.removeAll(out.program);
        out.remove << out.program;
    }
#endif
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
#ifdef Q_OS_WIN
    return plan.program.isEmpty() ? QString() : QFileInfo(plan.program).absolutePath();
#else
    Q_UNUSED(plan)
    return QString();
#endif
}

bool finishAfterExit(const Plan &plan, QString *why)
{
#ifdef Q_OS_WIN
    const QString dir = programFolder(plan);
    if (dir.isEmpty()) {
        if (why)
            *why = QStringLiteral("no program folder");
        return false;
    }
    auto quoted = [](const QString &p) {
        QString n = QDir::toNativeSeparators(p);
        n.replace(QLatin1Char('\''), QLatin1String("''"));
        return QLatin1Char('\'') + n + QLatin1Char('\'');
    };
    QStringList items;
    for (const QString &p : plan.remove) {
        bool guarded = plan.keep.contains(p);
        for (const QString &k : plan.keep)
            guarded |= inside(k, p);
        if (!guarded && (QFileInfo::exists(p) || pathsafety::isLink(QFileInfo(p))))
            items << quoted(p);
    }
    QStringList drop;   // removed only when empty, the innermost first
    drop << quoted(clean(dataDir())) << quoted(dir);
    // the helper: waits (at most two minutes) until no program of the folder runs, then removes the rest, each place up to five
    // times a second apart (an antivirus may still hold a file), then the empty folders; it never enters a place that stays
    const QString script = QStringLiteral(
        "$ErrorActionPreference = 'SilentlyContinue'\n"
        "$dir = %1\n"
        "$items = @(%2)\n"
        "$drop = @(%3)\n"
        "$until = (Get-Date).AddSeconds(120)\n"
        "while ((Get-Date) -lt $until) {\n"
        "  $busy = Get-Process | Where-Object { $_.Path -and $_.Path.StartsWith($dir + '\\', [System.StringComparison]::OrdinalIgnoreCase) }\n"
        "  if (-not $busy) { break }\n"
        "  Start-Sleep -Milliseconds 500\n"
        "}\n"
        "Start-Sleep -Milliseconds 500\n"
        // (item 319) a link (a junction) is removed itself: Windows PowerShell's Remove-Item -Recurse goes into it
        "foreach ($i in $items) { for ($n = 0; ($n -lt 5) -and (Test-Path -LiteralPath $i); $n++) { "
        "$x = Get-Item -LiteralPath $i -Force; "
        "if ($x.Attributes -band [IO.FileAttributes]::ReparsePoint) { $x.Delete() } else { Remove-Item -LiteralPath $i -Recurse -Force }; "
        "if (Test-Path -LiteralPath $i) { Start-Sleep -Seconds 1 } } }\n"
        "foreach ($d in $drop) { if ((Test-Path -LiteralPath $d) -and -not (Get-ChildItem -LiteralPath $d -Force)) { "
        "Remove-Item -LiteralPath $d -Force } }\n")
                               .arg(quoted(dir), items.join(QLatin1Char(',')), drop.join(QLatin1Char(',')));
    // -EncodedCommand: UTF-16 as base64 (any letters in the paths; no script file, so no execution policy applies)
    QByteArray utf16;
    for (const QChar c : script) {
        utf16.append(char(c.unicode() & 0xff));
        utf16.append(char(c.unicode() >> 8));
    }
    const QString encoded = QString::fromLatin1(utf16.toBase64());
    if (encoded.size() > 30000) {
        if (why)
            *why = QStringLiteral("too many places for the helper");
        return false;
    }
    QString exe = QStandardPaths::findExecutable(QStringLiteral("powershell.exe"));
    if (exe.isEmpty())
        exe = QStringLiteral("powershell.exe");
    const QStringList args = {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"), QStringLiteral("-WindowStyle"),
                              QStringLiteral("Hidden"), QStringLiteral("-EncodedCommand"), encoded};
    const QString test = QB_TEST_ENV("QB_TEST_UNINSTALL_HELPER");
    if (!test.isEmpty()) {
        // test builds: the script is written to that file instead of being started
        QFile f(test);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write(script.toUtf8());
        return true;
    }
    // (no console window: CREATE_NO_WINDOW; the helper runs in the temporary folder, never inside the folder it removes)
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments(args);
    proc.setWorkingDirectory(QDir::tempPath());
    proc.setCreateProcessArgumentsModifier([](QProcess::CreateProcessArguments *a) { a->flags |= 0x08000000; });
    if (!proc.startDetached()) {
        if (why)
            *why = QStringLiteral("PowerShell could not be started");
        return false;
    }
    return true;
#else
    Q_UNUSED(plan)
    if (why)
        *why = QStringLiteral("only on Windows");
    return false;
#endif
}

} // namespace uninstall
} // namespace qb
