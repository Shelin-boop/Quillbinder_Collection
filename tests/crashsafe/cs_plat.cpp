// The system test's platform layer (0.99.0): see cs_plat.h. The Linux half is what the cases did before, moved here
// unchanged; the Windows half (Q_OS_WIN) is compiled by the Windows run only and uses no POSIX header.
#include "cs_plat.h"

#include <atomic>
#include <thread>

#include "cs.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>
#include <QThread>
#include <QWidget>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>
#endif

#ifdef Q_OS_WIN
#include <QGuiApplication>
#include <QPixmap>
#include <QScreen>
#include <windows.h>
#else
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
#else
    return buildDir + QStringLiteral("/quillbinder");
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

void killHard(qint64 pid)
{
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
#ifdef Q_OS_WIN
    for (HWND h : windowsOf(pid))
        PostMessageW(h, WM_CLOSE, 0, 0);
#else
    ::kill(pid_t(pid), SIGTERM);
#endif
}

void crashProcess(qint64 pid)
{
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

bool focusMainWindow(qint64 processId)
{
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
    SetCursorPos(int((r.left + r.right) / 2), int((r.top + r.bottom) / 2));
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
#ifdef Q_OS_WIN
    if (QScreen *s = QGuiApplication::primaryScreen())
        s->grabWindow(0).save(file);
#else
    runTool(QStringLiteral("import"), {QStringLiteral("-window"), QStringLiteral("root"), file});
#endif
}

bool dragMouse(const QPoint &a, const QPoint &b)
{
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
    // the first list [helper's choice]: what rests on LD_PRELOAD, root, mounts, POSIX permissions and links, shell
    // scripts as helper programs, or the X server's key table; the Windows run refines it
    static const QMap<QString, QString> list = {
        {QStringLiteral("C-23"), QStringLiteral("mounts and permissions of folders")},
        {QStringLiteral("C-34"), QStringLiteral("fault injection by LD_PRELOAD")},
        {QStringLiteral("C-35"), QStringLiteral("fault injection by LD_PRELOAD")},
        {QStringLiteral("C-36"), QStringLiteral("fault injection by LD_PRELOAD")},
        {QStringLiteral("C-38"), QStringLiteral("fault injection by LD_PRELOAD")},
        {QStringLiteral("C-39"), QStringLiteral("fault injection by LD_PRELOAD")},
        {QStringLiteral("C-40"), QStringLiteral("symbolic links and permissions")},
        {QStringLiteral("S-D06"), QStringLiteral("fault injection by LD_PRELOAD")},
        {QStringLiteral("S-I12"), QStringLiteral("POSIX permissions and shell scripts")},
        {QStringLiteral("S-A04"), QStringLiteral("shell scripts as helper programs")},
        {QStringLiteral("S-A05"), QStringLiteral("shell scripts as helper programs")},
        {QStringLiteral("S-W17"), QStringLiteral("the X server's key table")},
        {QStringLiteral("U-20"), QStringLiteral("shell scripts as helper programs")},
        {QStringLiteral("X-04"), QStringLiteral("folder owners and POSIX permissions")},
        {QStringLiteral("X-10"), QStringLiteral("fault injection by LD_PRELOAD")},
        {QStringLiteral("X-11"), QStringLiteral("fault injection by LD_PRELOAD")},
        {QStringLiteral("X-12"), QStringLiteral("fault injection by LD_PRELOAD")},
        // 0.100.0: the X server's own mouse events (xdotool); a Linux build of an add-on's plug-in or engine stand-in
        {QStringLiteral("S-I13"), QStringLiteral("the X server's mouse (xdotool)")},
        {QStringLiteral("U-30"), QStringLiteral("the X server's mouse (xdotool)")},
        {QStringLiteral("S-A08"), QStringLiteral("the Translation Helper's stand-in engine is built for Linux (tests/crashsafe/tp-standin)")},
        {QStringLiteral("S-A09"), QStringLiteral("the part's package carries the Linux plug-in of Scratch Pad")},
    };
    // 0.99.0: Live Sync between real programs clicks in them through the driver, a library loaded by LD_PRELOAD
    if (caseId.startsWith(QLatin1String("S-F")) || caseId == QLatin1String("S-Q01") || caseId == QLatin1String("X-17") || caseId == QLatin1String("X-18"))   // (rc8: S-Q01, X-17, X-18 too)
        return QStringLiteral("the driver of real programs (LD_PRELOAD)");
    if (caseId.startsWith(QLatin1String("A-")))
        return QStringLiteral("a case of Android's own");
    return list.value(caseId);
#elif defined(Q_OS_ANDROID)
    // (Android 0.100.0, one harness) what rests on the real program as a second process (a tablet app cannot start one:
    // A-K01 and A-H01 end the app from outside instead), LD_PRELOAD, root, mounts, POSIX permissions and links, shell
    // scripts, the X server's keys and mouse, or a Linux build of a stand-in
    static const QMap<QString, QString> list = {
        {QStringLiteral("C-23"), QStringLiteral("mounts and permissions of folders")},
        {QStringLiteral("C-34"), QStringLiteral("fault injection by LD_PRELOAD")},
        {QStringLiteral("C-35"), QStringLiteral("fault injection by LD_PRELOAD")},
        {QStringLiteral("C-36"), QStringLiteral("fault injection by LD_PRELOAD")},
        {QStringLiteral("C-38"), QStringLiteral("fault injection by LD_PRELOAD")},
        {QStringLiteral("C-39"), QStringLiteral("fault injection by LD_PRELOAD")},
        {QStringLiteral("C-40"), QStringLiteral("symbolic links and permissions")},
        {QStringLiteral("C-43"), QStringLiteral("fault injection by LD_PRELOAD")},
        {QStringLiteral("S-D06"), QStringLiteral("fault injection by LD_PRELOAD")},
        {QStringLiteral("S-N01"), QStringLiteral("fault injection by LD_PRELOAD")},
        {QStringLiteral("S-I12"), QStringLiteral("POSIX permissions and shell scripts")},
        {QStringLiteral("S-A04"), QStringLiteral("shell scripts as helper programs")},
        {QStringLiteral("S-A05"), QStringLiteral("shell scripts as helper programs")},
        {QStringLiteral("S-W17"), QStringLiteral("the X server's key table")},
        {QStringLiteral("U-20"), QStringLiteral("shell scripts as helper programs")},
        {QStringLiteral("S-I13"), QStringLiteral("the X server's mouse (xdotool)")},
        {QStringLiteral("U-30"), QStringLiteral("the X server's mouse (xdotool)")},
        {QStringLiteral("S-A08"), QStringLiteral("the Translation Helper's stand-in engine is built for Linux (tests/crashsafe/tp-standin); A-A01 installs the real add-on")},
        {QStringLiteral("S-A09"), QStringLiteral("the part's package carries the Linux plug-in of Scratch Pad")},
        // (Android 0.100.0, the first full runs on the tablets)
        {QStringLiteral("S-A10"), QStringLiteral("the dictionary's package is made with tools/make-package.py (no Python on a tablet)")},
        {QStringLiteral("S-Z05"), QStringLiteral("GnuPG (gpg) makes the keys of other kinds; there is none on a tablet")},
        // (F1, item 161: on Android the check runs in the app's service of a process of its own; its files and states are
        // checked by v0100x on every system)
        {QStringLiteral("S-R07"), QStringLiteral("the model files of the case are read by the fake AI engine, a test library of the Linux build, which the tablet's app does not carry")},
        // (F1) the build's own Speech Transcription folder and the fake AI engine (QB_SPEECH_DIR, tests/crashsafe_tests.cpp): item 162
        {QStringLiteral("S-R06"), QStringLiteral("it runs Speech Transcription of the Linux build's folder with the fake AI engine, which the tablet's app does not carry (item 162)")},
        // (S-S03 runs since F1: the case turns the tablet's screen, plat::turnScreen)
    };
    // (Android 0.100.0) the Read Aloud and model cases rest on the fake AI engine, a test library of the Linux build
    // (tests/fake-ai-engine) that the tablet's app does not carry (to-do 160); the AI functions on a tablet: the user's check
    static const QStringList fakeEngine = {QStringLiteral("S-J01"), QStringLiteral("S-J03"),
                                           QStringLiteral("S-J04"), QStringLiteral("S-J05"), QStringLiteral("S-J07"),
                                           QStringLiteral("S-J08"), QStringLiteral("S-J09"), QStringLiteral("S-J10"),
                                           QStringLiteral("S-G05"),
                                           // (F1) its text comes from the fake engine's reading of the build's own test
                                           // recording (tool-plugins/speech/samples): item 162
                                           QStringLiteral("U-23")};
    // (S-J10 found a crash on the tablet without the engine, fixed in AiModelWindow::open and checked by v0100f on every
    // system; its other checks need the fake engine)
    if (fakeEngine.contains(caseId))
        return QStringLiteral("the fake AI engine, a test library of the Linux build, is not in the tablet's app");
    // the encrypted forms of the cases above (C-34e ...) for the same reason
    if (caseId.endsWith(QLatin1Char('e')) && list.contains(caseId.chopped(1)))
        return list.value(caseId.chopped(1));
    if (caseId.startsWith(QLatin1String("X-")))
        return QStringLiteral("the real program as a second process (a tablet app cannot start one)");
    if (caseId.startsWith(QLatin1String("S-F")) || caseId == QLatin1String("S-Q01") || caseId == QLatin1String("X-17") || caseId == QLatin1String("X-18"))   // (rc8: S-Q01, X-17, X-18 too)
        return QStringLiteral("the driver of real programs (LD_PRELOAD)");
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
    while (t.elapsed() < 15000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        if ((w->height() > w->width()) == upright)
            break;
        QThread::msleep(20);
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

} // namespace plat
} // namespace cs
