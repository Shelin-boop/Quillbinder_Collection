#include "core/CrashGuard.h"
// Android 0.100.0 (to-do item 121): crash reports on Android, in the format of Linux's and Windows' (core/CrashGuardCommon.cpp
// reads them; Help shows them). Two ways in:
//  - the fatal signals (SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL): a handler on its own stack writes crash-<time>-<pid>.txt
//    with calls that need no memory and no locks (the header, the recent actions prepared beforehand, a backtrace through
//    the unwinder of the NDK's C++ library with each frame's library and offset), then gives the signal back to Android,
//    which writes its own tombstone;
//  - Android 11 and later keep the reason of an app's last ends (ApplicationExitInfo): at the next start a crash or an
//    "app not responding" that no report of ours names (a crash in Java, an end Android forced) becomes a report too.
// No watchdog, no session markers (Android ends an app that is away without a word: that is no crash).
#include "AppInfo.h"
#include "core/Paths.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJniEnvironment>
#include <QJniObject>
#include <QMutex>
#include <QSocketNotifier>
#include <QtCore/qnativeinterface.h>

#include <dlfcn.h>
#include <fcntl.h>
#include <signal.h>
#include <unistd.h>
#include <unwind.h>

#include <cstdio>
#include <cstring>
#include <ctime>
#include <utility>

namespace qb {
namespace crash {

namespace {

bool g_installed = false;
QElapsedTimer g_clock;
QtMessageHandler g_prevHandler = nullptr;
QStringList g_log;
quint64 g_logCount = 0;
QMutex g_logMutex;
QStringList g_notes;
QString g_lastGroup;
std::function<void()> g_onTerm;

// what the signal handler writes without allocating: the report folder and the recent actions, prepared beforehand
char g_dir[512];
char g_notesText[48 * 200 + 1];
const int kFatal[] = {SIGSEGV, SIGABRT, SIGBUS, SIGFPE, SIGILL};
struct sigaction g_old[sizeof kFatal / sizeof kFatal[0]];
char g_altStack[64 * 1024];

void onQtMessage(QtMsgType type, const QMessageLogContext &ctx, const QString &msg)
{
    {
        static const char *const kinds[] = {"debug", "warning", "critical", "fatal", "info"};
        const QString line = QStringLiteral("+%1 s  %2: %3").arg(secondsSinceStart()).arg(QLatin1String(kinds[qBound(0, int(type), 4)]), msg);
        QMutexLocker lock(&g_logMutex);
        g_log.append(line);
        if (g_log.size() > 1000)
            g_log.removeFirst();
        ++g_logCount;
    }
    if (g_prevHandler)
        g_prevHandler(type, ctx, msg);
}

void writeNote(const QString &what, bool replaceLast)
{
    const QString line = QStringLiteral("+%1 s  %2\n").arg(secondsSinceStart()).arg(what.simplified().left(190));
    if (replaceLast && !g_notes.isEmpty())
        g_notes.last() = line;
    else
        g_notes.append(line);
    if (g_notes.size() > 48)
        g_notes.removeFirst();
    const QByteArray all = g_notes.join(QString()).toUtf8().left(int(sizeof g_notesText) - 1);
    std::memcpy(g_notesText, all.constData(), size_t(all.size()));
    g_notesText[all.size()] = 0;
}

// ---- async-signal-safe output
void put(int fd, const char *s, size_t n)
{
    while (n > 0) {
        const ssize_t w = ::write(fd, s, n);
        if (w <= 0)
            return;
        s += w;
        n -= size_t(w);
    }
}
void put(int fd, const char *s) { put(fd, s, std::strlen(s)); }
void putNum(int fd, long long v)
{
    char b[24];
    int i = sizeof b;
    const bool neg = v < 0;
    unsigned long long u = neg ? 0ULL - (unsigned long long)v : (unsigned long long)v;
    do {
        b[--i] = char('0' + u % 10);
        u /= 10;
    } while (u && i > 1);
    if (neg)
        b[--i] = '-';
    put(fd, b + i, sizeof b - size_t(i));
}
void putHex(int fd, unsigned long long v)
{
    char b[20];
    int i = sizeof b;
    do {
        b[--i] = "0123456789abcdef"[v & 15];
        v >>= 4;
    } while (v && i > 2);
    b[--i] = 'x';
    b[--i] = '0';
    put(fd, b + i, sizeof b - size_t(i));
}
const char *signalName(int sig)
{
    switch (sig) {
    case SIGSEGV: return "SIGSEGV (segmentation fault)";
    case SIGABRT: return "SIGABRT (aborted)";
    case SIGBUS: return "SIGBUS (bus error)";
    case SIGFPE: return "SIGFPE (floating point error)";
    case SIGILL: return "SIGILL (illegal instruction)";
    default: return "signal (fatal signal)";
    }
}

struct Frames {
    uintptr_t pc[64];
    int n = 0;
};
_Unwind_Reason_Code onFrame(_Unwind_Context *ctx, void *arg)
{
    auto *f = static_cast<Frames *>(arg);
    const uintptr_t pc = _Unwind_GetIP(ctx);
    if (pc && f->n < 64)
        f->pc[f->n++] = pc;
    return f->n < 64 ? _URC_NO_REASON : _URC_END_OF_STACK;
}

void onFatal(int sig, siginfo_t *si, void *uctx)
{
    static volatile sig_atomic_t busy = 0;
    if (!busy) {
        busy = 1;
        char path[700];
        // crash-<unix time>-<pid>.txt
        char num[48];
        int k = 0;
        auto addNum = [&](long long v) {
            char t[24];
            int i = sizeof t;
            do {
                t[--i] = char('0' + v % 10);
                v /= 10;
            } while (v && i > 0);
            while (i < int(sizeof t) && k < int(sizeof num) - 1)
                num[k++] = t[i++];
        };
        addNum((long long)::time(nullptr));
        num[k++] = '-';
        addNum((long long)::getpid());
        num[k] = 0;
        std::strcpy(path, g_dir);
        std::strcat(path, "/crash-");
        std::strcat(path, num);
        std::strcat(path, ".txt");
        const int fd = ::open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
        if (fd >= 0) {
            put(fd, "Quillbinder crash report\nVersion: " QB_APP_VERSION " (Android)\nUnix time: ");
            putNum(fd, (long long)::time(nullptr));
            put(fd, "\nProcess: ");
            putNum(fd, (long long)::getpid());
            put(fd, "\nSignal: ");
            putNum(fd, sig);
            put(fd, " ");
            put(fd, signalName(sig));
            put(fd, "\nAddress: ");
            putHex(fd, (unsigned long long)(uintptr_t)(si ? si->si_addr : nullptr));
            put(fd, "\n\n== Recent actions\n");
            put(fd, g_notesText);
            put(fd, "\n== Backtrace (library + offset)\n");
            Frames f;
            _Unwind_Backtrace(onFrame, &f);
            for (int i = 0; i < f.n; ++i) {
                put(fd, "#");
                putNum(fd, i);
                put(fd, " pc ");
                Dl_info info;
                if (::dladdr(reinterpret_cast<void *>(f.pc[i]), &info) && info.dli_fname) {
                    putHex(fd, (unsigned long long)(f.pc[i] - uintptr_t(info.dli_fbase)));
                    put(fd, " ");
                    const char *slash = std::strrchr(info.dli_fname, '/');
                    put(fd, slash ? slash + 1 : info.dli_fname);
                    if (info.dli_sname) {
                        put(fd, " (");
                        put(fd, info.dli_sname);
                        put(fd, ")");
                    }
                } else {
                    putHex(fd, (unsigned long long)f.pc[i]);
                }
                put(fd, "\n");
            }
            put(fd, "\nAndroid's own record of this end (its tombstone) is kept by Android.\n");
            ::close(fd);
        }
    }
    // give the signal back to Android (its own handler writes the tombstone and ends the app)
    for (size_t i = 0; i < sizeof kFatal / sizeof kFatal[0]; ++i) {
        if (kFatal[i] == sig) {
            ::sigaction(sig, &g_old[i], nullptr);
            if (g_old[i].sa_flags & SA_SIGINFO) {
                if (g_old[i].sa_sigaction) {
                    g_old[i].sa_sigaction(sig, si, uctx);
                    return;
                }
            } else if (g_old[i].sa_handler != SIG_DFL && g_old[i].sa_handler != SIG_IGN && g_old[i].sa_handler) {
                g_old[i].sa_handler(sig);
                return;
            }
        }
    }
    ::raise(sig);
}

// Android 11 and later: the reasons of the app's last ends; a crash or "not responding" no report names becomes one
void reportPreviousEnds()
{
    const QJniObject context = QNativeInterface::QAndroidApplication::context();
    if (!context.isValid() || QJniObject::getStaticField<jint>("android/os/Build$VERSION", "SDK_INT") < 30)
        return;
    const QJniObject am = context.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
                                                   QJniObject::fromString(QStringLiteral("activity")).object<jstring>());
    const QJniObject pkg = context.callObjectMethod("getPackageName", "()Ljava/lang/String;");
    if (!am.isValid() || !pkg.isValid())
        return;
    const QJniObject list = am.callObjectMethod("getHistoricalProcessExitReasons", "(Ljava/lang/String;II)Ljava/util/List;",
                                                pkg.object<jstring>(), jint(0), jint(5));
    if (!list.isValid())
        return;
    // the ends already looked at (F1: by their keys, not by the newest time: a record that came in late was lost)
    const QString seenFile = QDir(QString::fromLocal8Bit(g_dir)).filePath(QStringLiteral(".exits-seen"));
    QFile seen(seenFile);
    QStringList seenKeys = seen.open(QIODevice::ReadOnly) ? QString::fromUtf8(seen.readAll()).split(QLatin1Char('\n')) : QStringList();
    seen.close();
    const QStringList before = seenKeys;
    const int n = list.callMethod<jint>("size");
    QList<QJniObject> infos;
    QList<ExitRecord> records;
    for (int i = 0; i < n; ++i) {
        const QJniObject info = list.callObjectMethod("get", "(I)Ljava/lang/Object;", jint(i));
        ExitRecord r;
        r.pid = info.callMethod<jint>("getPid");
        r.timestamp = info.callMethod<jlong>("getTimestamp");
        infos << info;
        records << r;
    }
    const QList<int> fresh = newExitRecords(records, &seenKeys);
    QStringList told;
    for (int i : fresh) {
        const QJniObject &info = infos.at(i);
        const jint reason = info.callMethod<jint>("getReason");
        const qint64 when = records.at(i).timestamp;
        const jint pid = jint(records.at(i).pid);
        told << QStringLiteral("%1 (reason %2)").arg(pid).arg(reason);
        // REASON_CRASH 4 (Java), REASON_CRASH_NATIVE 5, REASON_ANR 6
        if (reason != 4 && reason != 5 && reason != 6)
            continue;
        const qint64 secs = when / 1000;
        bool named = false;
        for (const QString &f : QDir(QString::fromLocal8Bit(g_dir)).entryList({QStringLiteral("crash-*-%1.txt").arg(pid)}, QDir::Files))
            named = named || !f.isEmpty();
        if (named)
            continue;
        const QString description = info.callObjectMethod("getDescription", "()Ljava/lang/String;").toString();
        const QString kind = reason == 6 ? QStringLiteral("ANR (the app did not respond)")
                             : reason == 5 ? QStringLiteral("NATIVE (a crash in the program's code)")
                                           : QStringLiteral("JAVA (a crash in Android's part of the app)");
        QFile out(QDir(QString::fromLocal8Bit(g_dir)).filePath(QStringLiteral("crash-%1-%2.txt").arg(secs).arg(pid)));
        if (!out.open(QIODevice::WriteOnly))
            continue;
        QByteArray text = "Quillbinder crash report\nVersion: " QB_APP_VERSION " (Android; this is the version of the next start)\n";
        text += "Unix time: " + QByteArray::number(secs) + "\nProcess: " + QByteArray::number(pid) + "\nSignal: " +
                QByteArray::number(reason) + ' ' + kind.toUtf8() + "\n\n== Android's record of the end (ApplicationExitInfo)\n" +
                description.toUtf8() + '\n';
        // the record of "not responding" is text (the threads' stacks); a native crash's tombstone is binary and stays out
        if (reason == 6) {
            const QJniObject in = info.callObjectMethod("getTraceInputStream", "()Ljava/io/InputStream;");
            if (in.isValid()) {
                QByteArray trace;
                QJniEnvironment env;
                jbyteArray buf = env->NewByteArray(8192);
                while (trace.size() < 512 * 1024) {
                    const jint got = in.callMethod<jint>("read", "([B)I", buf);
                    if (got <= 0)
                        break;
                    const int old = int(trace.size());
                    trace.resize(old + got);
                    env->GetByteArrayRegion(buf, 0, got, reinterpret_cast<jbyte *>(trace.data() + old));
                }
                env->DeleteLocalRef(buf);
                in.callMethod<void>("close");
                text += "\n== The threads (Android's trace)\n" + trace;
            }
        }
        out.write(text);
    }
    qInfo("crash guard: Android's record of the last ends: %d, new: %s", int(n),
          told.isEmpty() ? "none" : qPrintable(told.join(QStringLiteral(", "))));
    if (seenKeys != before && seen.open(QIODevice::WriteOnly | QIODevice::Truncate))
        seen.write(seenKeys.join(QLatin1Char('\n')).toUtf8());
}

} // namespace

QString reportDir() { return dataDir() + QLatin1String("/CrashReports"); }
QString sessionDir() { return dataDir() + QLatin1String("/sessions"); }

void install()
{
    if (g_installed)
        return;
    g_installed = true;
    g_clock.start();
    QDir().mkpath(reportDir());
    const QByteArray dir = QFile::encodeName(reportDir()).left(int(sizeof g_dir) - 1);
    std::memcpy(g_dir, dir.constData(), size_t(dir.size()));
    g_dir[dir.size()] = 0;
    g_prevHandler = qInstallMessageHandler(onQtMessage);
    stack_t ss{};
    ss.ss_sp = g_altStack;
    ss.ss_size = sizeof g_altStack;
    ::sigaltstack(&ss, nullptr);
    struct sigaction sa{};
    sa.sa_sigaction = onFatal;
    sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
    sigemptyset(&sa.sa_mask);
    for (size_t i = 0; i < sizeof kFatal / sizeof kFatal[0]; ++i)
        ::sigaction(kFatal[i], &sa, &g_old[i]);
    reportPreviousEnds();
}

bool isInstalled() { return g_installed; }

void setSnapshot(const QByteArray &) {}

void note(const QString &what)
{
    g_lastGroup.clear();
    writeNote(what, false);
}

void noteInGroup(const QString &group, const QString &what)
{
    const bool same = !group.isEmpty() && group == g_lastGroup;
    g_lastGroup = group;
    writeNote(what, same);
}

QString recentActions() { return g_notes.join(QString()); }

QString buildId() { return QString(); }

qint64 secondsSinceStart() { return g_clock.isValid() ? g_clock.elapsed() / 1000 : 0; }

QStringList logLines()
{
    QMutexLocker lock(&g_logMutex);
    return g_log;
}

quint64 logCount()
{
    QMutexLocker lock(&g_logMutex);
    return g_logCount;
}

QList<PreviousEnd> beginSession() { return {}; }
void setSessionProject(const QString &) {}
void endSession() {}

// (Android 0.109.0) SIGTERM, SIGINT and SIGHUP as on Linux: the save runs in the main thread (from its event loop, through a pipe
// that the signal's handler writes one byte to), then the process ends with 0, or 1 when the save failed. Android itself ends an app
// with SIGKILL after it was put away (and saved then: android/MobileStart.cpp); a SIGTERM comes from a command, and the program
// ended without saving (X-03 on the tablet: the last key lost, and no normal end; the full run of 2026-12-20)
namespace {
int g_termPipe[2] = {-1, -1};
QSocketNotifier *g_termNotifier = nullptr;

void onTermSignal(int sig)
{
    const char c = char(sig);
    if (g_termPipe[1] >= 0) {
        const ssize_t r = ::write(g_termPipe[1], &c, 1);
        (void)r;
    }
    // the end comes all the same, if the main thread does not get to the save within 30 s (a thread that stands, a process
    // that Android holds still): SIGALRM's own action ends the process
    ::alarm(30);
}
} // namespace
} // namespace crash
} // namespace qb

// a test app's second process: its exit code to the test first (tests/android/childrun.cpp; src/main.cpp does the same at its end)
extern "C" __attribute__((weak)) void qb_android_ending(int rc);

namespace qb {
namespace crash {

void onTermination(std::function<void()> save)
{
    g_onTerm = std::move(save);
    if (g_termNotifier || !QCoreApplication::instance())
        return;
    if (::pipe2(g_termPipe, O_CLOEXEC | O_NONBLOCK) != 0) {
        g_termPipe[0] = g_termPipe[1] = -1;
        return;
    }
    g_termNotifier = new QSocketNotifier(qintptr(g_termPipe[0]), QSocketNotifier::Read, QCoreApplication::instance());
    QObject::connect(g_termNotifier, &QSocketNotifier::activated, g_termNotifier, [] {
        char c = 0;
        while (::read(g_termPipe[0], &c, 1) > 0) {
        }
        g_termNotifier->setEnabled(false);
        if (g_onTerm)
            g_onTerm();
        const int rc = terminationSaveFailed() ? 1 : 0;
        if (qb_android_ending)
            qb_android_ending(rc);
        std::fflush(nullptr);
        ::_exit(rc);
    });
    struct sigaction sa {};
    sa.sa_handler = onTermSignal;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = SA_RESTART;
    for (const int sig : {SIGTERM, SIGINT, SIGHUP})
        ::sigaction(sig, &sa, nullptr);
}

void setFreezeSeconds(int) {}
void startWatchdog(int) {}

QString readable(const QString &text) { return text; }

} // namespace crash
} // namespace qb
