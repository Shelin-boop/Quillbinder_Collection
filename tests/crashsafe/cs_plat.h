#pragma once
// The system test's own platform layer (0.99.0): what differs between Linux and Windows, in one place.
// Linux: signals, xdotool, ImageMagick's import, python3, the virtual display (the commands are the ones the cases
// always used). Windows (Q_OS_WIN; compiled by the Windows run, never on Linux): TerminateProcess, WM_CLOSE, SendInput,
// Qt's screen grab, python, the runner's own desktop (no Xvfb), the program as quillbinder.exe in its folder.
// Nothing here is called for a new reason on Linux: each function does what the code at its call site did before.
#include <QMap>
#include <QPoint>
#include <QString>
#include <QStringList>

class QProcess;
class QWidget;

namespace cs {
namespace plat {

constexpr bool isWindows =
    false;
// (Android 0.106.0) the system test's app on a tablet
constexpr bool isAndroid =
    true;

// the program under test: <build dir>/quillbinder (Windows: quillbinder.exe in the build dir, or in bin/ or Release/ of it;
// QB_CS_PROGRAM names it outright)
QString programPath(const QString &buildDir);
// the Python that runs the outside senders ("python3"; Windows: "python")
QString pythonProgram();
// the key sender's script in the source: sender.py (Windows: sender_win.py)
QString senderScript(const QString &sourceDir);
// arguments in front of the script ("-I" on Linux; the same on Windows)
QStringList pythonIsolation();

// a program started by a case: no core files (Linux); nothing on Windows
void prepareChild(QProcess *p);

// (Android 0.106.0) the process number of what a QProcess of the case started: on Android the launcher's second process
// (tests/android/childrun.h), elsewhere the process itself. killHard, terminate, crashProcess and alive take either.
qint64 pidOf(const QProcess *p);

// ending a program: the hard end (SIGKILL; TerminateProcess), the ordinary request to end (SIGTERM; WM_CLOSE to its
// windows), a real crash (SIGSEGV on Linux; on Windows the program's own QB_TEST_CRASH, see crashEnv)
void killHard(qint64 pid);
void terminate(qint64 pid);
void crashProcess(qint64 pid);
// the environment that makes the program crash by itself (Windows: QB_TEST_CRASH=access); empty on Linux
QMap<QString, QString> crashEnv();
bool alive(qint64 pid);
// (Android 0.109.0) Android's record of the end of the process `pid` (ApplicationExitInfo, Android 11 and later) is there, within `ms`:
// what the next start of the program reads in place of a session marker (core/CrashGuardAndroid.cpp)
bool endRecorded(qint64 pid, int ms);
bool isRoot();   // Linux: the user is root; Windows: false

// the titles of the visible windows of a program (xdotool search / getwindowname; EnumWindows)
QStringList windowNames(qint64 pid);
// (Windows 0.100.0) brings the process's window whose title contains part to the front (keys go to the foreground window
// there); false when there is none. Linux: false (its keys go to the window under xdotool's own choice)
bool focusWindowTitled(qint64 pid, const QString &part);
// (Windows 0.100.0) posts Return (WM_KEYDOWN/WM_KEYUP) straight to the process's window whose title contains part, for a
// window that did not get the foreground; false when there is none. Linux: false
bool returnToWindowTitled(qint64 pid, const QString &part);
// the id of the program's visible window whose title matches the regular expression (the first), "" for none
QString findWindow(qint64 pid, const QString &titleRegex);
void focusWindow(const QString &id);
// the program's main window (the largest visible one): raised, focused, the pointer in its middle, a click, then ctrl+End
bool focusMainWindow(qint64 pid);
// Windows 0.106.0: the top window at a point of the screen ("class | title | process id"; "" elsewhere): what is in front of a program
// that a pointer did not reach
QString windowAtPoint(int x, int y);
// keys to the focused window, one chord after the other: "ctrl+s", "Return", "Escape", "Tab", "space", "ctrl+End"
void pressKeys(const QStringList &chords);
inline void pressKey(const QString &chord) { pressKeys({chord}); }
// the whole screen as a picture file (import -window root; Windows: Qt's grab of the primary screen)
void screenshot(const QString &file);
// a mouse drag from a to b in global coordinates, with pauses (xdotool; SendInput); true when it ran
bool dragMouse(const QPoint &a, const QPoint &b);

// F1 (items 118, 122, 160): turns the tablet's screen upright (portrait) or wide (landscape) as a writer turns the tablet:
// the app asks Android for that orientation and waits (up to 15 s) until the window w has turned; true when it has. An app's
// window fills the screen, so on Android an upright window is a turned screen, not a resized window. Elsewhere: false.
bool turnScreen(QWidget *w, bool upright);

// (Android 0.106.0, item 343) the typing gate's sender on the tablet (tests/android/java/TestInput.java): Android's own key events into
// the window in front, at sender.py's rhythm, with sender.py's log; it ends early when stopFile appears (cs_plat_android.cpp)
namespace droid {
// (Android 0.106.0) the pointer's steps in the screen's pixels ("move x y", "down b", "up b", "click b", "scroll n", "sleep ms",
// "keydown ctrl|shift|alt", "keyup ..."): tests/android/java/TestInput.java; (Android 0.109.0) to the views of the window in
// front, in the process that shows it (cs_plat_android.cpp)
bool mouse(const QStringList &steps);
// what Android says of the program's window (TestWindow.java, facts), "error ..." without an answer
QString windowFacts();
// (Android 0.109.2) a point of Qt's global coordinates in the screen's pixels (Qt's coordinates start below Android's status bar)
QPoint onScreen(QWidget *of, const QPoint &global);
// where Android's on-screen keyboard begins, as the screen shows it, in Qt's coordinates: its height, counted from the screen's lower edge in pixels
// (without the program's own reckoning, mobile::keyboardTop, which was wrong by the status bar up to Android 0.112.0)
int keyboardEdge(QWidget *of);
// (Android 0.109.0) one key (Android's key code) down or up, from the process whose window is in front (the fake input of X-17, X-18)
bool key(int androidCode, bool down);
bool startSender(const QString &textFile, const QString &logFile, const QString &stopFile, const QString &profile, int seconds, quint32 seed,
                 int burst, double startDelay);
bool senderRunning();
void stopSender();
} // namespace droid

// (Android 0.106.0, item 344) the system test's fake AI engine and fake voice engine (tests/fakeqbai, tests/fakeqbvoice): Linux and
// Windows <build>/tests/fake-ai-engine/<libqbai> and fake-voice-engine/<libqbvoice>; Android the app's own libraries libqbfakeai.so and
// libqbfakevoice.so (tests/android/CMakeLists.txt)
QString fakeAiEngine(const QString &buildDir);
QString fakeVoiceEngine(const QString &buildDir);

// cases that make no sense on the platform: the reason, or "" (Windows: LD_PRELOAD faults, root and mounts, the
// layout tool of the X server ...; Linux: none)
QString notOnThisPlatform(const QString &caseId);

// ---- Windows 0.106.0 (items 302 to 304): what the cases of real programs read from Linux's /proc and set with LD_PRELOAD

// a running process: its program file, its command line and its environment ("NAME=value" each). Linux reads /proc,
// Windows the process itself (its program file, and the command line and environment in its process block); Android: none
struct ProcessInfo {
    qint64 pid = 0;
    qint64 parent = 0;
    QString exe;
    QString commandLine;
    QStringList environment;
};
// every process (exeName: only those whose program file is named so, "quillbinder" or "quillbinder.exe"; "" for all)
QList<ProcessInfo> processes(const QString &exeName = QString());
// the library of the system test that a program loads at its start: Linux <build>/tests/lib<name>.so (LD_PRELOAD),
// Windows <build>/tests/<name>.dll (QB_TEST_PRELOAD of the test build, core/TestPreload.h); the variable to set for it
QString preloadLibrary(const QString &buildDir, const QString &name);
QMap<QString, QString> preloadEnv(const QString &library);
// the device marker of a program's environment: which of the case's devices a process belongs to (Linux: HOME=<home>;
// Windows: QB_DATA_DIR=<data folder>, the folder the program keeps everything in there)
QString homeVariable();
// Windows 0.106.0: the home of the data folder of this process and of what it opens (Linux: XDG_DATA_HOME, the data folder is
// <home>/Quillbinder; Windows: QB_DATA_DIR=<home>\Quillbinder, the same layout; XDG_DATA_HOME means nothing to the program
// there). dataHome() gives a value that setDataHome() puts back as it was; setDataHome of nothing goes back to the case's own.
// A case reads a .scriv "afresh" with an empty home: on Windows that was the case's own data folder, with its working copies.
QByteArray dataHome();
void setDataHome(const QByteArray &home);

// a folder and everything in it made read-only for this user, or writable again (Linux: chmod -R a-w / u+w; Windows: an access
// list entry that denies this user writing and adding, icacls (WD,AD), taken away again); true when it was done
bool setWritable(const QString &folder, bool writable);
// a small disk of its own at the empty folder dir (Linux: tmpfs of mb megabytes, needs root; Windows: a virtual disk of mb megabytes,
// NTFS, put at the folder with diskpart, needs an administrator's rights); false with the reason
bool mountSmallDisk(const QString &dir, int mb, QString *why);
void unmountSmallDisk(const QString &dir);
// a link that makes the folder link lead to the folder target (Linux: a symbolic link; Windows: a junction, which needs no rights)
bool makeDirLink(const QString &target, const QString &link);
// a symbolic link, a junction or another reparse point (Windows); a symbolic link (Linux)
bool isDirLink(const QString &path);
// a folder that belongs to another account (Linux: user 65534, needs root; Windows: owned by SYSTEM, which an administrator can set)
bool giveToOtherOwner(const QString &dir, QString *why);
// a folder open to everyone (Linux: mode 0777; Windows: Everyone may do everything in it)
void openToEveryone(const QString &dir);
// the folder is closed to everyone but its owner: Linux no bit for the group and the others (*desc: the mode); Windows no access
// list entry that lets in another account than the owner, SYSTEM and the administrators (*desc: the accounts let in)
bool closedToOwner(const QString &dir, QString *desc);
// a series of pointer steps, xdotool's words: "mousemove x y", "sleep s", "click n", "mousedown n", "mouseup n" (1 left, 2 middle,
// 3 right, 4 and 5 the wheel); the events of the program under test go on meanwhile (Linux: xdotool; Windows: SendInput)
bool mouseScript(const QStringList &args);

// (Windows 0.106.0, item 305) Windows' own windows of this program (Open, Save, the folder choice, Print and the PDF printer's Save):
// driven through UI Automation from a thread of its own while the window is open (the window runs its own loop in the program's
// thread). start() waits up to ms for a window of this process whose title matches titleRegex (and that is no Qt window), then does
// the steps one after the other, each tried again for a few seconds:
//   "edit:<automation id or name>=<text>"   the text into a field (several ids may stand with "|": "1148|FileNameControlHost")
//   "invoke:<automation id or name>"        a button pressed ("1" is OK, Open, Save, Print; "2" Cancel)
//   "select:<name>"                         an entry of a list chosen (a printer)
//   "window:<title regex>"                  the next window to work in (the PDF printer's own Save window after Print)
// finish() waits for the thread and gives what it saw (the windows' titles, the steps done) and why it stopped; false when a step
// could not be done. Elsewhere: start() does nothing, finish() says why not.
struct UiaRun;
UiaRun *uiaStart(const QString &titleRegex, const QStringList &steps, int ms);
bool uiaFinish(UiaRun *run, QStringList *seen, QString *why);

} // namespace plat
} // namespace cs
