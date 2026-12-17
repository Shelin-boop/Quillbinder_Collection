// The system test's platform layer (0.99.0): see cs_plat.h. The Linux half is what the cases did before, moved here
// unchanged; the Windows half (Q_OS_WIN) is compiled by the Windows run only and uses no POSIX header.
#include "cs_plat.h"

#include <atomic>
#include <thread>

#include "cs.h"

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

#include <sys/stat.h>
#include <csignal>
#include <sys/resource.h>
#include <unistd.h>

namespace cs {
namespace plat {

QString programPath(const QString &buildDir)
{
    return buildDir + QStringLiteral("/quillbinder");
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


void killHard(qint64 pid)
{
    ::kill(pid_t(pid), SIGKILL);
}

void terminate(qint64 pid)
{
    ::kill(pid_t(pid), SIGTERM);
}

void crashProcess(qint64 pid)
{
    ::kill(pid_t(pid), SIGSEGV);
}

QMap<QString, QString> crashEnv()
{
    return {};
}

bool alive(qint64 pid)
{
    return pid > 0 && ::kill(pid_t(pid), 0) == 0;
}

bool isRoot()
{
    return ::geteuid() == 0;
}

bool focusWindowTitled(qint64 pid, const QString &part)
{
    Q_UNUSED(pid);
    Q_UNUSED(part);
    return false;
}

bool returnToWindowTitled(qint64 pid, const QString &part)
{
    Q_UNUSED(pid);
    Q_UNUSED(part);
    return false;
}

QStringList windowNames(qint64 pid)
{
    return runTool(QStringLiteral("sh"), {QStringLiteral("-c"),
                                          QStringLiteral("for w in $(xdotool search --onlyvisible --pid %1); do xdotool getwindowname $w; done").arg(pid)})
        .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
}

QString findWindow(qint64 pid, const QString &titleRegex)
{
    return runTool(QStringLiteral("xdotool"), {QStringLiteral("search"), QStringLiteral("--onlyvisible"), QStringLiteral("--pid"),
                                               QString::number(pid), QStringLiteral("--name"), titleRegex})
        .section(QLatin1Char('\n'), 0, 0)
        .trimmed();
}

void focusWindow(const QString &id)
{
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
    runTool(QStringLiteral("xdotool"), QStringList{QStringLiteral("key")} + chords);
}

void screenshot(const QString &file)
{
    runTool(QStringLiteral("import"), {QStringLiteral("-window"), QStringLiteral("root"), file});
}

bool dragMouse(const QPoint &a, const QPoint &b)
{
    Q_UNUSED(a);
    Q_UNUSED(b);
    return false;   // Linux keeps its own code (xdotool in realDrag)
}

QString notOnThisPlatform(const QString &caseId)
{
    // Windows 0.100.0: the cases of Windows' own (cs_win0100.cpp); Android 0.100.0: Android's own (cs_android.cpp)
    if (caseId.startsWith(QLatin1String("W-")))
        return QStringLiteral("a case of Windows' own");
    if (caseId.startsWith(QLatin1String("A-")))
        return QStringLiteral("a case of Android's own");
    return QString();
}

bool turnScreen(QWidget *w, bool upright)
{
    Q_UNUSED(w)
    Q_UNUSED(upright)
    return false;
}

// ---------------------------------------------------------------- Windows 0.106.0 (items 302 to 304): processes, sockets, preloads


QList<ProcessInfo> processes(const QString &exeName)
{
    QList<ProcessInfo> out;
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

QMap<QString, QString> preloadEnv(const QString &library) { return {{QStringLiteral("LD_PRELOAD"), library}}; }

QString homeVariable() { return QStringLiteral("HOME"); }


// ---------------------------------------------------------------- Windows 0.106.0 (item 304): rights, disks, links, the mouse


bool setWritable(const QString &folder, bool writable)
{
    int rc = -1;
    runTool(QStringLiteral("chmod"), {QStringLiteral("-R"), writable ? QStringLiteral("u+w") : QStringLiteral("a-w"), folder}, &rc);
    return rc == 0;
}

bool mountSmallDisk(const QString &dir, int mb, QString *why)
{
    QDir().mkpath(dir);
    int rc = -1;
    const QString out = runTool(QStringLiteral("mount"), {QStringLiteral("-t"), QStringLiteral("tmpfs"), QStringLiteral("-o"), QStringLiteral("size=%1m").arg(mb), QStringLiteral("tmpfs"), dir}, &rc, 10000);
    if (rc != 0)
        *why = QStringLiteral("mount: ") + out.simplified().right(200);
    return rc == 0;
}

void unmountSmallDisk(const QString &dir)
{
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
