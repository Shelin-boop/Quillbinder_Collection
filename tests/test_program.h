#pragma once
// For suites that start this build's program as a process of its own (ls5, ls9, ls10): its file, and the folder it keeps its data in.
// Windows (2026-12-27): the file's name ends with .exe, and the data folder is named by QB_DATA_DIR (core/Paths.h), not by XDG_DATA_HOME.
// Without both, these suites found no program there, skipped their process checks and counted them as passed.
#include <QByteArray>
#include <QProcessEnvironment>
#include <QString>

namespace qbtest {

#ifdef QB_TEST_BUILD_DIR
inline QString program()
{
#ifdef Q_OS_WIN
    return QStringLiteral(QB_TEST_BUILD_DIR "/quillbinder.exe");
#else
    return QStringLiteral(QB_TEST_BUILD_DIR "/quillbinder");
#endif
}
#endif

// the data folder is <xdg>/Quillbinder on both systems: for a process that is started, and for this one
inline void setDataHome(QProcessEnvironment &env, const QString &xdg)
{
    env.insert(QStringLiteral("XDG_DATA_HOME"), xdg);
#ifdef Q_OS_WIN
    env.insert(QStringLiteral("QB_DATA_DIR"), xdg + QStringLiteral("/Quillbinder"));
#endif
}
inline void setDataHome(const QString &xdg)
{
    qputenv("XDG_DATA_HOME", xdg.toUtf8());
#ifdef Q_OS_WIN
    qputenv("QB_DATA_DIR", (xdg + QStringLiteral("/Quillbinder")).toUtf8());
#endif
}

} // namespace qbtest
