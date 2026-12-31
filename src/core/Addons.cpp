#include "core/PathSafety.h"
#include "core/SafeSave.h"
#include "core/Addons.h"
#include "core/Launcher.h"
#include "core/Platform.h"
#include "core/Paths.h"
#include "core/Zip.h"
#include "text/TextUtil.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLockFile>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QTemporaryDir>
#include <QThread>
#include <memory>
#include <QJniEnvironment>
#include <QJniObject>
#include <QStandardPaths>
#include <QtCore/qcoreapplication_platform.h>

#include <algorithm>

#ifndef QB_RUNTIME_ID
#define QB_RUNTIME_ID "unknown"
#endif

namespace qb {
namespace addons {

// ------------------------------------------------------------------ helpers

namespace {
// 0.100.0 (item 145): while the program's own parts are installed, a part that was switched off stays switched off
// (the installer switches a package on, as the writer asked by installing it)
bool g_keepState = false;
} // namespace

// Android (0.91.3, 2026-11-16): add-ons keep program libraries, and Android loads libraries only from the app's own
// private folder (the shared storage, where dataDir() is, refuses to run code); the add-ons' data (models, settings)
// stays in dataDir()
QString addonsRoot()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QLatin1String("/addons");
}
// the installer's texts that only Android shows, in the program's language (no new texts in the shared
// translation): German when the German translation answers for one of the installer's own texts
QString androidSay(const char *english, const char *german)
{
    static const char probe[] = "The program update is incomplete.";
    return QCoreApplication::translate("qb::addons", probe) != QLatin1String(probe) ? QString::fromUtf8(german)
                                                                                     : QString::fromUtf8(english);
}
QString coreRoot() { return dataDir() + QLatin1String("/core"); }

int compareVersions(const QString &a, const QString &b)
{
    const QStringList pa = a.split(QLatin1Char('.')), pb = b.split(QLatin1Char('.'));
    for (int i = 0; i < qMax(pa.size(), pb.size()); ++i) {
        const int x = pa.value(i).toInt(), y = pb.value(i).toInt();
        if (x != y)
            return x < y ? -1 : 1;
    }
    return 0;
}

bool moveIntoPlace(const QString &from, const QString &to, int tries, int waitMs)
{
    Q_UNUSED(tries);
    Q_UNUSED(waitMs);
    return QDir().rename(from, to);
}

namespace {

QString tr(const char *s, const char *disambiguation = nullptr, int n = -1) { return QCoreApplication::translate("qb::addons", s, disambiguation, n); } // 0.70.0: the context lupdate gives these texts

bool safeRelativePath(const QString &p)
{
    // 0.64.1: the shared check (it also refuses drive letters and control characters)
    return !p.endsWith(QLatin1Char('/')) && pathsafety::isSafeRelative(p);
}

QStringList summarize(const QList<FileEntry> &files)
{
    int themes = 0, templates = 0, formats = 0, plugins = 0, dicts = 0, layouts = 0, scripts = 0, names = 0, tutorials = 0,
        mediaExtra = 0, other = 0;
    for (const FileEntry &f : files) {
        if (f.path.startsWith(QLatin1String("themes/")) && f.path.endsWith(QLatin1String(".json")))
            ++themes;
        else if (f.path.startsWith(QLatin1String("templates/")) && f.path.endsWith(QLatin1String(".zip")))
            ++templates;
        else if (f.path.startsWith(QLatin1String("compile-formats/")) && f.path.endsWith(QLatin1String(".json")))
            ++formats;
        else if (f.path.startsWith(QLatin1String("layouts/")) && f.path.endsWith(QLatin1String(".json")))
            ++layouts;
        else if (f.path.startsWith(QLatin1String("scripts/")) && f.path.endsWith(QLatin1String(".json")))
            ++scripts;
        else if (f.path.startsWith(QLatin1String("plugins/")))
            ++plugins;
        else if (f.path.startsWith(QLatin1String("dictionaries/")) && f.path.endsWith(QLatin1String(".dic")))
            ++dicts;
        else if (f.path.startsWith(QLatin1String("names/")) && f.path.endsWith(QLatin1String(".json")))
            ++names; // name lists of the name generator
        else if (f.path.startsWith(QLatin1String("tutorial/")) && f.path.endsWith(QLatin1String(".zip")))
            ++tutorials; // the interactive tutorial of 0.15 to 0.30, no longer used from 0.40 on
        else if (f.path.startsWith(QLatin1String("media-extra/lib/")))
            ++mediaExtra; // the full FFmpeg of "Extra Video and Audio Formats" (0.50)
        else if (f.path.startsWith(QLatin1String("names/")) || f.path.startsWith(QLatin1String("media-extra/")))
            continue; // licence texts
        else if (!f.path.startsWith(QLatin1String("dictionaries/")))
            ++other;
    }
    QStringList out;
    if (themes)
        out << tr("%Ln theme(s)", "", themes);
    if (templates)
        out << tr("%Ln project template(s)", "", templates);
    if (formats)
        out << tr("%Ln compile format(s)", "", formats);
    if (layouts)
        out << tr("%Ln layout(s)", "", layouts);
    if (scripts)
        out << tr("%Ln script format(s)", "", scripts);
    if (names)
        out << tr("%Ln name list(s)", "", names);
    if (plugins)
        out << tr("%Ln plugin file(s)", "", plugins);
    if (dicts)
        out << tr("%Ln dictionar(y|ies)", "", dicts);
    if (mediaExtra)
        out << tr("video and audio formats licensed under patents (for Media Playback 2.0 or newer)");
    if (tutorials)
        out << tr("the old interactive tutorial (no longer used; this add-on can be removed)");
    Q_UNUSED(other);
    return out;
}

QJsonObject readAddonState(bool *unreadable = nullptr)
{
    QFile f(addonsRoot() + QLatin1String("/state.json"));
    if (unreadable)
        *unreadable = false;
    if (!f.open(QIODevice::ReadOnly)) {
        if (unreadable)
            *unreadable = f.exists();
        return {};
    }
    return QJsonDocument::fromJson(f.readAll()).object();
}

// 0.92.0 (audit finding QBA-F05): with its result and reason (before: nothing came back, so a state that was not
// written was reported as set, and the old state was back after the restart, without a word). The old file stays
// when the write fails (QSaveFile). The tests can make it fail: QB_TEST_FAIL_STATE=addons.
bool writeAddonState(const QJsonObject &o, QString *error = nullptr)
{
    const QString file = addonsRoot() + QLatin1String("/state.json");
    QDir().mkpath(addonsRoot());
    QSaveFile f(file);
    if (QB_TEST_ENV("QB_TEST_FAIL_STATE") != QLatin1String("addons") && f.open(QIODevice::WriteOnly)
        && safesave::write(f, QJsonDocument(o).toJson()) >= 0 && safesave::commit(f))
        return true;
    if (error)
        *error = tr("Cannot write %1%2").arg(QDir::toNativeSeparators(file),
                                            f.errorString().isEmpty() || f.error() == QFileDevice::NoError
                                                ? QString() : QStringLiteral(": ") + f.errorString());
    return false;
}

QSet<QString> disabledIds()
{
    QSet<QString> s;
    for (const QJsonValue &v : readAddonState().value(QStringLiteral("disabled")).toArray())
        s.insert(v.toString());
    return s;
}

Manifest readManifestFile(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return Manifest::fromJson(QJsonDocument::fromJson(f.readAll()).object());
}

// Checks a package; appVersion is the newest program version that will be
// available after the surrounding bundle is installed.
PackageInfo inspectData(const QByteArray &data, const QString &appVersion, int depth)
{
    PackageInfo info;
    ZipReader zr(data);
    if (!zr.isValid()) {
        info.error = tr("This file is not a package (or it is damaged).");
        return info;
    }
    const QByteArray mj = zr.fileData(QStringLiteral("manifest.json"));
    QJsonParseError pe;
    const QJsonDocument doc = QJsonDocument::fromJson(mj, &pe);
    if (mj.isEmpty() || pe.error != QJsonParseError::NoError) {
        info.error = tr("The package has no readable description (manifest.json).");
        return info;
    }
    Manifest &m = info.manifest;
    m = Manifest::fromJson(doc.object());
    // 0.65.0 (audit F12): the signature over this description (which lists every file's checksum); one that does not
    // match is never installed
    const signing::Check sc = signing::checkManifest(mj, zr.fileData(QStringLiteral("manifest.sig")));
    info.signature = sc.state;
    info.signer = sc.signer;
    // 0.91.3: an add-on key vouches for add-ons only; a program update signed with one counts as not signed (and is
    // then refused like any unsigned program update)
    if (sc.state == signing::State::Valid && !sc.releaseKey && m.kind == QLatin1String("core")) {
        info.signature = signing::State::UnknownKey;
        info.signer.clear();
    }
    if (info.signature == signing::State::Invalid) {
        info.error = tr("The package's signature does not match: it was changed after it was signed, or it is damaged. "
                        "It cannot be installed; download it again from the project's release page.");
        return info;
    }
    static const QRegularExpression idRe(QStringLiteral("^[a-z0-9][a-z0-9._-]{1,63}$"));
    static const QRegularExpression verRe(QStringLiteral("^\\d+(\\.\\d+){0,3}$"));
    if (m.format != 1) {
        info.error = tr("The package was made for a newer version of the program.");
        return info;
    }
    if (!idRe.match(m.id).hasMatch() || !verRe.match(m.version).hasMatch() || m.name.isEmpty()
        || !(m.kind == QLatin1String("addon") || m.kind == QLatin1String("core") || m.kind == QLatin1String("bundle"))) {
        info.error = tr("The package description is incomplete.");
        return info;
    }
    // payload files
    for (const FileEntry &fe : m.files) {
        if (!safeRelativePath(fe.path)) {
            info.error = tr("The package contains an invalid file name: %1").arg(fe.path);
            return info;
        }
        const QByteArray fd = zr.fileData(QLatin1String("payload/") + fe.path);
        if (fd.size() != fe.size
            || QCryptographicHash::hash(fd, QCryptographicHash::Sha256).toHex() != fe.sha256.toLower()) {
            info.error = tr("The package is damaged (%1 does not match its checksum). Download it again.").arg(fe.path);
            return info;
        }
    }
    info.provides = summarize(m.files);

    if (m.kind == QLatin1String("addon")) {
        // libraries fit one system only (port, W2): a package names its system; Linux packages
        // made before that name none and carry .so files
        bool linuxLibs = false;
        for (const FileEntry &fe : m.files)
            linuxLibs = linuxLibs || fe.path.endsWith(QLatin1String(".so")) || fe.path.contains(QLatin1String(".so."));
        const QString made = !m.platform.isEmpty() ? m.platform : linuxLibs ? QStringLiteral("linux-x86_64") : QString();
        // (a package without libraries names no system and fits every one, as on Linux and Windows: themes, templates,
        // dictionaries; the system test's S-A07 found them refused, 2026-11-16)
        if (!made.isEmpty() && made != platform::packagePlatform()) {
            info.error = made.startsWith(QLatin1String("android"))
                             ? androidSay("This add-on was made for another kind of processor (%1); this tablet needs %2.",
                                          "Diese Erweiterung wurde für eine andere Art Prozessor gemacht (%1); dieses "
                                          "Tablet braucht %2.")
                                   .arg(made, platform::packagePlatform())
                             : androidSay("This add-on was made for another system (%1); it does not work on Android. "
                                          "Use its Android version.",
                                          "Diese Erweiterung wurde für ein anderes System gemacht (%1); unter Android "
                                          "läuft sie nicht. Nehmen Sie ihre Android-Version.")
                                   .arg(made.isEmpty() ? QStringLiteral("?") : made);
            return info;
        }
        if (!made.isEmpty() && made != platform::packagePlatform()) {
            info.error = made.startsWith(QLatin1String("windows"))
                             ? tr("This add-on was made for Windows; it does not work on this system.")
                             : tr("This add-on was made for Linux; it does not work on this system. Use its Windows version.");
            return info;
        }
        if (!m.minApp.isEmpty() && compareVersions(m.minApp, appVersion) > 0) {
            info.error = tr("This add-on needs program version %1 or newer (you have %2).").arg(m.minApp, appVersion);
            return info;
        }
        if (!fitsRuntime(m)) {
            info.error = tr("This add-on was built for the libraries of another program version (runtime \"%1\"; "
                            "this program has \"%2\"). Download the add-on's version for this program from the "
                            "release page of the project.")
                             .arg(m.runtime.isEmpty() ? tr("before 0.80.0") : m.runtime, QLatin1String(QB_RUNTIME_ID));
            return info;
        }
        const Manifest old = readManifestFile(addonsRoot() + QLatin1Char('/') + m.id + QLatin1String("/manifest.json"));
        if (!old.id.isEmpty() && isPart(m.id)) {
            info.note = tr("This replaces a part of the program (version %1).").arg(old.version);
        } else if (!old.id.isEmpty()) {
            const int c = compareVersions(m.version, old.version);
            info.note = c > 0   ? tr("Replaces version %1.").arg(old.version)
                        : c < 0 ? tr("Older than the installed version %1; it will replace it.").arg(old.version)
                                : tr("This version is already installed; it will be installed again.");
        }
    } else if (m.kind == QLatin1String("core")) {
        // Android (0.91.3): the program comes only as an APK; packages bring add-ons
        info.error = androidSay("This is a program update. On Android a new version of Quillbinder comes as a new APK; "
                                "packages can only bring add-ons.",
                                "Das ist eine Programmaktualisierung. Unter Android kommt eine neue Version von "
                                "Quillbinder als neue APK; Pakete können nur Erweiterungen bringen.");
        return info;
        if (m.runtime != QLatin1String(QB_RUNTIME_ID)) {
            info.error = tr("This program update does not fit your AppImage (it needs runtime \"%1\", you have \"%2\"). "
                            "A new AppImage is required.")
                             .arg(m.runtime, QLatin1String(QB_RUNTIME_ID));
            return info;
        }
        bool hasBinary = false;
        for (const FileEntry &fe : m.files)
            hasBinary = hasBinary || fe.path == (m.binary.isEmpty() ? platform::programFileName() : m.binary);
        if (!hasBinary) {
            info.error = tr("The program update is incomplete.");
            return info;
        }
        const int c = compareVersions(m.version, QStringLiteral(QB_APP_VERSION));
        if (depth > 0 && compareVersions(m.version, launcher::builtInVersion()) <= 0) {
            // in a bundle (an update with all add-ons, W3): the add-ons still go in, the program
            // update is left out, since the program already is this version or newer
            info.skip = true;
            info.note = tr("Program version %1 is already there; this part is left out.").arg(m.version);
            info.provides = QStringList{tr("program version %1 (already there)").arg(m.version)};
            return info;
        }
        if (compareVersions(m.version, launcher::builtInVersion()) <= 0) {
            info.error = tr("Your AppImage already contains version %1 or newer.").arg(m.version);
            return info;
        }
        info.note = c > 0   ? tr("Updates the program from %1 to %2.").arg(QStringLiteral(QB_APP_VERSION), m.version)
                    : c == 0 ? tr("This version is already running; it will be installed again.")
                             : tr("Older than the running version %1.").arg(QStringLiteral(QB_APP_VERSION));
        info.provides = QStringList{tr("program version %1").arg(m.version)};
    } else { // bundle
        if (depth > 0) {
            info.error = tr("Bundles cannot contain other bundles.");
            return info;
        }
        if (m.packages.isEmpty()) {
            info.error = tr("The bundle is empty.");
            return info;
        }
        // a program update inside the bundle counts for the add-ons' requirements
        QString newest = appVersion;
        QList<QByteArray> parts;
        for (const QString &name : m.packages) {
            if (!safeRelativePath(name)) {
                info.error = tr("The package contains an invalid file name: %1").arg(name);
                return info;
            }
            const QByteArray pd = zr.fileData(QLatin1String("packages/") + name);
            parts << pd;
            ZipReader pz(pd);
            const Manifest pm = Manifest::fromJson(QJsonDocument::fromJson(pz.fileData(QStringLiteral("manifest.json"))).object());
            if (pm.kind == QLatin1String("core") && compareVersions(pm.version, newest) > 0)
                newest = pm.version;
        }
        for (int i = 0; i < parts.size(); ++i) {
            PackageInfo pi = inspectData(parts.at(i), newest, depth + 1);
            if (!pi.isValid()) {
                info.error = tr("%1: %2").arg(pi.manifest.name.isEmpty() ? m.packages.at(i) : pi.manifest.name, pi.error);
                return info;
            }
            info.nested << pi;
        }
    }
    return info;
}

bool writeFiles(const ZipReader &zr, const Manifest &m, const QString &target, QString *error)
{
    for (const FileEntry &fe : m.files) {
        const QString path = target + QLatin1Char('/') + fe.path;
        QDir().mkpath(QFileInfo(path).absolutePath());
        const QByteArray fd = zr.fileData(QLatin1String("payload/") + fe.path);
        // 0.70.0 (audit A U-08): written, synced and checked like the project's files (a full disk at the wrong
        // moment left a cut-off library that the checksums in memory did not see)
        QString why;
        if (!safesave::writeFile(path, fd, &why)) {
            if (error)
                *error = tr("Cannot write %1: %2").arg(path, why);
            return false;
        }
        if (fe.executable)
            QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner
                                            | QFileDevice::ReadUser | QFileDevice::ExeUser | QFileDevice::ReadGroup
                                            | QFileDevice::ReadOther);
    }
    QString why;
    if (!safesave::writeFile(target + QLatin1String("/manifest.json"), QJsonDocument(m.toJson()).toJson(), &why)) {
        if (error)
            *error = tr("Cannot write %1: %2").arg(target + QLatin1String("/manifest.json"), why);
        return false;
    }
    // 0.70.0 (audit A U-07): the package's manifest and its signature as they came, so that the launcher can
    // check the origin of an installed program before every start (not only its checksum)
    const QByteArray signedManifest = zr.fileData(QStringLiteral("manifest.json"));
    const QByteArray signature = zr.fileData(QStringLiteral("manifest.sig"));
    if (!signedManifest.isEmpty() && !signature.isEmpty()) {
        if (!safesave::writeFile(target + QLatin1String("/package-manifest.json"), signedManifest, &why)
            || !safesave::writeFile(target + QLatin1String("/package-manifest.sig"), signature, &why)) {
            if (error)
                *error = tr("Cannot write the package's signature into %1: %2").arg(target, why);
            return false;
        }
    }
    return true;
}

// 0.65.0 (audit F18): a package (or every member of a bundle) is first written into a folder of its own beside its
// place and, for the program, started once; only when all of them are ready are they put in place, and when one of
// them cannot be, the ones placed before it are put back. Before, the members of a bundle were installed one by
// one, and a failure halfway left the first ones installed.
struct Prepared {
    Manifest m;
    PackageInfo info;
    QString target, tmp;
    bool core = false;
};

bool prepare(const QByteArray &data, const PackageInfo &info, QList<Prepared> *out, QStringList *log, QString *error)
{
    const Manifest &m = info.manifest;
    ZipReader zr(data);
    if (m.kind == QLatin1String("bundle")) {
        // add-ons first, the program update last
        QList<int> order;
        for (int i = 0; i < info.nested.size(); ++i)
            if (info.nested.at(i).manifest.kind != QLatin1String("core"))
                order << i;
        for (int i = 0; i < info.nested.size(); ++i)
            if (info.nested.at(i).manifest.kind == QLatin1String("core"))
                order << i;
        for (int i : order) {
            if (info.nested.at(i).skip) {
                if (log)
                    log->append(info.nested.at(i).note);
                continue;
            }
            const QByteArray pd = zr.fileData(QLatin1String("packages/") + m.packages.at(i));
            if (!prepare(pd, info.nested.at(i), out, log, error))
                return false;
        }
        return true;
    }
    Prepared p;
    p.m = m;
    p.info = info;
    p.core = m.kind == QLatin1String("core");
    const QString root = p.core ? coreRoot() : addonsRoot();
    const QString name = p.core ? m.version : m.id;
    p.target = root + QLatin1Char('/') + name;
    p.tmp = root + QLatin1String("/.new-") + name;
    qb::pathsafety::removeTree(p.tmp);
    if (!QDir().mkpath(p.tmp)) {
        if (error)
            *error = tr("Cannot create %1").arg(p.tmp);
        return false;
    }
    out->append(p); // its folder goes again when anything fails
    if (!writeFiles(zr, m, p.tmp, error))
        return false;
    if (p.core && !launcher::selfTest(p.tmp, m.binary.isEmpty() ? platform::programFileName() : m.binary, error))
        return false;
    return true;
}

bool finish(const Prepared &p, QStringList *log, bool *restart, QString *error)
{
    const Manifest &m = p.m;
    if (p.core) {
        QJsonObject st = launcher::readState();
        // remember the version in use, to return to it if the new one fails
        const QString before = st.value(QStringLiteral("active")).toString();
        if (before != m.version) {
            if (before.isEmpty())
                st.remove(QStringLiteral("previous"));
            else
                st.insert(QStringLiteral("previous"), before);
        }
        st.insert(QStringLiteral("active"), m.version);
        st.insert(QStringLiteral("attempts"), 0);
        st.remove(QStringLiteral("notice"));
        // 0.92.0 (QBA-F05): an install whose state was not written is not reported as done
        QString why;
        if (!launcher::writeState(st, &why)) {
            if (error)
                *error = tr("Program version %1 was unpacked, but it could not be set as the version to start (%2). "
                            "The version in use stays. Free some space or check the folder, then install it again.")
                             .arg(m.version, why);
            return false;
        }
        if (restart)
            *restart = true;
        if (log)
            *log << tr("Program version %1 installed. It starts the next time you open the program.").arg(m.version);
    } else {
        QString why;
        if (!g_keepState && !setEnabled(m.id, true, &why)) {   // 0.92.0 (QBA-F05)
            if (error)
                *error = tr("Add-on \"%1\" was unpacked, but it could not be switched on (%2). Free some space or check "
                            "the folder, then switch it on in the Add-on Manager.").arg(m.name, why);
            return false;
        }
        bool plugins = false;
        for (const FileEntry &fe : m.files)
            plugins = plugins || fe.path.startsWith(QLatin1String("plugins/"))
                      || fe.path.startsWith(QLatin1String("dictionaries/"));
        if (plugins && restart)
            *restart = true;
        if (log)
            *log << tr("Add-on \"%1\" %2 installed (%3).")
                        .arg(m.name, m.version, p.info.provides.isEmpty() ? tr("no content") : p.info.provides.join(QLatin1String(", ")));
    }
    return true;
}

bool installData(const QByteArray &data, const PackageInfo &info, QStringList *log, QString *error, bool *restart)
{
    QList<Prepared> prepared;
    auto cleanTmp = [&prepared] {
        for (const Prepared &p : std::as_const(prepared))
            qb::pathsafety::removeTree(p.tmp);
    };
    if (!prepare(data, info, &prepared, log, error)) {
        cleanTmp();
        return false;
    }
    // 0.64.1 (audit S-4): an installed version moves aside first and goes only once the new one is in place
    struct Placed { QString target, aside; };
    QList<Placed> placed;
    // 0.92.0 (audit finding QBA-U05): the way back looks at what it does. Before, a version that could not be put
    // back stayed in "<target>.old-<process number>" and the message named only the first failure. Now the message
    // also says what was left where. (The tests can make a move fail: QB_TEST_FAIL_RENAME holds a part of the source's
    // path and, behind a "|", how many moves of it still work.)
    QStringList left;
    auto move = [](const QString &from, const QString &to) {
        const QString fakeSwitch = QB_TEST_ENV("QB_TEST_FAIL_RENAME");
        if (!fakeSwitch.isEmpty()) {
            static QString last;
            static int moved = 0;
            if (fakeSwitch != last) {   // a new value of the switch counts anew
                last = fakeSwitch;
                moved = 0;
            }
            const QStringList fake = fakeSwitch.split(QLatin1Char('|'));
            if (from.contains(fake.first()) && moved++ >= fake.value(1).toInt())
                return false;
        }
        return QDir().rename(from, to);
    };
    auto backOne = [&left, &move](const QString &target, const QString &aside) {
        if (QFileInfo::exists(target) && !qb::pathsafety::removeTree(target)) {
            left << tr("%1 could not be removed").arg(QDir::toNativeSeparators(target));
            if (!aside.isEmpty())
                left << tr("the version installed before is in %1").arg(QDir::toNativeSeparators(aside));
            return;
        }
        if (!aside.isEmpty() && !move(aside, target))
            left << tr("the version installed before could not be put back and is in %1 (rename that folder to \"%2\")")
                        .arg(QDir::toNativeSeparators(aside), QFileInfo(target).fileName());
    };
    auto putBack = [&placed, &backOne] {
        for (int i = int(placed.size()) - 1; i >= 0; --i)
            backOne(placed.at(i).target, placed.at(i).aside);
    };
    auto tellLeft = [&left, error] {
        if (error && !left.isEmpty())
            *error += QStringLiteral("\n\n") + tr("Not everything could be put back as it was: %1.").arg(left.join(QLatin1String("; ")));
    };
    for (const Prepared &p : std::as_const(prepared)) {
        const QString aside = p.target + QStringLiteral(".old-") + QString::number(QCoreApplication::applicationPid());
        qb::pathsafety::removeTree(aside);
        const bool hadOld = QFileInfo::exists(p.target);
        // (Windows 0.93.0, item 33: the installed version's folder moves aside with the same tries as the new one
        // moves into place, for a file that a virus scanner or the indexer holds for a moment; on Linux moveIntoPlace
        // is the one rename it was before)
        const bool asideOk = !hadOld
            || (QB_TEST_ENV("QB_TEST_FAIL_RENAME").isEmpty() ? moveIntoPlace(p.target, aside) : move(p.target, aside));
        if (!asideOk) {
            if (error)
                *error = tr("Cannot replace %1").arg(p.target);
            putBack();
            tellLeft();
            cleanTmp();
            return false;
        }
        // (Windows 0.92.0: the new version's folder gets its tries, see moveIntoPlace; a move the tests make fail is
        // made once, as before)
        const bool moved = QB_TEST_ENV("QB_TEST_FAIL_RENAME").isEmpty() ? moveIntoPlace(p.tmp, p.target) : move(p.tmp, p.target);
        if (!moved) {
            if (error)
                *error = tr("Cannot create %1").arg(p.target);
            if (hadOld)
                backOne(p.target, aside);
            putBack();
            tellLeft();
            cleanTmp();
            return false;
        }
        placed << Placed{p.target, hadOld ? aside : QString()};
    }
    for (const Placed &pl : std::as_const(placed))
        if (!pl.aside.isEmpty())
            qb::pathsafety::removeTree(pl.aside);
    // 0.92.0 (QBA-F05): the state is written last; when that fails the install is told as failed (the files stay,
    // and installing again or switching the add-on on finishes it)
    for (const Prepared &p : std::as_const(prepared))
        if (!finish(p, log, restart, error))
            return false;
    return true;
}

} // namespace

QString packageDisplayName(const QString &file)
{
    QString fallback = QFileInfo(file).fileName();
    fallback.remove(QLatin1String(".qbpkg"));
    ZipReader zr(file);
    if (!zr.isValid())
        return fallback;
    const Manifest m = Manifest::fromJson(QJsonDocument::fromJson(zr.fileData(QStringLiteral("manifest.json"))).object());
    return m.name.isEmpty() ? fallback : m.name;
}

// ------------------------------------------------------------------ manifest

QJsonObject Manifest::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("format"), format);
    o.insert(QStringLiteral("id"), id);
    o.insert(QStringLiteral("name"), name);
    o.insert(QStringLiteral("version"), version);
    o.insert(QStringLiteral("kind"), kind);
    if (!description.isEmpty())
        o.insert(QStringLiteral("description"), description);
    if (!author.isEmpty())
        o.insert(QStringLiteral("author"), author);
    if (!whatsNew.isEmpty())
        o.insert(QStringLiteral("whatsNew"), QJsonArray::fromStringList(whatsNew));
    if (!details.isEmpty())
        o.insert(QStringLiteral("details"), QJsonArray::fromStringList(details));
    if (!minApp.isEmpty())
        o.insert(QStringLiteral("minApp"), minApp);
    if (!runtime.isEmpty())
        o.insert(QStringLiteral("runtime"), runtime);
    if (!binary.isEmpty())
        o.insert(QStringLiteral("binary"), binary);
    if (!platform.isEmpty())
        o.insert(QStringLiteral("platform"), platform);
    QJsonArray fa;
    for (const FileEntry &fe : files) {
        QJsonObject f;
        f.insert(QStringLiteral("path"), fe.path);
        f.insert(QStringLiteral("sha256"), QString::fromLatin1(fe.sha256));
        f.insert(QStringLiteral("size"), fe.size);
        if (fe.executable)
            f.insert(QStringLiteral("executable"), true);
        fa.append(f);
    }
    if (!fa.isEmpty())
        o.insert(QStringLiteral("files"), fa);
    if (!packages.isEmpty())
        o.insert(QStringLiteral("packages"), QJsonArray::fromStringList(packages));
    return o;
}

Manifest Manifest::fromJson(const QJsonObject &o)
{
    Manifest m;
    m.format = o.value(QStringLiteral("format")).toInt(0);
    m.id = o.value(QStringLiteral("id")).toString();
    m.name = o.value(QStringLiteral("name")).toString();
    m.version = o.value(QStringLiteral("version")).toString();
    m.kind = o.value(QStringLiteral("kind")).toString();
    m.description = o.value(QStringLiteral("description")).toString();
    m.author = o.value(QStringLiteral("author")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("whatsNew")).toArray())
        m.whatsNew << v.toString();
    for (const QJsonValue &v : o.value(QStringLiteral("details")).toArray())
        m.details << v.toString();
    m.minApp = o.value(QStringLiteral("minApp")).toString();
    m.runtime = o.value(QStringLiteral("runtime")).toString();
    m.binary = o.value(QStringLiteral("binary")).toString();
    m.platform = o.value(QStringLiteral("platform")).toString();
    for (const QJsonValue &v : o.value(QStringLiteral("files")).toArray()) {
        const QJsonObject f = v.toObject();
        FileEntry fe;
        fe.path = f.value(QStringLiteral("path")).toString();
        fe.sha256 = f.value(QStringLiteral("sha256")).toString().toLatin1();
        fe.size = qint64(f.value(QStringLiteral("size")).toDouble());
        fe.executable = f.value(QStringLiteral("executable")).toBool();
        m.files << fe;
    }
    for (const QJsonValue &v : o.value(QStringLiteral("packages")).toArray())
        m.packages << v.toString();
    return m;
}

// ------------------------------------------------------------------ inspect / install

bool PackageInfo::trusted() const
{
    if (manifest.kind != QLatin1String("bundle"))
        return signature == signing::State::Valid;
    bool any = false;
    for (const PackageInfo &n : nested) {
        if (n.skip)
            continue;
        if (!n.trusted())
            return false;
        any = true;
    }
    return any;
}

bool PackageInfo::hasProgramUpdate() const
{
    if (manifest.kind == QLatin1String("core"))
        return !skip;
    for (const PackageInfo &n : nested)
        if (n.hasProgramUpdate())
            return true;
    return false;
}

QString trustProblem(const PackageInfo &info, Unsigned policy)
{
    bool relaxed = false;
#ifdef QB_TEST_SWITCHES
    // builds with the tests: the suites install packages they make themselves (QB_REQUIRE_SIGNED checks the rule)
    if (!qEnvironmentVariableIsSet("QB_REQUIRE_SIGNED")) {
        policy = Unsigned::AllowAll;
        relaxed = true;
    }
#endif
    // 0.100.0 (audit BUILTIN-10): a package that is not signed by the Quillbinder project never takes the place of a part of the
    // program, not even after the warning (the parts come from the program's own folders; these install with g_keepState set)
    if (!g_keepState && !relaxed) {
        QList<const PackageInfo *> todo{&info};
        while (!todo.isEmpty()) {
            const PackageInfo *p = todo.takeFirst();
            for (const PackageInfo &n : p->nested)
                todo << &n;
            if (p->manifest.kind == QLatin1String("addon") && isBuiltin(p->manifest.id) && !p->trusted())
                return tr("\"%1\" is a part of the program. A package that is not signed by the Quillbinder project cannot replace it.")
                    .arg(p->manifest.name);
        }
    }
    if (policy == Unsigned::AllowAll)
        return QString();
    // the parts to look at: the package itself, or the parts of a bundle that are installed
    QList<PackageInfo> parts;
    if (info.manifest.kind == QLatin1String("bundle")) {
        for (const PackageInfo &n : info.nested)
            if (!n.skip)
                parts << n;
    } else {
        parts << info;
    }
    for (const PackageInfo &p : std::as_const(parts)) {
        if (p.trusted())
            continue;
        // 0.100.0 (audit BUILTIN-10): a package that is not signed by the project never takes the place of a part of the program
        // (the parts come from the program's own folders; these install with g_keepState set)
        if (p.manifest.kind == QLatin1String("core"))
            return tr("This program update is not signed by the Quillbinder project, so it is not installed. Program "
                      "updates are installed only with the project's signature; download the update from the project's "
                      "release page.");
        if (policy == Unsigned::Refuse)
            return tr("\"%1\" is not signed by the Quillbinder project. To install it anyway from the command line, add "
                      "--allow-unsigned.")
                .arg(p.manifest.name);
    }
    return QString();
}

PackageInfo inspect(const QByteArray &data)
{
    // QB_TEST_APP_VERSION (test builds only): a suite that installs a package made for the next program version before the
    // version number is raised
    const QString pretend = QB_TEST_ENV("QB_TEST_APP_VERSION");
    return inspectData(data, pretend.isEmpty() ? QStringLiteral(QB_APP_VERSION) : pretend, 0);
}

PackageInfo inspect(const QString &file)
{
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) {
        PackageInfo info;
        info.error = tr("Cannot read %1").arg(file);
        return info;
    }
    if (f.size() > 400 * 1024 * 1024) {
        PackageInfo info;
        info.error = tr("The file is too large to be a package.");
        return info;
    }
    return inspect(f.readAll());
}

namespace {

// (Android 0.100.0, audit ANDROIDPKG-4) every APK of a version has its own build number (in Android's version code), and
// a new APK of the same version may carry changed parts: the APK's stamp is the version, the version code and the time
// Android installed it, so that each new APK copies and installs its own parts
QString apkStamp()
{
    static const QString stamp = [] {
        qint64 code = 0, updated = 0;
        const QJniObject context = QNativeInterface::QAndroidApplication::context();
        if (context.isValid()) {
            QJniEnvironment env;
            const QJniObject manager = context.callObjectMethod("getPackageManager", "()Landroid/content/pm/PackageManager;");
            const QJniObject name = context.callObjectMethod("getPackageName", "()Ljava/lang/String;");
            const QJniObject info = manager.isValid() && name.isValid()
                ? manager.callObjectMethod("getPackageInfo", "(Ljava/lang/String;I)Landroid/content/pm/PackageInfo;",
                                           name.object<jstring>(), jint(0))
                : QJniObject();
            if (env.checkAndClearExceptions() || !info.isValid()) {
                qWarning("addons: the APK's version code cannot be read; the parts follow the version only");
            } else {
                code = info.getField<jint>("versionCode");
                updated = info.getField<jlong>("lastUpdateTime");
            }
        }
        return QStringLiteral(QB_APP_VERSION) + QLatin1Char('-') + QString::number(code) + QLatin1Char('-') + QString::number(updated);
    }();
    return stamp;
}
QString markerFor(const char *prefix) { return dataDir() + QLatin1Char('/') + QLatin1String(prefix) + apkStamp(); }

// the package's manifest, read without unpacking it
Manifest packageManifest(const QString &file)
{
    ZipReader zr(file);
    if (!zr.isValid())
        return {};
    return Manifest::fromJson(QJsonDocument::fromJson(zr.fileData(QStringLiteral("manifest.json"))).object());
}

// 0.100.0 (audit BUILTIN-10/11): the file in an add-on's folder that says "this copy was installed from the program's own folder"
QString partMarkFile(const QString &id) { return addonsRoot() + QLatin1Char('/') + id + QLatin1String("/.builtin-part"); }

// 0.100.0 (audit BUILTIN-11): the program version whose set of parts is installed (written when a program installed its own set)
QString partsForFile() { return dataDir() + QLatin1String("/builtin-parts-for"); }

bool partsAreCurrent()
{
    QFile f(partsForFile());
    return f.open(QIODevice::ReadOnly) && QString::fromUtf8(f.readAll()).trimmed() == QLatin1String(QB_APP_VERSION);
}

// are the files of an installed add-on all there, with their sizes (audit BUILTIN-4: a part with a damaged library is not "there")
bool filesIntact(const Manifest &have)
{
    for (const FileEntry &fe : have.files) {
        const QFileInfo fi(addonsRoot() + QLatin1Char('/') + have.id + QLatin1Char('/') + fe.path);
        if (!fi.isFile() || fi.size() != fe.size)
            return false;
    }
    return true;
}

enum class Mode { Bundled, PartsFill, PartsExact };

// 0.114.0: how often in a row the parts could not be installed in this version (after the second time a start leaves them alone and
// "Repair Parts" tries again)
QString failedFileFor(Mode mode)
{
    return dataDir() + QLatin1String(mode == Mode::Bundled ? "/full-addons-failed-" : "/builtin-addons-failed-") + QStringLiteral(QB_APP_VERSION);
}

int failedCount(Mode mode)
{
    QFile f(failedFileFor(mode));
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()).trimmed().toInt() : 0;
}

int countFailure(Mode mode)
{
    const int n = failedCount(mode) + 1;
    QFile f(failedFileFor(mode));
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(QByteArray::number(n) + "\n");
    return n;
}

// a part of the program that is installed already: installing it again would change nothing. A copy that does not come from the
// program's own folder (an add-on of the same id that was installed from a file) is no part and never keeps the real one out.
// Fill: a part of the program that is newer than this one stays (the pre-run of an AppImage must not undo a program update's
// parts); exact: the installed set is the one of the running program, in either direction (audit BUILTIN-11).
bool partIsThere(const Manifest &m, Mode mode)
{
    const Manifest have = readManifestFile(addonsRoot() + QLatin1Char('/') + m.id + QLatin1String("/manifest.json"));
    if (have.id.isEmpty() || !filesIntact(have))
        return false;
    const int c = compareVersions(have.version, m.version);
    if (c > 0)
        return mode == Mode::PartsFill && QFile::exists(partMarkFile(m.id));
    if (c < 0 || have.files.size() != m.files.size())
        return false;
    for (int i = 0; i < have.files.size(); ++i)
        if (have.files.at(i).path != m.files.at(i).path || have.files.at(i).sha256 != m.files.at(i).sha256)
            return false;
    return true;
}

QByteArray fileSha256(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash h(QCryptographicHash::Sha256);
    h.addData(&f);
    return h.result().toHex();
}

// 0.100.0 (audit BUILTIN-3): the folder of a program update lies in the data folder, where nothing checks it again after the
// install; its packages must be the files of the update's manifest (whose program file the launcher checks against the signature)
bool isUpdateFolder(const QString &dir)
{
    return launcher::isOverlay() && QDir::cleanPath(dir) == QDir::cleanPath(QCoreApplication::applicationDirPath() + QStringLiteral("/builtin-addons"));
}

// the problem with a package of a folder of parts, or empty
QString partPackageProblem(const QFileInfo &fi, const Manifest &pm, const QHash<QString, QByteArray> *signedHashes)
{
    if (pm.id.isEmpty() || pm.kind != QLatin1String("addon") || !isBuiltin(pm.id) || fi.fileName() != pm.id + QLatin1String(".qbpkg"))
        return tr("%1 is not a part of the program.").arg(fi.fileName());
    if (signedHashes) {
        const QByteArray want = signedHashes->value(QStringLiteral("builtin-addons/") + fi.fileName());
        if (want.isEmpty() || fileSha256(fi.absoluteFilePath()) != want)
            return tr("%1 is not the file of the program update that carried it.").arg(fi.fileName());
    }
    return QString();
}

QString lockFileName() { return dataDir() + QLatin1String("/.builtin-parts.lock"); }

// 0.100.0 (audit BUILTIN-9): two processes (a second click, a tool shortcut) never install at the same time; the second one waits
std::unique_ptr<QLockFile> lockParts(QString *error)
{
    QDir().mkpath(dataDir());
    auto lock = std::make_unique<QLockFile>(lockFileName());
    lock->setStaleLockTime(30 * 60 * 1000);
    if (lock->tryLock(10 * 60 * 1000))
        return lock;
    // (audit ANDROIDCODE-4) a lock that cannot be made at all is a folder that cannot be written, not a second copy
    if (error)
        *error = lock->error() == QLockFile::LockFailedError
            ? tr("Another copy of the program is installing the parts of the program.")
            : tr("The parts of the program cannot be installed: %1 cannot be written.").arg(QDir::toNativeSeparators(dataDir()));
    return nullptr;
}

// one package of the program's own folders: a part that the writer switched off stays switched off, and the copy is marked as a part
bool installPart(const QString &file, const QString &id, QStringList *log, QString *error)
{
    bool restart = false;
    g_keepState = true;
    const bool ok = install(file, log, error, &restart, Unsigned::AllowAll);
    g_keepState = false;
    if (ok && (isBuiltin(id) || isBundled(id)))
        QFile(partMarkFile(id)).open(QIODevice::WriteOnly);
    return ok;
}

bool installFolder(const QString &dir, const QString &marker, Mode mode, QStringList *log, QString *error,
                   const std::function<void(int, int, const QString &, qint64)> &progress)
{
    const bool parts = mode != Mode::Bundled;
    const QFileInfoList packages = QDir(dir).entryInfoList({QStringLiteral("*.qbpkg")}, QDir::Files, QDir::Name);
    auto due = [&] { return !QFile::exists(marker) || (mode == Mode::PartsExact && !partsAreCurrent()); };
    if (packages.isEmpty() || !due())
        return true;
    // (the second process waits, then finds the marker)
    const std::unique_ptr<QLockFile> lock = lockParts(error);
    if (!lock)
        return false;
    if (!due())
        return true;
    QHash<QString, QByteArray> signedHashes;
    const bool checkHashes = parts && isUpdateFolder(dir);
    if (checkHashes) {
        const Manifest um = readManifestFile(QCoreApplication::applicationDirPath() + QStringLiteral("/manifest.json"));
        for (const FileEntry &fe : um.files)
            signedHashes.insert(fe.path, fe.sha256);
    }
    bool ok = true;
    bool keptNewer = false;
    qint64 doneBytes = 0;
    int done = 0;
    for (const QFileInfo &fi : packages) {
        if (progress)
            progress(done, int(packages.size()), packageDisplayName(fi.absoluteFilePath()), doneBytes);
        QString err;
        bool skip = false;
        const Manifest pm = packageManifest(fi.absoluteFilePath());
        if (!parts && isBundled(pm.id) && partIsThere(pm, Mode::PartsExact)) {
            // 0.114.0: the engines are parts of the program, too: one that is there with this version's files is not unpacked again
            QFile(partMarkFile(pm.id)).open(QIODevice::WriteOnly);
            if (log)
                *log << tr("Part \"%1\" is there already.").arg(pm.name);
            skip = true;
        }
        if (parts) {
            err = partPackageProblem(fi, pm, checkHashes ? &signedHashes : nullptr);
            if (!err.isEmpty()) {
                ok = false;
                if (error)
                    *error += (error->isEmpty() ? QString() : QStringLiteral("\n")) + err;
                skip = true;
            } else {
                skip = partIsThere(pm, mode);
                if (skip) {
                    if (log)
                        *log << tr("Part \"%1\" is there already.").arg(pm.name);
                    QFile(partMarkFile(pm.id)).open(QIODevice::WriteOnly);
                    keptNewer = keptNewer || compareVersions(readManifestFile(addonsRoot() + QLatin1Char('/') + pm.id + QLatin1String("/manifest.json")).version, pm.version) > 0;
                }
            }
        }
        if (!skip && !installPart(fi.absoluteFilePath(), pm.id, log, &err)) {
            ok = false;
            if (error)
                *error += (error->isEmpty() ? QString() : QStringLiteral("\n")) + fi.fileName() + QStringLiteral(": ") + err;
        }
        doneBytes += fi.size();
        ++done;
    }
    if (progress)
        progress(done, int(packages.size()), QString(), doneBytes);
    // audit BUILTIN-4: a part that fails again and again is not tried at every start (a window each time, the program started
    // twice): after the second failed start the set counts as done; the writer is told, and "Repair Parts" tries again
    bool gaveUp = false;
    if (!ok)
        gaveUp = countFailure(mode == Mode::Bundled ? mode : Mode::PartsExact) >= 2 && parts;
    else
        QFile::remove(failedFileFor(mode));
    if (ok || gaveUp) {
        QDir().mkpath(dataDir());
        QFile m(marker);
        if (m.open(QIODevice::WriteOnly))
            m.write(QB_APP_VERSION "\n");
        // the set of this program is complete (a fill-in run that left a newer part alone has not made it)
        if (parts && (gaveUp || mode == Mode::PartsExact || !keptNewer)) {
            QFile pf(partsForFile());
            if (pf.open(QIODevice::WriteOnly | QIODevice::Truncate))
                pf.write(QB_APP_VERSION "\n");
        }
    }
    return ok;
}

bool folderDue(const QString &dir, const QString &marker, int *count, qint64 *bytes, bool exact = false)
{
    const QFileInfoList packages = QDir(dir).entryInfoList({QStringLiteral("*.qbpkg")}, QDir::Files, QDir::Name);
    qint64 total = 0;
    for (const QFileInfo &fi : packages)
        total += fi.size();
    if (count)
        *count = int(packages.size());
    if (bytes)
        *bytes = total;
    return !packages.isEmpty() && (!QFile::exists(marker) || (exact && !partsAreCurrent()));
}

} // namespace

bool isPart(const QString &id) { return (isBuiltin(id) || isBundled(id)) && QFile::exists(partMarkFile(id)); }

bool installBundledDue(const QString &dir, int *count, qint64 *bytes)
{
    return folderDue(dir, markerFor("full-addons-installed-"), count, bytes);
}

bool installBundled(const QString &dir, QStringList *log, QString *error,
                    const std::function<void(int, int, const QString &, qint64)> &progress)
{
    return installFolder(dir, markerFor("full-addons-installed-"), Mode::Bundled, log, error, progress);
}

// ---- 0.100.0 (item 145): the parts of the program

QStringList builtinIds()
{
    return {QStringLiteral("format-paperback-a5"), QStringLiteral("import-web"), QStringLiteral("import-word97"),
            QStringLiteral("media-playback"), QStringLiteral("scriptwriting-pack"), QStringLiteral("speech-transcription"),
            QStringLiteral("sticky-notes"), QStringLiteral("template-memoir"), QStringLiteral("themes-extra"),
            QStringLiteral("tool-name-generator"), QStringLiteral("tool-scratch-pad"), QStringLiteral("tool-story-arc"),
            QStringLiteral("tool-text-statistics"),
            QStringLiteral("translation-proofreading"),
            // 1.0 (item 164): libqbwan, Live Sync over the internet; a package on Linux only (Windows: qbwan.dll beside the
            // program, Android: in the APK), so the id never comes up there
            QStringLiteral("wan-sync")};
}

// ---- 0.114.0: the engines and what else comes beside those parts

QStringList bundledIds()
{
    return {QStringLiteral("ai-engine"), QStringLiteral("handwriting-engine"), QStringLiteral("media-extra-formats"),
            QStringLiteral("transcription-model"), QStringLiteral("voice-engine")};
}

bool isBundled(const QString &id) { return bundledIds().contains(id); }

// Android: the engines and "Transcription Model" lie in the APK, whose own signature covers them (packaging/android/android-ci.sh)
QString bundledFolder()
{
    QString d = QB_TEST_ENV("QB_BUNDLED_ADDONS");
    if (d.isEmpty())
        d = QStringLiteral("assets:/full-addons");
    return QDir(d).exists() ? d : QString();
}

QString bundledPackage(const QString &id)
{
    const QString dir = bundledFolder();
    if (dir.isEmpty())
        return QString();
    // (in the APK a package is known by its name, "ai-engine-android-arm64.qbpkg" or "transcription-model.qbpkg": to read the manifest
    // out of a large packed asset takes about as long as to install it)
    const bool inApk = dir.startsWith(QLatin1String("assets:"));
    for (const QFileInfo &fi : QDir(dir).entryInfoList({QStringLiteral("*.qbpkg")}, QDir::Files, QDir::Name)) {
        const QString name = fi.fileName(), file = dir + QLatin1Char('/') + name;
        if (inApk ? name == id + QLatin1String(".qbpkg") || name.startsWith(id + QLatin1String("-android-")) : packageManifest(file).id == id)
            return file;
    }
    return QString();
}

bool isIntact(const QString &id)
{
    const Manifest have = readManifestFile(addonsRoot() + QLatin1Char('/') + id + QLatin1String("/manifest.json"));
    return have.id == id && filesIntact(have);
}

QStringList bundledMissing()
{
    QStringList out;
    if (bundledFolder().isEmpty())
        return out;
    for (const QString &id : bundledIds())
        if (!isIntact(id) && !bundledPackage(id).isEmpty())
            out << id;
    return out;
}

QStringList bundledDue()
{
    // (failed twice in this version: not at every start again; "Repair Parts" tries it)
    return failedCount(Mode::Bundled) >= 2 ? QStringList() : bundledMissing();
}

bool putBundledBack(const QStringList &ids, QStringList *log, QString *error,
                    const std::function<void(int, int, const QString &, qint64)> &progress)
{
    QStringList files;
    for (const QString &id : ids)
        files << bundledPackage(id);
    const std::unique_ptr<QLockFile> lock = lockParts(error);
    if (!lock)
        return false;
    bool ok = true;
    qint64 doneBytes = 0;
    for (int i = 0; i < ids.size(); ++i) {
        QString file = files.at(i);
        const qint64 size = QFileInfo(file).size();
        QString why;
        // Android: out of the APK into a folder of its own with a random name first (a package is read as a file of the file system)
        std::unique_ptr<QTemporaryDir> copy;
        if (file.startsWith(QLatin1String("assets:"))) {
            copy = std::make_unique<QTemporaryDir>(QDir::tempPath() + QStringLiteral("/quillbinder-part-XXXXXX"));
            const QString to = copy->filePath(QFileInfo(file).fileName());
            if (!copy->isValid() || !QFile::copy(file, to))
                why = tr("The part \"%1\" could not be taken out of the app. Is there enough free storage?").arg(ids.at(i));
            file = to;
        }
        if (progress)
            progress(i, int(ids.size()), file.isEmpty() || !why.isEmpty() ? ids.at(i) : packageDisplayName(file), doneBytes);
        if (why.isEmpty() && file.isEmpty())
            why = tr("This copy of the program does not carry the part \"%1\".").arg(ids.at(i));
        else if (why.isEmpty() && !installPart(file, ids.at(i), log, &why) && why.isEmpty())
            why = tr("Cannot read %1").arg(file);
        if (!why.isEmpty()) {
            ok = false;
            if (error)
                *error += (error->isEmpty() ? QString() : QStringLiteral("\n")) + why;
        }
        doneBytes += size;
    }
    if (progress)
        progress(int(ids.size()), int(ids.size()), QString(), doneBytes);
    if (ok)
        QFile::remove(failedFileFor(Mode::Bundled));
    else
        countFailure(Mode::Bundled);
    return ok;
}

QHash<QString, QString> replacedIds()
{
    return {{QStringLiteral("private-sticky-notes"), QStringLiteral("sticky-notes")}};
}

bool isBuiltin(const QString &id) { return builtinIds().contains(id); }

QStringList builtinFolders()
{
    const QString forTests = QB_TEST_ENV("QB_BUILTIN_ADDONS");
    if (!forTests.isEmpty())
        return {forTests};
    QStringList out;
    auto add = [&out](const QString &d) {
        if (!d.isEmpty() && QDir(d).exists() && !out.contains(d))
            out << d;
    };
    // Android 0.100.0 (item 145 on Android): the APK carries the parts in its assets (assets/builtin-addons). The installer
    // reads a package as a file of the file system, which an asset is not: the packages are copied once per APK into
    // the app's own folder, and installed from there as on Linux and Windows.
    const QFileInfoList packages =
        QDir(QStringLiteral("assets:/builtin-addons")).entryInfoList({QStringLiteral("*.qbpkg")}, QDir::Files, QDir::Name);
    if (!packages.isEmpty()) {
        const QString to = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/builtin-addons");
        QFile stamp(to + QStringLiteral("/version.txt"));
        const QByteArray want = apkStamp().toUtf8();   // (audit ANDROIDPKG-4) per APK, not per version
        bool current = stamp.open(QIODevice::ReadOnly) && stamp.readAll().trimmed() == want;
        stamp.close();
        if (!current) {
            qb::pathsafety::removeTree(to);
            bool copied = QDir().mkpath(to);
            QStringList failed;
            for (const QFileInfo &fi : packages)
                if (!QFile::copy(fi.filePath(), to + QLatin1Char('/') + fi.fileName())) {
                    copied = false;
                    failed << fi.fileName();
                }
            if (copied && stamp.open(QIODevice::WriteOnly | QIODevice::Truncate))
                current = stamp.write(want + '\n') > 0;
            stamp.close();
            if (!current) {
                // (audit ANDROIDCODE-6) a part that could not be copied (storage full ...) is never installed as if
                // the parts were complete: no folder this time, the copy and the install come again at the next start
                qWarning("addons: the parts of the APK could not be copied (%s); they are installed at a later start",
                         qPrintable(failed.join(QStringLiteral(", "))));
                qb::pathsafety::removeTree(to);
            }
        }
        if (current)
            add(to);
    }
    return out;
}

bool installBuiltinDue(const QString &dir, int *count, qint64 *bytes)
{
    return folderDue(dir, markerFor("builtin-addons-installed-"), count, bytes, true);
}

bool installBuiltin(const QString &dir, QStringList *log, QString *error,
                    const std::function<void(int, int, const QString &, qint64)> &progress)
{
    return installFolder(dir, markerFor("builtin-addons-installed-"), Mode::PartsExact, log, error, progress);
}

bool installBuiltinFill(const QString &dir, QStringList *log, QString *error,
                        const std::function<void(int, int, const QString &, qint64)> &progress)
{
    return installFolder(dir, markerFor("builtin-addons-installed-"), Mode::PartsFill, log, error, progress);
}

bool repairBuiltin(QStringList *log, QString *error)
{
    bool any = false;
    bool ok = true;
    for (const QString &dir : builtinFolders()) {
        // the marker and the note of the installed set go: the folder is looked at again, part by part (files and sizes)
        QFile::remove(markerFor("builtin-addons-installed-"));
        QFile::remove(partsForFile());
        QFile::remove(failedFileFor(Mode::PartsExact));
        any = true;
        ok = installFolder(dir, markerFor("builtin-addons-installed-"), Mode::PartsExact, log, error, nullptr) && ok;
    }
    if (!any && error)
        *error = tr("This program has no folder of parts to repair them from.");
    return any && ok;
}

bool canRepairParts() { return !builtinFolders().isEmpty() || !bundledFolder().isEmpty(); }

bool repairParts(QStringList *log, QString *error)
{
    if (!canRepairParts()) {
        if (error)
            *error = tr("This program has no folder of parts to repair them from.");
        return false;
    }
    QFile::remove(failedFileFor(Mode::Bundled));
    bool ok = builtinFolders().isEmpty() || repairBuiltin(log, error);
    const QStringList missing = bundledMissing();
    if (!missing.isEmpty())
        ok = putBundledBack(missing, log, error) && ok;
    return ok;
}

void addStartNotice(const QString &text)
{
    if (text.isEmpty())
        return;
    QJsonObject st = launcher::readState();
    const QString old = st.value(QStringLiteral("notice")).toString();
    st.insert(QStringLiteral("notice"), old.isEmpty() ? text : old + QStringLiteral("\n\n") + text);
    launcher::writeState(st);
}

void pruneOldPartCopies()
{
    // 0.100.0 (audit BUILTIN-12): the packed copies of the parts are kept for the running version and the one to go back to
    const QString running = QStringLiteral(QB_APP_VERSION);
    const QJsonObject st = launcher::readState();
    const QString active = st.value(QStringLiteral("active")).toString();
    const QString previous = st.value(QStringLiteral("previous")).toString();
    const QDir root(coreRoot());
    for (const QFileInfo &fi : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString v = fi.fileName();
        if (v.startsWith(QLatin1Char('.')) || v == running || v == active || v == previous)
            continue;
        const QString d = fi.absoluteFilePath() + QStringLiteral("/builtin-addons");
        if (QDir(d).exists())
            qb::pathsafety::removeTree(d);
    }
}

QStringList pruneOldVersions()
{
    QStringList removed;
    // (a plain build is not the installed program, and a program update that runs does not remove itself)
    if (launcher::isOverlay() || launcher::appDir().isEmpty())
        return removed;
    for (const QFileInfo &fi : QDir(coreRoot()).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString v = fi.fileName();
        if (!fi.isSymLink() && compareVersions(v, QStringLiteral(QB_APP_VERSION)) <= 0 && removeCore(v, nullptr)) // (a version's folder only)
            removed << v;
    }
    return removed;
}

QStringList pruneLanguageAddons()
{
    QStringList removed;
    for (const QString &id : QDir(addonsRoot()).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (!id.startsWith(QLatin1String("dictionary-")) || id == QLatin1String("dictionary-en") || id == QLatin1String("dictionary-de"))
            continue;
        if (removeAddon(id, nullptr))
            removed << id;
    }
    return removed;
}

bool install(const QString &file, QStringList *log, QString *error, bool *restartNeeded, Unsigned policy)
{
    if (restartNeeded)
        *restartNeeded = false;
    QFile f(file);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error)
            *error = tr("Cannot read %1").arg(file);
        return false;
    }
    // the same limit as inspect(file) (0.93.0): a file of more than 400 MB is no package, and is not read whole
    if (f.size() > 400 * 1024 * 1024) {
        if (error)
            *error = tr("The file is too large to be a package.");
        return false;
    }
    const QByteArray data = f.readAll();
    const PackageInfo info = inspect(data);
    if (!info.isValid()) {
        if (error)
            *error = info.error;
        return false;
    }
    const QString why = trustProblem(info, policy);
    if (!why.isEmpty()) {
        if (error)
            *error = why;
        return false;
    }
    return installData(data, info, log, error, restartNeeded);
}

// ------------------------------------------------------------------ add-ons

QList<Installed> installedAddons()
{
    QList<Installed> out;
    const QSet<QString> off = disabledIds();
    const QDir root(addonsRoot());
    for (const QFileInfo &fi : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        if (fi.fileName().startsWith(QLatin1Char('.')))
            continue;
        Installed in;
        in.manifest = readManifestFile(fi.absoluteFilePath() + QLatin1String("/manifest.json"));
        if (in.manifest.id.isEmpty())
            continue;
        in.dir = fi.absoluteFilePath();
        in.enabled = !off.contains(in.manifest.id);
        in.provides = summarize(in.manifest.files);
        in.otherRuntime = !fitsRuntime(in.manifest);
        in.builtIn = isPart(in.manifest.id);
        in.replaced = replacedIds().contains(in.manifest.id);
        out << in;
    }
    return out;
}

bool setEnabled(const QString &id, bool on, QString *error)
{
    QSet<QString> off = disabledIds();
    if (on == !off.contains(id))
        return true;
    if (on)
        off.remove(id);
    else
        off.insert(id);
    bool unreadable = false;
    QJsonObject st = readAddonState(&unreadable);
    if (unreadable) { // (item 176: not written over without having read it)
        if (error)
            *error = tr("Cannot read %1").arg(QDir::toNativeSeparators(addonsRoot() + QLatin1String("/state.json")));
        return false;
    }
    QStringList l = off.values();
    l.sort();
    st.insert(QStringLiteral("disabled"), QJsonArray::fromStringList(l));
    return writeAddonState(st, error);
}

bool removeAddon(const QString &id, QString *error)
{
    static const QRegularExpression idRe(QStringLiteral("^[a-z0-9][a-z0-9._-]{1,63}$"));
    const QString dir = addonsRoot() + QLatin1Char('/') + id;
    if (isPart(id)) { // 0.100.0 (item 145): a part of the program can be switched off, not removed
        if (error)
            *error = tr("This is a part of the program: it can be switched off, but not removed.");
        return false;
    }
    if (!idRe.match(id).hasMatch() || !QFile::exists(dir + QLatin1String("/manifest.json"))) {
        if (error)
            *error = tr("The add-on is not installed.");
        return false;
    }
    if (!qb::pathsafety::removeTree(dir)) {
        if (error)
            *error = tr("Cannot remove %1").arg(dir);
        return false;
    }
    setEnabled(id, true); // forget the "disabled" entry
    return true;
}

bool fitsRuntime(const Manifest &m)
{
    if (m.kind != QLatin1String("addon") || m.platform.startsWith(QLatin1String("windows")))
        return true;
    bool libs = false;
    for (const FileEntry &fe : m.files)
        libs = libs || fe.path.endsWith(QLatin1String(".so")) || fe.path.contains(QLatin1String(".so."));
    return !libs || m.runtime == QLatin1String(QB_RUNTIME_ID);
}

QStringList contentDirs(const QString &kind)
{
    QStringList out;
    for (const Installed &in : installedAddons()) {
        if (!in.enabled)
            continue;
        if ((in.otherRuntime || in.replaced) && kind == QLatin1String("plugins"))
            continue; // 0.80.0: native code of another Qt is never loaded; item 170: nor that of an add-on the program replaced
        // 0.100.0 (audit BUILTIN-11): an add-on made for a newer program (the parts of a program update, after the way back to an
        // older version) is not loaded by this one
        if (!in.manifest.minApp.isEmpty() && compareVersions(in.manifest.minApp, QStringLiteral(QB_APP_VERSION)) > 0)
            continue;
        const QString d = in.dir + QLatin1Char('/') + kind;
        if (QDir(d).exists())
            out << d;
    }
    return out;
}

// ------------------------------------------------------------------ program versions

QList<CoreVersion> coreVersions()
{
    QList<CoreVersion> out;
    const QString running = QStringLiteral(QB_APP_VERSION);
    QString active = launcher::readState().value(QStringLiteral("active")).toString();
    const QString builtIn = launcher::builtInVersion();

    QList<CoreVersion> installed;
    const QDir root(coreRoot());
    for (const QFileInfo &fi : root.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (fi.fileName().startsWith(QLatin1Char('.')))
            continue;
        const Manifest m = readManifestFile(fi.absoluteFilePath() + QLatin1String("/manifest.json"));
        if (m.kind != QLatin1String("core") || m.version != fi.fileName())
            continue;
        CoreVersion cv;
        cv.version = m.version;
        cv.dir = fi.absoluteFilePath();
        cv.whatsNew = m.whatsNew;
        cv.usable = m.runtime == QLatin1String(QB_RUNTIME_ID) && compareVersions(m.version, builtIn) > 0;
        cv.running = launcher::isOverlay() && m.version == running;
        installed << cv;
    }
    std::sort(installed.begin(), installed.end(),
              [](const CoreVersion &a, const CoreVersion &b) { return compareVersions(a.version, b.version) > 0; });
    bool activeFound = false;
    for (CoreVersion &cv : installed) {
        cv.active = cv.usable && cv.version == active;
        activeFound = activeFound || cv.active;
    }
    CoreVersion bi;
    bi.version = builtIn;
    bi.builtIn = true;
    bi.running = !launcher::isOverlay();
    bi.active = !activeFound;
    out << installed << bi;
    return out;
}

bool setActiveCore(const QString &version, QString *error)
{
    if (!version.isEmpty()) {
        bool ok = false;
        for (const CoreVersion &cv : coreVersions())
            ok = ok || (!cv.builtIn && cv.version == version && cv.usable);
        if (!ok) {
            if (error)
                *error = tr("Program version %1 is not installed or does not fit this AppImage.").arg(version);
            return false;
        }
    }
    QJsonObject st = launcher::readState();
    st.insert(QStringLiteral("active"), version);
    st.insert(QStringLiteral("attempts"), 0);
    st.remove(QStringLiteral("notice"));
    st.remove(QStringLiteral("previous")); // a deliberate choice: no automatic return
    // 0.92.0 (QBA-F05): true only when the choice was written (before: true whatever the write did)
    QString why;
    if (!launcher::writeState(st, &why)) {
        if (error)
            *error = tr("The choice could not be saved, so the version in use stays (%1).").arg(why);
        return false;
    }
    return true;
}

bool removeCore(const QString &version, QString *error)
{
    static const QRegularExpression verRe(QStringLiteral("^\\d+(\\.\\d+){0,3}$"));
    const QString dir = coreRoot() + QLatin1Char('/') + version;
    if (!verRe.match(version).hasMatch() || !QFile::exists(dir + QLatin1String("/manifest.json"))) {
        if (error)
            *error = tr("Program version %1 is not installed.").arg(version);
        return false;
    }
    if (launcher::isOverlay() && version == QLatin1String(QB_APP_VERSION)) {
        if (error)
            *error = tr("This version is running. Switch to another version and restart first.");
        return false;
    }
    QJsonObject st = launcher::readState();
    if (st.value(QStringLiteral("active")).toString() == version)
        st.insert(QStringLiteral("active"), QString());
    if (st.value(QStringLiteral("previous")).toString() == version)
        st.remove(QStringLiteral("previous"));
    // 0.92.0 (QBA-F05): not removed while the state still names it as the version to start
    QString why;
    if (!launcher::writeState(st, &why)) {
        if (error)
            *error = tr("Program version %1 was not removed: the list of versions could not be updated (%2).").arg(version, why);
        return false;
    }
    if (!qb::pathsafety::removeTree(dir)) {
        if (error)
            *error = tr("Cannot remove %1").arg(dir);
        return false;
    }
    return true;
}

QString takeStartNotice()
{
    QJsonObject st = launcher::readState();
    const QString n = st.value(QStringLiteral("notice")).toString();
    if (!n.isEmpty()) {
        st.remove(QStringLiteral("notice"));
        launcher::writeState(st);
    }
    return n;
}

} // namespace addons
} // namespace qb
