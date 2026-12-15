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

#ifdef Q_OS_WIN
#include <QGuiApplication>
#include <QPixmap>
#include <QScreen>
#include <winsock2.h>
#include <ws2tcpip.h>   // (ws2ipdef.h: MSVC's IPv6 tables of iphlpapi.h need it first)
#include <windows.h>
#include <iphlpapi.h>
#include <tlhelp32.h>
#include <aclapi.h>
#include <sddl.h>
#include <UIAutomation.h>
#include <memory>
#include <mutex>
#else
#include <sys/stat.h>
#include <csignal>
#include <sys/resource.h>
#include <unistd.h>
#endif

namespace cs {
namespace plat {

QString programPath(const QString &buildDir)
{
#ifdef Q_OS_WIN
    const QByteArray forced = qgetenv("QB_CS_PROGRAM");
    if (!forced.isEmpty())
        return QString::fromLocal8Bit(forced);
    for (const char *sub : {"", "/bin", "/Release", "/RelWithDebInfo", "/Debug"}) {
        const QString p = buildDir + QString::fromLatin1(sub) + QStringLiteral("/quillbinder.exe");
        if (QFileInfo::exists(p))
            return p;
    }
    return buildDir + QStringLiteral("/quillbinder.exe");
#elif defined(Q_OS_ANDROID)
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
#ifdef Q_OS_WIN
    return QStringLiteral("python");
#else
    return QStringLiteral("python3");
#endif
}

QString senderScript(const QString &sourceDir)
{
#ifdef Q_OS_WIN
    return sourceDir + QStringLiteral("/tests/crashsafe/sender_win.py");
#else
    return sourceDir + QStringLiteral("/tests/crashsafe/sender.py");
#endif
}

QStringList pythonIsolation() { return {QStringLiteral("-I")}; }

void prepareChild(QProcess *p)
{
#ifdef Q_OS_WIN
    Q_UNUSED(p);
#else
    p->setChildProcessModifier([] {
        struct rlimit rl = {0, 0};
        ::setrlimit(RLIMIT_CORE, &rl);
    });
#endif
}

#ifdef Q_OS_WIN
namespace {

struct WinFind {
    DWORD pid;
    QList<HWND> list;
};

BOOL CALLBACK collectWindows(HWND h, LPARAM lp)
{
    auto *f = reinterpret_cast<WinFind *>(lp);
    DWORD p = 0;
    GetWindowThreadProcessId(h, &p);
    if (p == f->pid && IsWindowVisible(h))
        f->list.append(h);
    return TRUE;
}

QList<HWND> windowsOf(qint64 pid)
{
    WinFind f{DWORD(pid), {}};
    EnumWindows(collectWindows, reinterpret_cast<LPARAM>(&f));
    return f.list;
}

QString titleOf(HWND h)
{
    wchar_t buf[512] = {};
    const int n = GetWindowTextW(h, buf, 511);
    return QString::fromWCharArray(buf, n);
}

int areaOf(HWND h)
{
    RECT r;
    if (!GetWindowRect(h, &r))
        return 0;
    return int(r.right - r.left) * int(r.bottom - r.top);
}

WORD vkOf(const QString &name, bool *ok)
{
    *ok = true;
    const QString n = name.toLower();
    if (n == QLatin1String("return") || n == QLatin1String("enter")) return VK_RETURN;
    if (n == QLatin1String("escape") || n == QLatin1String("esc")) return VK_ESCAPE;
    if (n == QLatin1String("tab")) return VK_TAB;
    if (n == QLatin1String("space")) return VK_SPACE;
    if (n == QLatin1String("end")) return VK_END;
    if (n == QLatin1String("home")) return VK_HOME;
    if (n == QLatin1String("delete")) return VK_DELETE;
    if (n == QLatin1String("backspace")) return VK_BACK;
    if (n == QLatin1String("up")) return VK_UP;
    if (n == QLatin1String("down")) return VK_DOWN;
    if (n == QLatin1String("left")) return VK_LEFT;
    if (n == QLatin1String("right")) return VK_RIGHT;
    if (n.size() == 1) {
        const QChar c = n.at(0);
        if (c.isLetterOrNumber() && c.unicode() < 128)
            return WORD(c.toUpper().unicode());
    }
    if (n.size() >= 2 && n.at(0) == QLatin1Char('f')) {
        bool num = false;
        const int k = n.mid(1).toInt(&num);
        if (num && k >= 1 && k <= 12)
            return WORD(VK_F1 + k - 1);
    }
    *ok = false;
    return 0;
}

void sendVk(WORD vk, bool up)
{
    INPUT in = {};
    in.type = INPUT_KEYBOARD;
    in.ki.wVk = vk;
    in.ki.dwFlags = (up ? KEYEVENTF_KEYUP : 0) | ((vk == VK_END || vk == VK_HOME || vk == VK_DELETE || vk == VK_UP || vk == VK_DOWN || vk == VK_LEFT || vk == VK_RIGHT) ? KEYEVENTF_EXTENDEDKEY : 0);
    SendInput(1, &in, sizeof(INPUT));
}

void sendMouse(DWORD flags)
{
    INPUT in = {};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = flags;
    SendInput(1, &in, sizeof(INPUT));
}

} // namespace
#endif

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
#ifdef Q_OS_WIN
    HANDLE h = OpenProcess(PROCESS_TERMINATE, FALSE, DWORD(pid));
    if (h) {
        TerminateProcess(h, 1);
        CloseHandle(h);
    }
#else
    ::kill(pid_t(pid), SIGKILL);
#endif
}

void terminate(qint64 pid)
{
    pid = realPid(pid);
#ifdef Q_OS_WIN
    for (HWND h : windowsOf(pid))
        PostMessageW(h, WM_CLOSE, 0, 0);
#else
    ::kill(pid_t(pid), SIGTERM);
#endif
}

void crashProcess(qint64 pid)
{
    pid = realPid(pid);
#ifdef Q_OS_WIN
    Q_UNUSED(pid);   // the program crashes itself: QB_TEST_CRASH (crashEnv)
#else
    ::kill(pid_t(pid), SIGSEGV);
#endif
}

QMap<QString, QString> crashEnv()
{
#ifdef Q_OS_WIN
    return {{QStringLiteral("QB_TEST_CRASH"), QStringLiteral("access")}};
#else
    return {};
#endif
}

bool alive(qint64 pid)
{
    pid = realPid(pid);
#ifdef Q_OS_WIN
    if (pid <= 0)
        return false;
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, DWORD(pid));
    if (!h)
        return false;
    const bool running = WaitForSingleObject(h, 0) == WAIT_TIMEOUT;
    CloseHandle(h);
    return running;
#else
    return pid > 0 && ::kill(pid_t(pid), 0) == 0;
#endif
}

bool isRoot()
{
#ifdef Q_OS_WIN
    return false;
#else
    return ::geteuid() == 0;
#endif
}

bool focusWindowTitled(qint64 pid, const QString &part)
{
#ifdef Q_OS_ANDROID
    return droid::focusWindowTitled(realPid(pid), part);
#endif
#ifdef Q_OS_WIN
    for (HWND h : windowsOf(pid))
        if (titleOf(h).contains(part)) {
            focusWindow(QString::number(reinterpret_cast<quintptr>(h)));
            settle(300);
            return true;
        }
    return false;
#else
    Q_UNUSED(pid);
    Q_UNUSED(part);
    return false;
#endif
}

bool returnToWindowTitled(qint64 pid, const QString &part)
{
#ifdef Q_OS_ANDROID
    return droid::returnToWindowTitled(realPid(pid), part);
#endif
#ifdef Q_OS_WIN
    for (HWND h : windowsOf(pid))
        if (titleOf(h).contains(part)) {
            const UINT scan = MapVirtualKeyW(VK_RETURN, MAPVK_VK_TO_VSC);
            PostMessageW(h, WM_KEYDOWN, VK_RETURN, LPARAM(1 | (scan << 16)));
            PostMessageW(h, WM_KEYUP, VK_RETURN, LPARAM(1 | (scan << 16) | (1u << 30) | (1u << 31)));
            return true;
        }
    return false;
#else
    Q_UNUSED(pid);
    Q_UNUSED(part);
    return false;
#endif
}

QStringList windowNames(qint64 pid)
{
#ifdef Q_OS_ANDROID
    return droid::windowNames(realPid(pid));
#endif
#ifdef Q_OS_WIN
    QStringList out;
    for (HWND h : windowsOf(pid)) {
        const QString t = titleOf(h);
        if (!t.isEmpty())
            out << t;
    }
    return out;
#else
    return runTool(QStringLiteral("sh"), {QStringLiteral("-c"),
                                          QStringLiteral("for w in $(xdotool search --onlyvisible --pid %1); do xdotool getwindowname $w; done").arg(pid)})
        .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
#endif
}

QString findWindow(qint64 pid, const QString &titleRegex)
{
#ifdef Q_OS_ANDROID
    return droid::findWindow(realPid(pid), titleRegex);
#endif
#ifdef Q_OS_WIN
    const QRegularExpression re(titleRegex);
    for (HWND h : windowsOf(pid))
        if (re.match(titleOf(h)).hasMatch())
            return QString::number(reinterpret_cast<quintptr>(h));
    return QString();
#else
    return runTool(QStringLiteral("xdotool"), {QStringLiteral("search"), QStringLiteral("--onlyvisible"), QStringLiteral("--pid"),
                                               QString::number(pid), QStringLiteral("--name"), titleRegex})
        .section(QLatin1Char('\n'), 0, 0)
        .trimmed();
#endif
}

void focusWindow(const QString &id)
{
#ifdef Q_OS_ANDROID
    return droid::focusWindow(id);
#endif
#ifdef Q_OS_WIN
    HWND h = reinterpret_cast<HWND>(quintptr(id.toULongLong()));
    if (!h)
        return;
    // Windows lets a program take the foreground only after an input event of its own. (Windows 0.100.0) A key that nothing
    // reads (VK_NONAME): a tap on Alt, used before, put a window that was in front already into its menu bar, and the typing
    // that followed went to the menus (the first system test on Windows: "handled 0")
    keybd_event(VK_NONAME, 0, 0, 0);
    keybd_event(VK_NONAME, 0, KEYEVENTF_KEYUP, 0);
    if (IsIconic(h))
        ShowWindow(h, SW_RESTORE);
    BringWindowToTop(h);
    SetForegroundWindow(h);
#else
    runTool(QStringLiteral("xdotool"), {QStringLiteral("windowfocus"), QStringLiteral("--sync"), id});
#endif
}

QString windowAtPoint(int x, int y)
{
#ifdef Q_OS_WIN
    POINT pt{x, y};
    HWND h = WindowFromPoint(pt);
    if (!h)
        return QStringLiteral("(none)");
    HWND top = GetAncestor(h, GA_ROOT);
    wchar_t cls[128] = {}, title[256] = {};
    GetClassNameW(top, cls, 128);
    GetWindowTextW(top, title, 256);
    DWORD pid = 0;
    GetWindowThreadProcessId(top, &pid);
    return QStringLiteral("%1 | %2 | %3").arg(QString::fromWCharArray(cls), QString::fromWCharArray(title)).arg(pid);
#else
    Q_UNUSED(x)
    Q_UNUSED(y)
    return QString();
#endif
}

bool focusMainWindow(qint64 processId)
{
#ifdef Q_OS_ANDROID
    return droid::focusMainWindow(realPid(processId));
#endif
#ifdef Q_OS_WIN
    HWND best = nullptr;
    int area = 0;
    for (HWND h : windowsOf(processId))
        if (areaOf(h) > area) {
            area = areaOf(h);
            best = h;
        }
    if (!best)
        return false;
    focusWindow(QString::number(reinterpret_cast<quintptr>(best)));
    settle(300);
    RECT r;
    GetWindowRect(best, &r);
    // (Windows 0.106.0, X-10 B: a notice of the program lies centred above its window, as a window it owns, and stays above it:
    // the click in the middle landed on the notice, and the keys typed next went into it. A point of the window itself is taken,
    // the middle first)
    POINT at{int((r.left + r.right) / 2), int((r.top + r.bottom) / 2)};
    const int wd = r.right - r.left, ht = r.bottom - r.top;
    static const int places[][2] = {{50, 50}, {50, 85}, {35, 85}, {65, 85}, {50, 20}, {25, 50}, {75, 50}};
    for (const auto &f : places) {
        const POINT p{r.left + wd * f[0] / 100, r.top + ht * f[1] / 100};
        if (HWND under = WindowFromPoint(p); under && GetAncestor(under, GA_ROOT) == best) {
            at = p;
            break;
        }
    }
    SetCursorPos(at.x, at.y);
    settle(100);
    sendMouse(MOUSEEVENTF_LEFTDOWN);
    sendMouse(MOUSEEVENTF_LEFTUP);
    settle(400);
    pressKey(QStringLiteral("ctrl+End"));
    settle(300);
    return true;
#else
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
#endif
}

void pressKeys(const QStringList &chords)
{
#ifdef Q_OS_ANDROID
    return droid::pressKeys(chords);
#endif
#ifdef Q_OS_WIN
    for (const QString &chord : chords) {
        QList<WORD> mods;
        WORD key = 0;
        bool ok = true;
        for (const QString &part : chord.split(QLatin1Char('+'))) {
            const QString p = part.toLower();
            if (p == QLatin1String("ctrl") || p == QLatin1String("control"))
                mods << VK_CONTROL;
            else if (p == QLatin1String("shift"))
                mods << VK_SHIFT;
            else if (p == QLatin1String("alt"))
                mods << VK_MENU;
            else
                key = vkOf(part, &ok);
        }
        if (!ok || !key)
            continue;
        for (WORD m : mods)
            sendVk(m, false);
        sendVk(key, false);
        sendVk(key, true);
        for (int i = int(mods.size()) - 1; i >= 0; --i)
            sendVk(mods.at(i), true);
        settle(60);
    }
#else
    runTool(QStringLiteral("xdotool"), QStringList{QStringLiteral("key")} + chords);
#endif
}

void screenshot(const QString &file)
{
#ifdef Q_OS_ANDROID
    return droid::screenshot(file);
#endif
#ifdef Q_OS_WIN
    if (QScreen *s = QGuiApplication::primaryScreen())
        s->grabWindow(0).save(file);
#else
    runTool(QStringLiteral("import"), {QStringLiteral("-window"), QStringLiteral("root"), file});
#endif
}

bool dragMouse(const QPoint &a, const QPoint &b)
{
#ifdef Q_OS_ANDROID
    return droid::dragMouse(a, b);
#endif
#ifdef Q_OS_WIN
    // the same movements as the xdotool call of the Linux harness. (Windows 0.100.0) They come from a thread of their own, as
    // xdotool is a program of its own: a drag's own loop (OLE's DoDragDrop, started by the press and the first move) holds
    // the window's thread until the button is up, so moves sent from that thread never came (S-B02 hung for 540 s)
    const QPoint mid = (a + b) / 2;
    std::atomic<bool> moved{false};
    std::thread mover([a, b, mid, &moved] {
        SetCursorPos(a.x(), a.y());
        ::Sleep(200);
        sendMouse(MOUSEEVENTF_LEFTDOWN);
        ::Sleep(200);
        SetCursorPos(a.x() + 12, a.y() + 12);
        ::Sleep(300);
        SetCursorPos(mid.x(), mid.y());
        ::Sleep(300);
        SetCursorPos(b.x(), b.y());
        ::Sleep(400);
        sendMouse(MOUSEEVENTF_LEFTUP);
        ::Sleep(200);
        moved = true;
    });
    QElapsedTimer t;
    t.start();
    while (!moved && t.elapsed() < 20000)
        settle(50);
    mover.join();
    settle(400);
    return true;
#else
    Q_UNUSED(a);
    Q_UNUSED(b);
    return false;   // Linux keeps its own code (xdotool in realDrag)
#endif
}

QString notOnThisPlatform(const QString &caseId)
{
#ifdef Q_OS_WIN
    // Windows 0.106.0 (items 302 to 305): every case runs on Windows, in its Windows form where it rests on Linux (the driver of real
    // programs and the fault hooks are libraries the test build loads, QB_TEST_PRELOAD; access lists and junctions for permissions and
    // links; a virtual disk for the full disk; batch files for shell scripts; SendInput for keys and mouse; Windows builds of the
    // stand-ins). Until 0.104.0 the first list [helper's choice] left 39 cases out here.
    if (caseId.startsWith(QLatin1String("A-")))
        return QStringLiteral("a case of Android's own");
    return QString();
#elif defined(Q_OS_ANDROID)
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

#ifdef Q_OS_WIN
namespace {

// the command line and the environment of another process, from its process block (PEB, 64-bit layout: ProcessParameters at
// 0x20; in RTL_USER_PROCESS_PARAMETERS the command line at 0x70, the environment at 0x80, its size at 0x3F0)
struct Pbi {
    PVOID reserved1;
    PVOID peb;
    PVOID reserved2[2];
    ULONG_PTR pid;
    ULONG_PTR parent;
};
using NtQip = LONG(NTAPI *)(HANDLE, int, PVOID, ULONG, PULONG);

bool readRemote(HANDLE h, const void *at, void *out, SIZE_T n)
{
    SIZE_T got = 0;
    return ReadProcessMemory(h, at, out, n, &got) && got == n;
}

void readBlock(HANDLE h, ProcessInfo *pi)
{
    static const auto ntqip = reinterpret_cast<NtQip>(reinterpret_cast<void *>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtQueryInformationProcess")));
    Pbi pbi = {};
    ULONG len = 0;
    if (!ntqip || ntqip(h, 0, &pbi, sizeof pbi, &len) != 0 || !pbi.peb)
        return;
    const auto *peb = static_cast<const BYTE *>(pbi.peb);
    PVOID params = nullptr;
    if (!readRemote(h, peb + 0x20, &params, sizeof params) || !params)
        return;
    const auto *pp = static_cast<const BYTE *>(params);
    struct { USHORT length; USHORT maximum; ULONG pad; PWSTR buffer; } cmd = {};
    if (readRemote(h, pp + 0x70, &cmd, sizeof cmd) && cmd.buffer && cmd.length > 0 && cmd.length < 65535) {
        QVector<wchar_t> b(cmd.length / 2 + 1, 0);
        if (readRemote(h, cmd.buffer, b.data(), cmd.length))
            pi->commandLine = QString::fromWCharArray(b.data(), cmd.length / 2);
    }
    PVOID env = nullptr;
    SIZE_T envSize = 0;
    if (readRemote(h, pp + 0x80, &env, sizeof env) && env && readRemote(h, pp + 0x3F0, &envSize, sizeof envSize)
        && envSize > 0 && envSize < 4 * 1024 * 1024) {
        QVector<wchar_t> b(int(envSize / 2) + 1, 0);
        if (readRemote(h, env, b.data(), envSize & ~SIZE_T(1))) {
            const wchar_t *p = b.data();
            const wchar_t *end = b.data() + envSize / 2;
            while (p < end && *p) {
                const QString one = QString::fromWCharArray(p);
                pi->environment << one;
                p += one.size() + 1;
            }
        }
    }
}

quint16 portOf(DWORD p) { return quint16(((p & 0xFF) << 8) | ((p >> 8) & 0xFF)); }

} // namespace

QList<ProcessInfo> processes(const QString &exeName)
{
    QList<ProcessInfo> out;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE)
        return out;
    PROCESSENTRY32W e;
    e.dwSize = sizeof e;
    const QString want = exeName.isEmpty() || exeName.endsWith(QLatin1String(".exe"), Qt::CaseInsensitive) ? exeName : exeName + QStringLiteral(".exe");
    for (BOOL more = Process32FirstW(snap, &e); more; more = Process32NextW(snap, &e)) {
        const QString name = QString::fromWCharArray(e.szExeFile);
        if (!want.isEmpty() && name.compare(want, Qt::CaseInsensitive) != 0)
            continue;
        ProcessInfo pi;
        pi.pid = e.th32ProcessID;
        pi.parent = e.th32ParentProcessID;
        pi.exe = name;
        if (HANDLE h = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, e.th32ProcessID)) {
            wchar_t path[MAX_PATH * 2];
            DWORD n = MAX_PATH * 2;
            if (QueryFullProcessImageNameW(h, 0, path, &n))
                pi.exe = QDir::fromNativeSeparators(QString::fromWCharArray(path, int(n)));
            readBlock(h, &pi);
            CloseHandle(h);
        }
        out << pi;
    }
    CloseHandle(snap);
    return out;
}

QStringList inetSocketsOf(qint64 pid, QString *how)
{
    QStringList out;
    *how = QStringLiteral("Windows' TCP and UDP tables (GetExtendedTcpTable, GetExtendedUdpTable)");
    for (ULONG family : {ULONG(AF_INET), ULONG(AF_INET6)}) {
        DWORD size = 0;
        GetExtendedTcpTable(nullptr, &size, FALSE, family, TCP_TABLE_OWNER_PID_LISTENER, 0);
        QByteArray buf(int(size) + 4096, 0);
        size = DWORD(buf.size());
        if (GetExtendedTcpTable(buf.data(), &size, FALSE, family, TCP_TABLE_OWNER_PID_LISTENER, 0) == NO_ERROR) {
            if (family == AF_INET) {
                const auto *t = reinterpret_cast<const MIB_TCPTABLE_OWNER_PID *>(buf.constData());
                for (DWORD i = 0; i < t->dwNumEntries; ++i)
                    if (t->table[i].dwOwningPid == DWORD(pid))
                        out << QStringLiteral("tcp %1").arg(portOf(t->table[i].dwLocalPort));
            } else {
                const auto *t = reinterpret_cast<const MIB_TCP6TABLE_OWNER_PID *>(buf.constData());
                for (DWORD i = 0; i < t->dwNumEntries; ++i)
                    if (t->table[i].dwOwningPid == DWORD(pid))
                        out << QStringLiteral("tcp %1").arg(portOf(t->table[i].dwLocalPort));
            }
        }
        size = 0;
        GetExtendedUdpTable(nullptr, &size, FALSE, family, UDP_TABLE_OWNER_PID, 0);
        QByteArray ubuf(int(size) + 4096, 0);
        size = DWORD(ubuf.size());
        if (GetExtendedUdpTable(ubuf.data(), &size, FALSE, family, UDP_TABLE_OWNER_PID, 0) == NO_ERROR) {
            if (family == AF_INET) {
                const auto *t = reinterpret_cast<const MIB_UDPTABLE_OWNER_PID *>(ubuf.constData());
                for (DWORD i = 0; i < t->dwNumEntries; ++i)
                    if (t->table[i].dwOwningPid == DWORD(pid))
                        out << QStringLiteral("udp %1").arg(portOf(t->table[i].dwLocalPort));
            } else {
                const auto *t = reinterpret_cast<const MIB_UDP6TABLE_OWNER_PID *>(ubuf.constData());
                for (DWORD i = 0; i < t->dwNumEntries; ++i)
                    if (t->table[i].dwOwningPid == DWORD(pid))
                        out << QStringLiteral("udp %1").arg(portOf(t->table[i].dwLocalPort));
            }
        }
    }
    out.removeDuplicates();
    return out;
}

QString preloadLibrary(const QString &buildDir, const QString &name) { return buildDir + QStringLiteral("/tests/%1.dll").arg(name); }

QMap<QString, QString> preloadEnv(const QString &library) { return {{QStringLiteral("QB_TEST_PRELOAD"), QDir::toNativeSeparators(library)}}; }

QString homeVariable() { return QStringLiteral("QB_DATA_DIR"); }

#else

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

#endif

// ---------------------------------------------------------------- Windows 0.106.0 (item 304): rights, disks, links, the mouse

#ifdef Q_OS_WIN
namespace {

QString sidString(PSID sid)
{
    LPWSTR str = nullptr;
    if (!sid || !ConvertSidToStringSidW(sid, &str))
        return QString();
    const QString out = QString::fromWCharArray(str);
    LocalFree(str);
    return out;
}

QString currentUserSid()
{
    static QString cached;
    if (!cached.isEmpty())
        return cached;
    HANDLE tok = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok))
        return QString();
    DWORD len = 0;
    GetTokenInformation(tok, TokenUser, nullptr, 0, &len);
    QByteArray buf(int(len), 0);
    if (GetTokenInformation(tok, TokenUser, buf.data(), len, &len))
        cached = sidString(reinterpret_cast<TOKEN_USER *>(buf.data())->User.Sid);
    CloseHandle(tok);
    return cached;
}

bool icacls(const QStringList &args, QString *out = nullptr)
{
    int rc = -1;
    const QString o = runTool(QStringLiteral("icacls"), args, &rc, 60000);
    if (out)
        *out = o;
    return rc == 0;
}

bool diskpart(const QString &script, QString *out)
{
    const QString file = QDir::tempPath() + QStringLiteral("/qb-diskpart-%1.txt").arg(QCoreApplication::applicationPid());
    writeText(file, script.toLocal8Bit());
    int rc = -1;
    *out = runTool(QStringLiteral("diskpart"), {QStringLiteral("/s"), QDir::toNativeSeparators(file)}, &rc, 120000);
    QFile::remove(file);
    return rc == 0;
}

void sendMouseInput(DWORD flags, DWORD data = 0)
{
    INPUT in = {};
    in.type = INPUT_MOUSE;
    in.mi.dwFlags = flags;
    in.mi.mouseData = data;
    SendInput(1, &in, sizeof in);
}

} // namespace

bool setWritable(const QString &folder, bool writable)
{
    const QString sid = QStringLiteral("*") + currentUserSid();
    const QString n = QDir::toNativeSeparators(folder);
    if (writable)
        return icacls({n, QStringLiteral("/remove:d"), sid, QStringLiteral("/T"), QStringLiteral("/C"), QStringLiteral("/Q")});
    // (writing and adding denied: (WD,AD); (W) would also deny SYNCHRONIZE, and nothing could be opened there to be read)
    return icacls({n, QStringLiteral("/deny"), sid + QStringLiteral(":(OI)(CI)(WD,AD)"), QStringLiteral("/T"), QStringLiteral("/C"), QStringLiteral("/Q")});
}

bool mountSmallDisk(const QString &dir, int mb, QString *why)
{
    QDir().mkpath(dir);
    const QString vhd = QDir::toNativeSeparators(dir + QStringLiteral(".vhd"));
    QFile::remove(vhd);
    QString out;
    const bool ok = diskpart(QStringLiteral("create vdisk file=\"%1\" maximum=%2 type=fixed\r\nselect vdisk file=\"%1\"\r\nattach vdisk\r\n"
                                            "create partition primary\r\nformat fs=ntfs quick label=QBSMALL\r\nassign mount=\"%3\"\r\n")
                                 .arg(vhd).arg(mb).arg(QDir::toNativeSeparators(dir)),
                             &out);
    if (!ok || !QFileInfo(dir).isDir()) {
        *why = QStringLiteral("diskpart: ") + out.simplified().right(300);
        unmountSmallDisk(dir);
        return false;
    }
    ULARGE_INTEGER total = {}, freeBytes = {};
    GetDiskFreeSpaceExW(reinterpret_cast<LPCWSTR>((QDir::toNativeSeparators(dir) + QLatin1Char('\\')).utf16()), &freeBytes, &total, nullptr);
    if (total.QuadPart == 0 || total.QuadPart > quint64(mb + 8) * 1024 * 1024) {
        *why = QStringLiteral("the folder is not the small disk (size %1 bytes)").arg(total.QuadPart);
        unmountSmallDisk(dir);
        return false;
    }
    return true;
}

void unmountSmallDisk(const QString &dir)
{
    const QString vhd = QDir::toNativeSeparators(dir + QStringLiteral(".vhd"));
    QString out;
    diskpart(QStringLiteral("select vdisk file=\"%1\"\r\ndetach vdisk\r\n").arg(vhd), &out);
    QFile::remove(vhd);
}

bool makeDirLink(const QString &target, const QString &link)
{
    int rc = -1;
    runTool(QStringLiteral("cmd"), {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"), QDir::toNativeSeparators(link), QDir::toNativeSeparators(target)}, &rc, 20000);
    return rc == 0 && isDirLink(link);
}

bool isDirLink(const QString &path)
{
    const DWORD a = GetFileAttributesW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(path).utf16()));
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_REPARSE_POINT);
}

bool giveToOtherOwner(const QString &dir, QString *why)
{
    const QString n = QDir::toNativeSeparators(dir);
    QString out;
    // SYSTEM owns it and alone may enter it (as a folder of another user that only that user may enter, mode 0700 on Linux)
    if (!icacls({n, QStringLiteral("/setowner"), QStringLiteral("*S-1-5-18")}, &out)
        || !icacls({n, QStringLiteral("/inheritance:r"), QStringLiteral("/grant:r"), QStringLiteral("*S-1-5-18:(OI)(CI)F")}, &out)) {
        *why = out.simplified().right(200);
        return false;
    }
    return true;
}

void openToEveryone(const QString &dir) { icacls({QDir::toNativeSeparators(dir), QStringLiteral("/grant"), QStringLiteral("*S-1-1-0:(OI)(CI)F")}); }

bool closedToOwner(const QString &dir, QString *desc)
{
    PSID owner = nullptr;
    PACL dacl = nullptr;
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (GetNamedSecurityInfoW(reinterpret_cast<LPCWSTR>(QDir::toNativeSeparators(dir).utf16()), SE_FILE_OBJECT,
                              OWNER_SECURITY_INFORMATION | DACL_SECURITY_INFORMATION, &owner, nullptr, &dacl, nullptr, &sd) != ERROR_SUCCESS) {
        *desc = QStringLiteral("(the access list cannot be read)");
        return false;
    }
    const QString own = sidString(owner);
    QStringList others, all;
    bool closed = dacl != nullptr;
    for (DWORD i = 0; dacl && i < dacl->AceCount; ++i) {
        void *ace = nullptr;
        if (!GetAce(dacl, i, &ace))
            continue;
        const auto *h = static_cast<ACE_HEADER *>(ace);
        if (h->AceType != ACCESS_ALLOWED_ACE_TYPE || (h->AceFlags & INHERIT_ONLY_ACE))
            continue;
        const QString sid = sidString(reinterpret_cast<PSID>(&static_cast<ACCESS_ALLOWED_ACE *>(ace)->SidStart));
        all << sid;
        if (sid != own && sid != currentUserSid() && sid != QLatin1String("S-1-5-18") && sid != QLatin1String("S-1-5-32-544"))
            others << sid;
    }
    LocalFree(sd);
    closed = closed && others.isEmpty();
    *desc = QStringLiteral("owner %1; let in: %2").arg(own, all.join(QLatin1Char(' ')));
    return closed;
}

bool mouseScript(const QStringList &args)
{
    std::atomic<bool> done{false};
    std::thread t([&args, &done] {
        for (int i = 0; i < args.size(); ++i) {
            const QString w = args.at(i);
            if (w == QLatin1String("mousemove") && i + 2 < args.size()) {
                SetCursorPos(args.at(i + 1).toInt(), args.at(i + 2).toInt());
                sendMouseInput(MOUSEEVENTF_MOVE);
                i += 2;
            } else if (w == QLatin1String("sleep") && i + 1 < args.size()) {
                QThread::msleep(ulong(args.at(i + 1).toDouble() * 1000));
                ++i;
            } else if ((w == QLatin1String("click") || w == QLatin1String("mousedown") || w == QLatin1String("mouseup")) && i + 1 < args.size()) {
                const int b = args.at(i + 1).toInt();
                ++i;
                if (b == 4 || b == 5) {
                    if (w != QLatin1String("mouseup"))
                        sendMouseInput(MOUSEEVENTF_WHEEL, DWORD(b == 4 ? WHEEL_DELTA : -WHEEL_DELTA));
                    continue;
                }
                const DWORD down = b == 3 ? MOUSEEVENTF_RIGHTDOWN : b == 2 ? MOUSEEVENTF_MIDDLEDOWN : MOUSEEVENTF_LEFTDOWN;
                const DWORD up = b == 3 ? MOUSEEVENTF_RIGHTUP : b == 2 ? MOUSEEVENTF_MIDDLEUP : MOUSEEVENTF_LEFTUP;
                if (w != QLatin1String("mouseup"))
                    sendMouseInput(down);
                if (w == QLatin1String("click"))
                    QThread::msleep(40);
                if (w != QLatin1String("mousedown"))
                    sendMouseInput(up);
            }
            QThread::msleep(20);
        }
        done = true;
    });
    waitFor([&done] { return done.load(); }, 30000);
    t.join();
    settle(250);
    return true;
}

#else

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

#endif

// ---------------------------------------------------------------- Windows 0.106.0 (item 305): Windows' own windows through UI Automation

#ifdef Q_OS_WIN
struct UiaRun {
    std::thread t;
    std::mutex m;
    QStringList seen;
    QString why;
    bool ok = false;
};

namespace {

template <typename T>
void release(T *&p)
{
    if (p)
        p->Release();
    p = nullptr;
}

struct Found {
    QRegularExpression re;
    QList<HWND> hits;
    HWND not_ = nullptr;   // (a window that is going: the one before a "window:" step)
};

BOOL CALLBACK ownDialog(HWND h, LPARAM lp)
{
    auto *f = reinterpret_cast<Found *>(lp);
    DWORD pid = 0;
    GetWindowThreadProcessId(h, &pid);
    if (pid != GetCurrentProcessId() || !IsWindowVisible(h))
        return TRUE;
    wchar_t cls[64] = {};
    GetClassNameW(h, cls, 64);
    if (QString::fromWCharArray(cls).startsWith(QLatin1String("Qt")))   // (the program's own windows are Qt's)
        return TRUE;
    wchar_t title[512] = {};
    GetWindowTextW(h, title, 512);
    if (h != f->not_ && f->re.match(QString::fromWCharArray(title)).hasMatch())
        f->hits << h;
    return TRUE;
}

HWND waitDialog(const QString &titleRegex, int ms, HWND notThis = nullptr)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        Found f{QRegularExpression(titleRegex), {}, notThis};
        EnumWindows(ownDialog, reinterpret_cast<LPARAM>(&f));
        if (!f.hits.isEmpty())
            return f.hits.first();
        QThread::msleep(150);
    }
    return nullptr;
}

QString titleOfWindow(HWND h)
{
    wchar_t title[512] = {};
    GetWindowTextW(h, title, 512);
    return QString::fromWCharArray(title);
}

// the first element below root whose AutomationId or Name is one of keys ("a|b|c"), of the control type when one is given
IUIAutomationElement *findElement(IUIAutomation *a, IUIAutomationElement *root, const QString &keys, CONTROLTYPEID type = 0)
{
    for (const QString &key : keys.split(QLatin1Char('|'))) {
        for (PROPERTYID prop : {UIA_AutomationIdPropertyId, UIA_NamePropertyId}) {
            VARIANT v;
            VariantInit(&v);
            v.vt = VT_BSTR;
            v.bstrVal = SysAllocString(reinterpret_cast<const OLECHAR *>(key.utf16()));
            IUIAutomationCondition *byKey = nullptr, *byType = nullptr, *both = nullptr;
            a->CreatePropertyCondition(prop, v, &byKey);
            VariantClear(&v);
            IUIAutomationElement *found = nullptr;
            if (byKey && type) {
                VARIANT tv;
                VariantInit(&tv);
                tv.vt = VT_I4;
                tv.lVal = type;
                a->CreatePropertyCondition(UIA_ControlTypePropertyId, tv, &byType);
                if (byType)
                    a->CreateAndCondition(byKey, byType, &both);
            }
            if (byKey)
                root->FindFirst(TreeScope_Descendants, both ? both : byKey, &found);
            release(both);
            release(byType);
            release(byKey);
            if (found)
                return found;
        }
    }
    return nullptr;
}

// the edit of a field: the field itself when it is one, else the first edit inside it (a combo box's own value is its chosen
// item, not what is typed); null when it has none. The caller releases it.
IUIAutomationElement *editOf(IUIAutomation *a, IUIAutomationElement *e)
{
    CONTROLTYPEID type = 0;
    e->get_CurrentControlType(&type);
    if (type == UIA_EditControlTypeId) {
        e->AddRef();
        return e;
    }
    IUIAutomationCondition *isEdit = nullptr;
    VARIANT tv;
    VariantInit(&tv);
    tv.vt = VT_I4;
    tv.lVal = UIA_EditControlTypeId;
    a->CreatePropertyCondition(UIA_ControlTypePropertyId, tv, &isEdit);
    IUIAutomationElement *edit = nullptr;
    if (isEdit)
        e->FindFirst(TreeScope_Descendants, isEdit, &edit);
    release(isEdit);
    return edit;
}

// (Windows 0.106.0, W-O01, W-O02) Windows' Open and Save windows fill their name field once they are shown, which can come
// after a value set at once: the value is set (UI Automation's value; else the edit's own window text), read back after a
// moment, and it counts only when it stayed; *read gets what was read
bool setValue(IUIAutomation *a, IUIAutomationElement *e, const QString &text, QString *read = nullptr)
{
    IUIAutomationElement *edit = editOf(a, e);
    IUIAutomationElement *target = edit ? edit : e;
    IUIAutomationValuePattern *vp = nullptr;
    target->GetCurrentPatternAs(UIA_ValuePatternId, __uuidof(IUIAutomationValuePattern), reinterpret_cast<void **>(&vp));
    UIA_HWND native = nullptr;
    target->get_CurrentNativeWindowHandle(&native);
    const HWND hw = static_cast<HWND>(native);
    auto readNow = [&]() -> QString {
        if (vp) {
            BSTR now = nullptr;
            if (SUCCEEDED(vp->get_CurrentValue(&now)) && now) {
                const QString got = QString::fromWCharArray(now);
                SysFreeString(now);
                return got;
            }
        }
        if (hw) {
            wchar_t buf[2048] = {0};
            SendMessageTimeoutW(hw, WM_GETTEXT, 2048, reinterpret_cast<LPARAM>(buf), SMTO_ABORTIFHUNG, 2000, nullptr);
            return QString::fromWCharArray(buf);
        }
        return QString();
    };
    bool stayed = false;
    QString got;
    if (vp) {
        BSTR b = SysAllocString(reinterpret_cast<const OLECHAR *>(text.utf16()));
        const HRESULT hr = vp->SetValue(b);
        SysFreeString(b);
        if (SUCCEEDED(hr)) {
            QThread::msleep(600);
            got = readNow();
            stayed = got == text;
        } else {
            got = QStringLiteral("(SetValue: 0x%1)").arg(quint32(hr), 8, 16, QLatin1Char('0'));
        }
    }
    if (!stayed && hw) {   // the edit's own window text
        SendMessageTimeoutW(hw, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(reinterpret_cast<const wchar_t *>(text.utf16())), SMTO_ABORTIFHUNG,
                            2000, nullptr);
        QThread::msleep(600);
        got = readNow();
        stayed = got == text;
    }
    if (read)
        *read = got;
    release(vp);
    release(edit);
    return stayed;
}

bool invoke(IUIAutomationElement *e)
{
    IUIAutomationInvokePattern *ip = nullptr;
    e->GetCurrentPatternAs(UIA_InvokePatternId, __uuidof(IUIAutomationInvokePattern), reinterpret_cast<void **>(&ip));
    if (!ip)
        return false;
    const HRESULT hr = ip->Invoke();
    release(ip);
    return SUCCEEDED(hr);
}

bool select(IUIAutomationElement *e)
{
    IUIAutomationSelectionItemPattern *sp = nullptr;
    e->GetCurrentPatternAs(UIA_SelectionItemPatternId, __uuidof(IUIAutomationSelectionItemPattern), reinterpret_cast<void **>(&sp));
    if (!sp)
        return false;
    const HRESULT hr = sp->Select();
    release(sp);
    return SUCCEEDED(hr);
}

void driveDialogs(UiaRun *run, QString titleRegex, QStringList steps, int ms)
{
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IUIAutomation *a = nullptr;
    CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IUIAutomation), reinterpret_cast<void **>(&a));
    auto say = [run](const QString &line) {
        std::lock_guard<std::mutex> g(run->m);
        run->seen << line;
    };
    auto stop = [run](const QString &why) {
        std::lock_guard<std::mutex> g(run->m);
        run->why = why;
    };
    if (!a) {
        stop(QStringLiteral("UI Automation is not there"));
        CoUninitialize();
        return;
    }
    HWND h = waitDialog(titleRegex, ms);
    if (!h) {
        stop(QStringLiteral("no window of Windows' own titled /%1/ within %2 s").arg(titleRegex).arg(ms / 1000));
        release(a);
        CoUninitialize();
        return;
    }
    say(QStringLiteral("window: ") + titleOfWindow(h));
    QThread::msleep(1000);   // (a file window fills its fields and folder view after it shows)
    bool all = true;
    for (const QString &step : steps) {
        const int colon = step.indexOf(QLatin1Char(':'));
        const QString kind = step.left(colon), arg = step.mid(colon + 1);
        if (kind == QLatin1String("window")) {
            QThread::msleep(500);
            h = waitDialog(arg, ms, h);   // (another window than the one the last step closed)
            if (!h) {
                stop(QStringLiteral("no next window titled /%1/").arg(arg));
                all = false;
                break;
            }
            say(QStringLiteral("window: ") + titleOfWindow(h));
            QThread::msleep(1000);
            continue;
        }
        bool done = false, typedOnce = false;
        QString lastRead;
        QElapsedTimer t;
        t.start();
        while (!done && !typedOnce && t.elapsed() < 8000) {
            IUIAutomationElement *root = nullptr;
            a->ElementFromHandle(h, &root);
            if (root) {
                if (kind == QLatin1String("edit")) {
                    const int eq = arg.indexOf(QLatin1Char('='));
                    IUIAutomationElement *e = findElement(a, root, arg.left(eq));
                    done = e && setValue(a, e, arg.mid(eq + 1), &lastRead);
                    if (!e)
                        lastRead = QStringLiteral("(no such field)");
                    release(e);
                } else if (kind == QLatin1String("type")) {
                    // (Windows 0.106.0, W-O02) the name typed key by key into the field, as a writer types it: Windows' Save window
                    // with a name in its field took a value set through UI Automation for display only and saved under the old name
                    // (the program then found that project there already). Everything in the field is selected first; each
                    // character is posted to the field itself, then the field is read until it holds the text.
                    const int eq = arg.indexOf(QLatin1Char('='));
                    IUIAutomationElement *e = findElement(a, root, arg.left(eq));
                    IUIAutomationElement *edit = e ? editOf(a, e) : nullptr;
                    UIA_HWND native = nullptr;
                    if (edit)
                        edit->get_CurrentNativeWindowHandle(&native);
                    if (native) {
                        const HWND hw = static_cast<HWND>(native);
                        const std::wstring text = arg.mid(eq + 1).toStdWString();
                        PostMessageW(hw, EM_SETSEL, 0, -1);
                        for (wchar_t c : text)
                            PostMessageW(hw, WM_CHAR, WPARAM(c), 1);
                        QElapsedTimer typed;
                        typed.start();
                        typedOnce = true;   // (typed once only: typing again would add to what is there)
                        while (typed.elapsed() < 4000) {
                            QThread::msleep(150);
                            wchar_t buf[1024] = {};
                            SendMessageTimeoutW(hw, WM_GETTEXT, 1024, LPARAM(buf), SMTO_ABORTIFHUNG, 1000, nullptr);
                            lastRead = QString::fromWCharArray(buf);
                            if (lastRead == arg.mid(eq + 1)) {
                                done = true;
                                break;
                            }
                        }
                    } else if (!e) {
                        lastRead = QStringLiteral("(no such field)");
                    }
                    release(edit);
                    release(e);
                } else if (kind == QLatin1String("enter")) {
                    // (Windows 0.106.0, W-O01, W-O02) Enter in a field, as a writer presses it after typing a file's name: the
                    // window takes the name as it does from the keyboard
                    IUIAutomationElement *e = findElement(a, root, arg);
                    IUIAutomationElement *edit = e ? editOf(a, e) : nullptr;
                    UIA_HWND native = nullptr;
                    if (edit)
                        edit->get_CurrentNativeWindowHandle(&native);
                    if (native) {
                        const HWND hw = static_cast<HWND>(native);
                        PostMessageW(hw, WM_KEYDOWN, VK_RETURN, 0x001C0001);
                        PostMessageW(hw, WM_CHAR, VK_RETURN, 0x001C0001);
                        PostMessageW(hw, WM_KEYUP, VK_RETURN, 0xC01C0001);
                        done = true;
                    }
                    release(edit);
                    release(e);
                } else if (kind == QLatin1String("invoke")) {
                    IUIAutomationElement *e = findElement(a, root, arg, UIA_ButtonControlTypeId);
                    if (!e)
                        e = findElement(a, root, arg);
                    done = e && invoke(e);
                    release(e);
                } else if (kind == QLatin1String("select")) {
                    IUIAutomationElement *e = findElement(a, root, arg);
                    done = e && select(e);
                    release(e);
                }
                release(root);
            }
            if (!done)
                QThread::msleep(250);
        }
        say(QStringLiteral("%1: %2").arg(step.left(300), done ? QStringLiteral("done") : QStringLiteral("NOT done") + (lastRead.isNull() ? QString() : QStringLiteral(" (it reads \"%1\")").arg(lastRead.left(200)))));
        if (!done) {
            stop(QStringLiteral("the step \"%1\" could not be done").arg(step.left(80)));
            all = false;
            // (a window left open would hold the program: Cancel, then Escape)
            IUIAutomationElement *root = nullptr;
            a->ElementFromHandle(h, &root);
            if (root) {
                IUIAutomationElement *cancel = findElement(a, root, QStringLiteral("2"), UIA_ButtonControlTypeId);
                if (!cancel || !invoke(cancel))
                    PostMessageW(h, WM_CLOSE, 0, 0);
                release(cancel);
                release(root);
            }
            break;
        }
        QThread::msleep(300);
    }
    if (all) {   // (whether the last window took its last step: a window still open after its Open or Save did not)
        QThread::msleep(1500);
        say(IsWindow(h) && IsWindowVisible(h) ? QStringLiteral("after: \"%1\" is still open").arg(titleOfWindow(h)) : QStringLiteral("after: closed"));
    }
    {
        std::lock_guard<std::mutex> g(run->m);
        run->ok = all;
    }
    release(a);
    CoUninitialize();
}

} // namespace

UiaRun *uiaStart(const QString &titleRegex, const QStringList &steps, int ms)
{
    auto *run = new UiaRun;
    run->t = std::thread(driveDialogs, run, titleRegex, steps, ms);
    return run;
}

bool uiaFinish(UiaRun *run, QStringList *seen, QString *why)
{
    if (!run)
        return false;
    waitFor([] { return false; }, 0);
    run->t.join();
    bool ok;
    {
        std::lock_guard<std::mutex> g(run->m);
        if (seen)
            *seen = run->seen;
        if (why)
            *why = run->why;
        ok = run->ok;
    }
    delete run;
    return ok;
}

#else

struct UiaRun {};

UiaRun *uiaStart(const QString &, const QStringList &, int) { return nullptr; }

bool uiaFinish(UiaRun *, QStringList *, QString *why)
{
    if (why)
        *why = QStringLiteral("UI Automation is Windows'");
    return false;
}

#endif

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
