#pragma once
// A suite that starts the program, or itself again, as a process of its own (Android 0.106.0, item 340). Linux and Windows start the
// file; on Android an app cannot start a file of its own, and the suites app starts a second process of itself through its launcher
// (tests/android/childrun.h), whose QProcess the suite waits for, reads and ends as on Linux:
//   selfProgram() + selfArgs(args)   this suite again with args (Linux: QCoreApplication::applicationFilePath())
//   program(file)                    the program, whose file on Linux and Windows is `file` (Android: the launcher; its arguments
//                                    are the program's own, the launcher runs the program in the second process)
//   pidOf(process)                   the program's process number (Android: the second process, not its launcher)
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QString>
#include <QStringList>
#include <QThread>

namespace qbtest {

inline QString selfProgram()
{
#ifdef Q_OS_ANDROID
    return qEnvironmentVariable("QB_CHILD_LAUNCHER");
#else
    return QCoreApplication::applicationFilePath();
#endif
}

inline QStringList selfArgs(const QStringList &args)
{
#ifdef Q_OS_ANDROID
    return QStringList{QStringLiteral("--qb-harness"), QStringLiteral("--qb-suite"), qEnvironmentVariable("QB_SUITE_NAME")} + args;
#else
    return args;
#endif
}

inline QString program(const QString &file)
{
#ifdef Q_OS_ANDROID
    Q_UNUSED(file);
    return qEnvironmentVariable("QB_CHILD_LAUNCHER");
#else
    return file;
#endif
}

// the process number of what a QProcess started: on Android the second process behind the launcher (the slot whose "launcher" file
// names the QProcess's own process), so that a marker named by it, a signal or /proc reach the program itself; elsewhere the process
inline qint64 pidOf(const QProcess &p)
{
#ifdef Q_OS_ANDROID
    // (Android 0.106.0) the launcher writes its slot and the child its number a moment after the start: while the launcher runs and its
    // child's number is not there yet, that is waited for (up to 20 s), so that a number taken right after the start is the child's
    const QString ctl = qEnvironmentVariable("QB_CHILD_CTL");
    QElapsedTimer t;
    t.start();
    do {
        for (int n = 1; n <= 4 && !ctl.isEmpty(); ++n) {
            const QString dir = ctl + QStringLiteral("/child-%1").arg(n);
            QFile l(dir + QStringLiteral("/launcher")), c(dir + QStringLiteral("/pid"));
            if (l.open(QIODevice::ReadOnly) && QString::fromLatin1(l.readAll()).trimmed().toLongLong() == p.processId() && c.open(QIODevice::ReadOnly)) {
                const qint64 child = QString::fromLatin1(c.readAll()).trimmed().toLongLong();
                if (child > 0)
                    return child;
            }
        }
        if (ctl.isEmpty() || p.state() != QProcess::Running)
            break;
        QThread::msleep(50);
    } while (t.elapsed() < 20000);
#endif
    return p.processId();
}

} // namespace qbtest
