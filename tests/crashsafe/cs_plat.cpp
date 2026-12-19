// The system test's platform layer (0.99.0): see cs_plat.h. The Linux half is what the cases did before, moved here
// unchanged; the Windows half (Q_OS_WIN) is compiled by the Windows run only and uses no POSIX header.
#include "cs_plat.h"

#include <atomic>
#include <thread>

#include "cs.h"
#include "../engine_names.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QThread>
#include <QVector>
#include <QWidget>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>
#include "childrun.h"
#endif

#include <sys/stat.h>
#include <csignal>
#include <sys/resource.h>
#include <unistd.h>

namespace cs {
namespace plat {

QString programPath(const QString &buildDir)
{
#if   defined(Q_OS_ANDROID)
    // (Android 0.106.0, items 341 to 344) the launcher of the app's second processes: the program in a process of its own
    // (tests/android/childrun.h)
    Q_UNUSED(buildDir);
    return qbchild::launcherPath();
#else
    return buildDir + QStringLiteral("/quillbinder");
#endif
}

QString fakeAiEngine(const QString &buildDir)
{
#ifdef Q_OS_ANDROID
    Q_UNUSED(buildDir);
    return QFileInfo(qbchild::launcherPath()).absolutePath() + QStringLiteral("/libqbfakeai.so");
#else
    return buildDir + QStringLiteral("/tests/fake-ai-engine/" QB_TEST_QBAI);
#endif
}

QString fakeVoiceEngine(const QString &buildDir)
{
#ifdef Q_OS_ANDROID
    Q_UNUSED(buildDir);
    return QFileInfo(qbchild::launcherPath()).absolutePath() + QStringLiteral("/libqbfakevoice.so");
#else
    return buildDir + QStringLiteral("/tests/fake-voice-engine/" QB_TEST_QBVOICE);
#endif
}

QString pythonProgram()
{
    return QStringLiteral("python3");
}

QString senderScript(const QString &sourceDir)
{
    return sourceDir + QStringLiteral("/tests/crashsafe/sender.py");
}

QStringList pythonIsolation() { return {QStringLiteral("-I")}; }

void prepareChild(QProcess *p)
{
    p->setChildProcessModifier([] {
        struct rlimit rl = {0, 0};
        ::setrlimit(RLIMIT_CORE, &rl);
    });
}


#ifdef Q_OS_ANDROID
// (Android 0.106.0, item 343) the tablet's forms of the window, key and pointer functions (cs_plat_android.cpp)
namespace droid {
QStringList windowNames(qint64 pid);
bool focusWindowTitled(qint64 pid, const QString &part);
bool returnToWindowTitled(qint64 pid, const QString &part);
QString findWindow(qint64 pid, const QString &titleRegex);
void focusWindow(const QString &id);
bool focusMainWindow(qint64 pid);
void pressKeys(const QStringList &chords);
void screenshot(const QString &file);
bool dragMouse(const QPoint &a, const QPoint &b);
bool mouseScript(const QStringList &args);
} // namespace droid
#endif

// (Android 0.106.0) a process the case started is the launcher of a second process: the second process is meant (childrun.h). The
// launcher writes its slot and the child its process number a moment after the start: when `pid` is a launcher that has no child yet,
// that is waited for (up to 20 s), so that a number taken right after the start is the child's (the run of S-F12 on 2026-12-15: the
// case asked the launcher's socket "qbdrv-<launcher>" for 60 s while the program served "qbdrv-<child>")
static qint64 realPid(qint64 pid)
{
#ifdef Q_OS_ANDROID
    qint64 child = qbchild::childOf(pid);
    if (child != pid || pid <= 0)
        return child;
    QFile cmd(QStringLiteral("/proc/%1/cmdline").arg(pid));
    if (!cmd.open(QIODevice::ReadOnly) || !cmd.readAll().contains("libqbchild.so"))
        return pid;
    QElapsedTimer t;
    t.start();
    while (child == pid && t.elapsed() < 20000 && QFileInfo::exists(QStringLiteral("/proc/%1").arg(pid))) {
        QThread::msleep(50);
        child = qbchild::childOf(pid);
    }
    return child;
#else
    return pid;
#endif
}

qint64 pidOf(const QProcess *p) { return p ? realPid(p->processId()) : 0; }

void killHard(qint64 pid)
{
    pid = realPid(pid);
    ::kill(pid_t(pid), SIGKILL);
}

void terminate(qint64 pid)
{
    pid = realPid(pid);
    ::kill(pid_t(pid), SIGTERM);
}

void crashProcess(qint64 pid)
{
    pid = realPid(pid);
    ::kill(pid_t(pid), SIGSEGV);
}

QMap<QString, QString> crashEnv()
{
    return {};
}

bool alive(qint64 pid)
{
    pid = realPid(pid);
    return pid > 0 && ::kill(pid_t(pid), 0) == 0;
}

bool isRoot()
{
    return ::geteuid() == 0;
}

bool focusWindowTitled(qint64 pid, const QString &part)
{
#ifdef Q_OS_ANDROID
    return droid::focusWindowTitled(realPid(pid), part);
#endif
    Q_UNUSED(pid);
    Q_UNUSED(part);
    return false;
}

bool returnToWindowTitled(qint64 pid, const QString &part)
{
#ifdef Q_OS_ANDROID
    return droid::returnToWindowTitled(realPid(pid), part);
#endif
    Q_UNUSED(pid);
    Q_UNUSED(part);
    return false;
}

QStringList windowNames(qint64 pid)
{
#ifdef Q_OS_ANDROID
    return droid::windowNames(realPid(pid));
#endif
    return runTool(QStringLiteral("sh"), {QStringLiteral("-c"),
                                          QStringLiteral("for w in $(xdotool search --onlyvisible --pid %1); do xdotool getwindowname $w; done").arg(pid)})
        .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

QString findWindow(qint64 pid, const QString &titleRegex)
{
#ifdef Q_OS_ANDROID
    return droid::findWindow(realPid(pid), titleRegex);
#endif
    return runTool(QStringLiteral("xdotool"), {QStringLiteral("search"), QStringLiteral("--onlyvisible"), QStringLiteral("--pid"),
                                               QString::number(pid), QStringLiteral("--name"), titleRegex})
        .section(QLatin1Char('\n'), 0, 0)
        .trimmed();
}

void focusWindow(const QString &id)
{
#ifdef Q_OS_ANDROID
    return droid::focusWindow(id);
#endif
    runTool(QStringLiteral("xdotool"), {QStringLiteral("windowfocus"), QStringLiteral("--sync"), id});
}

QString windowAtPoint(int x, int y)
{
    Q_UNUSED(x)
    Q_UNUSED(y)
    return QString();
}

bool focusMainWindow(qint64 processId)
{
#ifdef Q_OS_ANDROID
    return droid::focusMainWindow(realPid(processId));
#endif
    const QString pid = QString::number(processId);
    QString wid;
    int area = 0;
    for (const QString &id : runTool(QStringLiteral("xdotool"), {QStringLiteral("search"), QStringLiteral("--onlyvisible"), QStringLiteral("--pid"), pid})
                                 .split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QString g = runTool(QStringLiteral("xdotool"), {QStringLiteral("getwindowgeometry"), id});
        const QRegularExpressionMatch m = QRegularExpression(QStringLiteral("Geometry: (\\d+)x(\\d+)")).match(g);
        if (m.hasMatch() && m.captured(1).toInt() * m.captured(2).toInt() > area) {
            area = m.captured(1).toInt() * m.captured(2).toInt();
            wid = id;
        }
    }
    if (wid.isEmpty())
        return false;
    // 0.64.2: raised first: the two "computers" of X-08 / X-10 share one screen without a window manager, and the
    // click below landed on the other program's notice lying above (X-10 B: it pressed "Close the Project Here"
    // there and the keys went to the other program)
    runTool(QStringLiteral("xdotool"), {QStringLiteral("windowraise"), wid});
    runTool(QStringLiteral("xdotool"), {QStringLiteral("windowfocus"), QStringLiteral("--sync"), wid});
    const QString g = runTool(QStringLiteral("xdotool"), {QStringLiteral("getwindowgeometry"), wid});
    const QRegularExpressionMatch m = QRegularExpression(QStringLiteral("Geometry: (\\d+)x(\\d+)")).match(g);
    const int w = m.hasMatch() ? m.captured(1).toInt() : 800, h = m.hasMatch() ? m.captured(2).toInt() : 600;
    runTool(QStringLiteral("xdotool"), {QStringLiteral("mousemove"), QStringLiteral("--window"), wid, QString::number(w / 2), QString::number(h / 2),
                                        QStringLiteral("click"), QStringLiteral("1")});
    settle(400);
    runTool(QStringLiteral("xdotool"), {QStringLiteral("key"), QStringLiteral("ctrl+End")});
    settle(300);
    return true;
}

void pressKeys(const QStringList &chords)
{
#ifdef Q_OS_ANDROID
    return droid::pressKeys(chords);
#endif
    runTool(QStringLiteral("xdotool"), QStringList{QStringLiteral("key")} + chords);
}

void screenshot(const QString &file)
{
#ifdef Q_OS_ANDROID
    return droid::screenshot(file);
#endif
    runTool(QStringLiteral("import"), {QStringLiteral("-window"), QStringLiteral("root"), file});
}

bool dragMouse(const QPoint &a, const QPoint &b)
{
#ifdef Q_OS_ANDROID
    return droid::dragMouse(a, b);
#endif
    Q_UNUSED(a);
    Q_UNUSED(b);
    return false;   // Linux keeps its own code (xdotool in realDrag)
}

QString notOnThisPlatform(const QString &caseId)
{
#if   defined(Q_OS_ANDROID)
    // (Android 0.106.0, item 342) the cases with injected faults run here since 0.106.0: the fault rules are part of the app
    // (faultinject_android.cpp) and a sub-run is a second process of the app (tests/android/childrun.h)
    // (Android 0.100.0, one harness) what rests on the real program as a second process (a tablet app cannot start one:
    // A-K01 and A-H01 end the app from outside instead), LD_PRELOAD, root, mounts, POSIX permissions and links, shell
    // scripts, the X server's keys and mouse, or a Linux build of a stand-in
    static const QMap<QString, QString> list = {
        // (Android 0.100.0, the first full runs on the tablets)
        // (F1, item 161: on Android the check runs in the app's service of a process of its own; its files and states are
        // checked by v0100x on every system)
        // (F1) the build's own Speech Transcription folder and the fake AI engine (QB_SPEECH_DIR, tests/crashsafe_tests.cpp): item 162
        // (S-S03 runs since F1: the case turns the tablet's screen, plat::turnScreen)
        // (Android 0.106.0, item 341) S-F15 starts Linux's released AppImage as a writer starts it; on the tablet S-F14 checks
        // 232 with the app's real parts, and the release starts its own signed APK (351)
        {QStringLiteral("S-F15"), QStringLiteral("a released AppImage of Linux, started as a writer starts it (S-F14 and the release's start check of the APK are the tablet's)")},
    };
    // (Android 0.106.0, item 344) the Read Aloud and model cases (S-J, S-G05, U-23, S-R06, S-R07) run since 0.106.0: the fake AI
    // engine and the fake voice engine are the app's own libraries (plat::fakeAiEngine)
    // the encrypted forms of the cases above (C-34e ...) for the same reason
    if (caseId.endsWith(QLatin1Char('e')) && list.contains(caseId.chopped(1)))
        return list.value(caseId.chopped(1));
    // (Android 0.106.0, item 343) the cases of real programs run here since 0.106.0: the program in a second process of the app
    // (tests/android/childrun.h), reached through its driver, with Android's own keys and pointer (cs_plat_android.cpp); X-17 and
    // X-18 on the tablet's own screen, with full screen and Android's bars (wl_fake_input.cpp's Android form)
    // (Android 0.106.0, item 341) the Live Sync cases between real programs: the devices are second processes of the app, each with a
    // home of its own, reached through their drivers, as on Linux. Two computers in one network (S-F11, S-F13) are two emulated tablets,
    // the internet (S-F12, S-F14) a tablet and the Linux program elsewhere: those need the run's second tablet or peer
    // (android-system-test.yml), and without it they say so here
    if ((caseId == QLatin1String("S-F11") || caseId == QLatin1String("S-F13")) && qEnvironmentVariableIsEmpty("QB_CS_PARTNER"))
        return QStringLiteral("two computers in one network: the run's second tablet (QB_CS_PARTNER) is not there");
    if (caseId.startsWith(QLatin1String("W-")))
        return QStringLiteral("a case of Windows' own");
    return list.value(caseId);
#else
    // Windows 0.100.0: the cases of Windows' own (cs_win0100.cpp); Android 0.100.0: Android's own (cs_android.cpp)
    if (caseId.startsWith(QLatin1String("W-")))
        return QStringLiteral("a case of Windows' own");
    if (caseId.startsWith(QLatin1String("A-")))
        return QStringLiteral("a case of Android's own");
    return QString();
#endif
}

bool turnScreen(QWidget *w, bool upright)
{
#ifdef Q_OS_ANDROID
    if (!w)
        return false;
    // ActivityInfo.SCREEN_ORIENTATION_PORTRAIT (1) or _LANDSCAPE (0), asked for in Android's own thread
    const int orientation = upright ? 1 : 0;
    QNativeInterface::QAndroidApplication::runOnAndroidMainThread([orientation]() -> QVariant {
        const QJniObject activity(QNativeInterface::QAndroidApplication::context());
        if (activity.isValid())
            activity.callMethod<void>("setRequestedOrientation", "(I)V", jint(orientation));
        return {};
    }).waitForFinished();
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < 6000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        if ((w->height() > w->width()) == upright)
            break;
        QThread::msleep(20);
    }
    // (Android 0.106.0, item 346) Android 16 ignores an app's orientation on a tablet (its smallest width 600 dp or more): the tablet
    // itself is turned then, from outside, as a writer turns it (the script's step "rotate": Android's user rotation, locked)
    if ((w->height() > w->width()) != upright) {
        outsideSteps({QStringLiteral("rotate %1").arg(upright ? 1 : 0)}, 30000);
        t.restart();
        while (t.elapsed() < 15000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            if ((w->height() > w->width()) == upright)
                break;
            QThread::msleep(20);
        }
    }
    // (the layouts follow the new size a moment later)
    for (int i = 0; i < 20; ++i) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        QThread::msleep(20);
    }
    return (w->height() > w->width()) == upright;
#else
    Q_UNUSED(w)
    Q_UNUSED(upright)
    return false;
#endif
}

// ---------------------------------------------------------------- Windows 0.106.0 (items 302 to 304): processes, sockets, preloads


QList<ProcessInfo> processes(const QString &exeName)
{
    QList<ProcessInfo> out;
#ifndef Q_OS_ANDROID
    for (const QString &n : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool isPid = false;
        const qint64 pid = n.toLongLong(&isPid);
        if (!isPid)
            continue;
        ProcessInfo pi;
        pi.pid = pid;
        pi.exe = QFileInfo(QStringLiteral("/proc/%1/exe").arg(n)).symLinkTarget();
        if (!exeName.isEmpty() && QFileInfo(pi.exe).fileName() != exeName)
            continue;
        QFile cmd(QStringLiteral("/proc/%1/cmdline").arg(n));
        if (cmd.open(QIODevice::ReadOnly))
            pi.commandLine = QString::fromLocal8Bit(cmd.readAll().replace('\0', ' ')).trimmed();
        QFile env(QStringLiteral("/proc/%1/environ").arg(n));
        if (env.open(QIODevice::ReadOnly))
            for (const QByteArray &e : env.readAll().split('\0'))
                if (!e.isEmpty())
                    pi.environment << QString::fromLocal8Bit(e);
        QFile st(QStringLiteral("/proc/%1/stat").arg(n));
        if (st.open(QIODevice::ReadOnly)) {
            const QByteArray l = st.readAll();
            pi.parent = l.mid(l.lastIndexOf(')') + 2).split(' ').value(1).toLongLong();
        }
        out << pi;
    }
#else
    Q_UNUSED(exeName);
#endif
    return out;
}

// (moved here unchanged from cs_livesync.cpp, S-F06)
QStringList inetSocketsOf(qint64 pid, QString *how)
{
    QStringList out;
    int rc = 0;
    const QString ss = runTool(QStringLiteral("ss"), {QStringLiteral("-H"), QStringLiteral("-l"), QStringLiteral("-n"), QStringLiteral("-t"), QStringLiteral("-u"), QStringLiteral("-p")}, &rc, 15000);
    if (rc == 0) {
        *how = QStringLiteral("ss");
        for (const QString &line : ss.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
            if (line.contains(QStringLiteral("pid=%1,").arg(pid))) {
                const QStringList f = line.simplified().split(QLatin1Char(' '));
                out << f.value(0) + QLatin1Char(' ') + f.value(4).section(QLatin1Char(':'), -1);
            }
        return out;
    }
    // no ss on this machine: what ss reads, read directly (the socket inodes of the process and the kernel's tables)
    *how = QStringLiteral("/proc/net (ss is not installed)");
    QSet<QString> inodes;
    for (const QFileInfo &fi : QDir(QStringLiteral("/proc/%1/fd").arg(pid)).entryInfoList(QDir::System | QDir::Files | QDir::NoDotAndDotDot)) {
        const QString t = fi.readSymLink();
        if (t.startsWith(QLatin1String("socket:[")))
            inodes.insert(t.mid(8).chopped(1));
    }
    for (const char *table : {"tcp", "tcp6", "udp", "udp6"}) {
        QFile f(QStringLiteral("/proc/net/") + QLatin1String(table));
        if (!f.open(QIODevice::ReadOnly))
            continue;
        const QStringList lines = QString::fromLatin1(f.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (int i = 1; i < lines.size(); ++i) {
            const QStringList c = lines.at(i).simplified().split(QLatin1Char(' '));
            if (c.size() < 10 || !inodes.contains(c.at(9)))
                continue;
            const bool tcp = QLatin1String(table).startsWith(QLatin1String("tcp"));
            if (tcp && c.at(3) != QLatin1String("0A"))
                continue; // a TCP socket that does not listen
            out << QStringLiteral("%1 %2").arg(tcp ? QStringLiteral("tcp") : QStringLiteral("udp")).arg(c.at(1).section(QLatin1Char(':'), 1).toInt(nullptr, 16));
        }
    }
    return out;
}

QString preloadLibrary(const QString &buildDir, const QString &name) { return buildDir + QStringLiteral("/tests/lib%1.so").arg(name); }

#ifdef Q_OS_ANDROID
// (Android 0.106.0) the driver and the fault hooks are part of the test app itself (driver.cpp starts with QB_CS_DRIVER; the faults
// with QB_TEST_PRELOAD=qbfault, cs_faults.cpp): nothing to load
QMap<QString, QString> preloadEnv(const QString &library)
{
    Q_UNUSED(library);
    return {};
}
#else
QMap<QString, QString> preloadEnv(const QString &library) { return {{QStringLiteral("LD_PRELOAD"), library}}; }
#endif

QString homeVariable() { return QStringLiteral("HOME"); }


// ---------------------------------------------------------------- Windows 0.106.0 (item 304): rights, disks, links, the mouse


bool setWritable(const QString &folder, bool writable)
{
    int rc = -1;
    runTool(QStringLiteral("chmod"), {QStringLiteral("-R"), writable ? QStringLiteral("u+w") : QStringLiteral("a-w"), folder}, &rc);
    return rc == 0;
}

#ifdef Q_OS_ANDROID
extern "C" int qbfault_install(void);
extern "C" int qbfault_installed(void);
extern "C" void qbfault_reload(void);
#endif

bool mountSmallDisk(const QString &dir, int mb, QString *why)
{
    QDir().mkpath(dir);
#ifdef Q_OS_ANDROID
    // (Android 0.106.0, item 343) an app cannot mount a disk: the folder gets the room of one through the system test's fault rules in
    // this process (faultinject.cpp's "disk": writes under it fail with ENOSPC once mb megabytes are written; a file removed or
    // replaced there gives its bytes back), as tmpfs of that size does on Linux
    QByteArray ctl = qgetenv("QB_FAULT_CTL");
    if (ctl.isEmpty()) {
        ctl = QFile::encodeName(dir + QStringLiteral(".faults"));
        qputenv("QB_FAULT_CTL", ctl);
    }
    writeText(QFile::decodeName(ctl), QStringLiteral("disk %1/ ENOSPC %2\n").arg(QDir(dir).absolutePath()).arg(qint64(mb) * 1024 * 1024).toUtf8());
    if (qbfault_installed() <= 0 && qbfault_install() <= 0) {
        *why = QStringLiteral("the fault rules could not be put into the libraries' call tables");
        return false;
    }
    qbfault_reload();
    return true;
#endif
    int rc = -1;
    const QString out = runTool(QStringLiteral("mount"), {QStringLiteral("-t"), QStringLiteral("tmpfs"), QStringLiteral("-o"), QStringLiteral("size=%1m").arg(mb), QStringLiteral("tmpfs"), dir}, &rc, 10000);
    if (rc != 0)
        *why = QStringLiteral("mount: ") + out.simplified().right(200);
    return rc == 0;
}

void unmountSmallDisk(const QString &dir)
{
#ifdef Q_OS_ANDROID
    Q_UNUSED(dir);
    const QByteArray ctl = qgetenv("QB_FAULT_CTL");
    if (!ctl.isEmpty()) {
        writeText(QFile::decodeName(ctl), QByteArray());
        qbfault_reload();
    }
    return;
#endif
    int rc = -1;
    runTool(QStringLiteral("umount"), {dir}, &rc, 10000);
}

bool makeDirLink(const QString &target, const QString &link) { return QFile::link(target, link); }

bool isDirLink(const QString &path) { return QFileInfo(path).isSymLink(); }

bool giveToOtherOwner(const QString &dir, QString *why)
{
    if (::geteuid() != 0) {
        *why = QStringLiteral("needs root");
        return false;
    }
    return ::chown(QFile::encodeName(dir).constData(), 65534, 65534) == 0 && ::chmod(QFile::encodeName(dir).constData(), 0700) == 0;
}

void openToEveryone(const QString &dir) { ::chmod(QFile::encodeName(dir).constData(), 0777); }

bool closedToOwner(const QString &dir, QString *desc)
{
    struct stat st {};
    const bool statted = ::lstat(QFile::encodeName(dir).constData(), &st) == 0;
    *desc = statted ? QString::number(st.st_mode & 0777, 8) : QString();
    return statted && (st.st_mode & 077) == 0;
}

bool mouseScript(const QStringList &args)
{
#ifdef Q_OS_ANDROID
    return droid::mouseScript(args);
#endif
    QProcess x;
    x.start(QStringLiteral("xdotool"), args);
    if (!x.waitForStarted(5000))
        return false;
    waitFor([&x] { return x.state() == QProcess::NotRunning; }, 15000);
    settle(250);
    return x.exitStatus() == QProcess::NormalExit && x.exitCode() == 0;
}


// ---------------------------------------------------------------- Windows 0.106.0 (item 305): Windows' own windows through UI Automation


struct UiaRun {};

UiaRun *uiaStart(const QString &, const QStringList &, int) { return nullptr; }

bool uiaFinish(UiaRun *, QStringList *, QString *why)
{
    if (why)
        *why = QStringLiteral("UI Automation is Windows'");
    return false;
}


// (both systems)
namespace {
const QByteArray &caseDataDir()
{
    static const QByteArray v = qgetenv("QB_DATA_DIR");   // (taken before any switch: the case's own data folder on Windows)
    return v;
}
}

QByteArray dataHome()
{
    caseDataDir();
    if (!isWindows)
        return qgetenv("XDG_DATA_HOME");
    return QByteArray("qbdata:") + qgetenv("QB_DATA_DIR") + '\n' + qgetenv("XDG_DATA_HOME");
}

void setDataHome(const QByteArray &home)
{
    caseDataDir();
    auto put = [](const char *name, const QByteArray &v) {
        if (v.isEmpty())
            qunsetenv(name);
        else
            qputenv(name, v);
    };
    if (isWindows && home.startsWith("qbdata:")) {
        const QByteArray rest = home.mid(7);
        const int nl = int(rest.indexOf('\n'));
        put("QB_DATA_DIR", rest.left(nl));
        put("XDG_DATA_HOME", rest.mid(nl + 1));
        return;
    }
    put("XDG_DATA_HOME", home);
    if (isWindows)
        put("QB_DATA_DIR", home.isEmpty() ? caseDataDir() : QDir::toNativeSeparators(QString::fromUtf8(home) + QStringLiteral("/Quillbinder")).toUtf8());
}

} // namespace plat
} // namespace cs
