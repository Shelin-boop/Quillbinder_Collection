#include "core/Launcher.h"
#include "core/TestSwitches.h"
#include "core/Addons.h"
#include "core/Paths.h"
#include "core/Platform.h"
#include "core/Signing.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QProcess>
#include <QSaveFile>

#include <cstdio>

#ifdef Q_OS_LINUX
#include <unistd.h>
#endif

#ifndef QB_RUNTIME_ID
#define QB_RUNTIME_ID "unknown"
#endif

namespace qb {
namespace launcher {

namespace {

bool s_init = false;
bool s_overlay = false;
QString s_base;
QString s_appDir;


void init()
{
    if (s_init)
        return;
    s_init = true;
    s_appDir = qEnvironmentVariable("APPDIR");
    if (qEnvironmentVariableIsSet("QB_CORE_ACTIVE")) {
        s_overlay = true;
        s_base = qEnvironmentVariable("QB_CORE_BASE");
        // These variables only served to start this process; programs we
        // start later (LibreOffice, the file manager ...) must not see them.
        qunsetenv("QB_CORE_ACTIVE");
        qunsetenv("QB_CORE_BASE");
        const QByteArray orig = qgetenv("QB_ORIG_LD_LIBRARY_PATH");
        if (orig.isEmpty())
            qunsetenv("LD_LIBRARY_PATH");
        else
            qputenv("LD_LIBRARY_PATH", orig);
        qunsetenv("QB_ORIG_LD_LIBRARY_PATH");
    }
    if (s_base.isEmpty())
        s_base = QStringLiteral(QB_APP_VERSION);
}

QString statePath() { return addons::coreRoot() + QLatin1String("/state.json"); }

// Qt looks for its plugins relative to a qt.conf next to the program. The
// AppImage is mounted at a different place on every start, so this file is
// rewritten before each start.
void writeQtConf(const QString &dir)
{
    QSaveFile conf(dir + QLatin1String("/qt.conf"));
    if (conf.open(QIODevice::WriteOnly)) {
        conf.write("[Paths]\nPrefix = " + s_appDir.toUtf8() + "/usr\nPlugins = plugins\n");
        conf.commit();
    }
}

QByteArray libraryPath(const QByteArray &orig)
{
    QByteArray ld = QFile::encodeName(s_appDir + QLatin1String("/usr/lib"));
    if (!orig.isEmpty())
        ld += ':' + orig;
    return ld;
}

} // namespace

QJsonObject readState()
{
    QFile f(statePath());
    if (!f.open(QIODevice::ReadOnly))
        return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

// 0.92.0 (audit finding QBA-F05): with its result and reason. The tests can make it fail: QB_TEST_FAIL_STATE=core.
bool writeState(const QJsonObject &state, QString *error)
{
    QDir().mkpath(addons::coreRoot());
    QSaveFile f(statePath());
    const QByteArray bytes = QJsonDocument(state).toJson();
    if (QB_TEST_ENV("QB_TEST_FAIL_STATE") != QLatin1String("core") && f.open(QIODevice::WriteOnly)
        && f.write(bytes) == bytes.size() && f.commit())
        return true;
    if (error)
        *error = QObject::tr("Cannot write %1%2").arg(QDir::toNativeSeparators(statePath()),
                                                     f.errorString().isEmpty() || f.error() == QFileDevice::NoError
                                                         ? QString() : QStringLiteral(": ") + f.errorString());
    return false;
}

bool isOverlay()
{
    init();
    return s_overlay;
}

QString builtInVersion()
{
    init();
    return s_base;
}

QString appDir()
{
    init();
    return s_appDir;
}

QString startProgram()
{
    init();
    const QString appimage = qEnvironmentVariable("APPIMAGE");
    return appimage.isEmpty() ? QCoreApplication::applicationFilePath() : appimage;
}

bool countsAsStart(char **argv)
{
    for (int i = 1; argv && argv[i]; ++i)
        if (qstrcmp(argv[i], "--live-sync-service") == 0)
            return false;
    return true;
}

void confirmStart()
{
    init();
    if (!s_overlay)
        return;
    QJsonObject st = readState();
    if (st.value(QStringLiteral("attempts")).toInt() != 0) {
        st.insert(QStringLiteral("attempts"), 0);
        writeState(st);
    }
}

bool selfTest(const QString &dir, const QString &binaryName, QString *error)
{
    init();
    // QB_TEST_NO_SELFTEST: the test suites install program updates with a fake program file (on
    // Windows the program folder is always known, so the start would really happen; W3)
    if (s_appDir.isEmpty() || QB_TEST_ENV_SET("QB_TEST_NO_SELFTEST"))
        return true;
    writeQtConf(dir);
    const QString binary = dir + QLatin1Char('/') + binaryName;
    QProcess proc;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LD_LIBRARY_PATH"), QString::fromLocal8Bit(libraryPath(qgetenv("LD_LIBRARY_PATH"))));
    env.insert(QStringLiteral("QB_CORE_ACTIVE"), QStringLiteral("1"));
    env.insert(QStringLiteral("QB_CORE_BASE"), builtInVersion());
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
    proc.setProcessEnvironment(env);
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start(binary, {QStringLiteral("--selftest")});
    const bool finished = proc.waitForStarted(5000) && proc.waitForFinished(30000);
    const QString output = QString::fromLocal8Bit(proc.readAll());
    if (!finished)
        proc.kill();
    if (finished && proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0
        && output.contains(QLatin1String("selftest ok")))
        return true;
    if (error)
        *error = QObject::tr("The new program version does not start on this system, so it was not installed.\n\n%1")
                     .arg(output.trimmed().right(600));
    return false;
}


bool coreOrigin(const QString &dir, const QString &binaryFile, const QByteArray &expectedSha, QString *why)
{
    // the package's own manifest and its signature, kept as they came, must be the project's, and the program
    // file must be the one it names (before 0.70.0 only the checksum in the folder's own manifest was compared,
    // which whoever writes the folder can rewrite)
    auto readAll = [](const QString &path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    const QByteArray pm = readAll(dir + QLatin1String("/package-manifest.json"));
    const QByteArray ps = readAll(dir + QLatin1String("/package-manifest.sig"));
    if (!pm.isEmpty() && !ps.isEmpty()) {
        // only the release key itself vouches for a program update (0.91.3: never an add-on key)
        const signing::Check lc = signing::checkManifest(pm, ps);
        if (lc.state != signing::State::Valid || !lc.releaseKey) {
            *why = QStringLiteral("does not carry a valid signature of the project and was switched off. Install it again "
                                  "from the project's release page.");
            return false;
        }
        const addons::Manifest sm = addons::Manifest::fromJson(QJsonDocument::fromJson(pm).object());
        QByteArray signedSum;
        for (const addons::FileEntry &fe : sm.files)
            if (fe.path == binaryFile)
                signedSum = fe.sha256;
        if (signedSum.isEmpty() || signedSum.toLower() != expectedSha.toLower()) {
            *why = QStringLiteral("does not match its signed list of files and was switched off. Install it again.");
            return false;
        }
        return true;
    }
#if !defined(QB_TEST_SWITCHES)
    // an update installed without a signature (only possible with --allow-unsigned on the command line) runs only
    // when QB_ALLOW_UNSIGNED_CORE is set (the end-to-end checks of development builds). 0.90.4: Windows too (requirement
    // W-05). The experimental Windows builds are test builds (QB_TEST_SWITCHES) and their packages are unsigned; a
    // Windows release build needs signed packages, as on Linux.
    if (!qEnvironmentVariableIsSet("QB_ALLOW_UNSIGNED_CORE")) {
        *why = QStringLiteral("is not signed by the project and was switched off. Install the update from the project's "
                              "release page.");
        return false;
    }
#endif
    return true;
}

// Tries to start the active program version. Returns (to the caller's
// fallback) when it cannot or must not be started; "notice" then says why.
static void runCore(const QString &active, QJsonObject &st, char **argv, QString *notice)
{
    const QString dir = addons::coreRoot() + QLatin1Char('/') + active;
    QFile mf(dir + QLatin1String("/manifest.json"));
    if (!mf.open(QIODevice::ReadOnly)) {
        *notice = QStringLiteral("Program update %1 is missing and was switched off.").arg(active);
        return;
    }
    const addons::Manifest m = addons::Manifest::fromJson(QJsonDocument::fromJson(mf.readAll()).object());
    if (m.runtime != QLatin1String(QB_RUNTIME_ID)) {
        *notice = QStringLiteral("Program update %1 was made for a different AppImage and was switched off.").arg(active);
        return;
    }
    const QString binary = dir + QLatin1Char('/') + (m.binary.isEmpty() ? platform::programFileName() : m.binary);
    QByteArray expected;
    for (const addons::FileEntry &fe : m.files)
        if (fe.path == QFileInfo(binary).fileName())
            expected = fe.sha256;
    // 0.70.0 (audit A U-07): before every start, the update's origin too (launcher::coreOrigin)
    {
        QString why;
        if (!coreOrigin(dir, QFileInfo(binary).fileName(), expected, &why)) {
            *notice = QStringLiteral("Program update %1 %2").arg(active, why);
            return;
        }
    }
    QFile bf(binary);
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!bf.open(QIODevice::ReadOnly) || !hash.addData(&bf) || expected.isEmpty()
        || hash.result().toHex() != expected.toLower()) {
        *notice = QStringLiteral("Program update %1 is damaged and was switched off. Install it again.").arg(active);
        return;
    }
    bf.close();
    const int attempts = st.value(QStringLiteral("attempts")).toInt();
    if (attempts >= 2) {
        *notice = QStringLiteral("Program update %1 could not be started and was switched off.").arg(active);
        return;
    }
    // 0.104.0 (item 232): the Live Sync service neither counts nor confirms (launcher::countsAsStart)
    if (countsAsStart(argv)) {
        st.insert(QStringLiteral("attempts"), attempts + 1);
        writeState(st);
    }

    writeQtConf(dir);
    QFile::setPermissions(binary, QFile::permissions(binary) | QFileDevice::ExeOwner | QFileDevice::ExeUser);

    const QByteArray origLd = qgetenv("LD_LIBRARY_PATH");
    qputenv("QB_ORIG_LD_LIBRARY_PATH", origLd);
    qputenv("LD_LIBRARY_PATH", libraryPath(origLd));
    qputenv("QB_CORE_ACTIVE", "1");
    qputenv("QB_CORE_BASE", QB_APP_VERSION);

#ifdef Q_OS_LINUX
    const QByteArray path = QFile::encodeName(binary);
    ::execv(path.constData(), argv);
#endif

    // exec failed: undo and let the caller fall back
    qunsetenv("QB_CORE_ACTIVE");
    qunsetenv("QB_CORE_BASE");
    qunsetenv("QB_ORIG_LD_LIBRARY_PATH");
    if (origLd.isEmpty())
        qunsetenv("LD_LIBRARY_PATH");
    else
        qputenv("LD_LIBRARY_PATH", origLd);
    *notice = QStringLiteral("Program update %1 could not be started and was switched off.").arg(active);
}

void maybeRunInstalledCore(int argc, char **argv)
{
    Q_UNUSED(argc);
    init();
    if (s_overlay || s_appDir.isEmpty() || qEnvironmentVariableIsSet("QB_NO_UPDATES"))
        return;
    QJsonObject st = readState();
    QString firstNotice;
    // the active version, then the one used before it, then the built-in program
    for (int round = 0; round < 2; ++round) {
        const QString active = st.value(QStringLiteral("active")).toString();
        if (active.isEmpty())
            break;
        QString notice;
        // the built-in program is as new or newer: nothing to load
        if (addons::compareVersions(active, QStringLiteral(QB_APP_VERSION)) > 0)
            runCore(active, st, argv, &notice); // does not return on success
        if (firstNotice.isEmpty())
            firstNotice = notice;
        QString previous = st.value(QStringLiteral("previous")).toString();
        if (previous == active)
            previous.clear();
        st.insert(QStringLiteral("active"), previous);
        st.remove(QStringLiteral("previous"));
        st.insert(QStringLiteral("attempts"), 0);
        // stored now: the next round may replace this process
        if (!firstNotice.isEmpty())
            st.insert(QStringLiteral("notice"),
                      firstNotice + QStringLiteral(" You are using version %1.")
                                        .arg(previous.isEmpty() ? QStringLiteral(QB_APP_VERSION) : previous));
        writeState(st);
    }
}

} // namespace launcher
} // namespace qb
