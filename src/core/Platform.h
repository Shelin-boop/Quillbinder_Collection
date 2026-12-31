#pragma once
// Small things that differ between Linux and Windows (port step W2, 2026-11-07).
// The Linux answers are the ones the program used before W2.
#include <QByteArray>
#include <QString>
#include <string>
#include <QStringList>

namespace qb {
namespace platform {

// Is a process with this id running on this computer? Linux: /proc/<pid> exists.
// Windows: the process exists and has not ended (also when it belongs to another user).
bool processAlive(qint64 pid);

// File patterns of plugin libraries: "*.so" (Linux), "*.dll" (Windows).
QStringList libraryPatterns();
// Is this file a plugin library of this system?
bool isLibraryFile(const QString &path);

// The name of the program file: "quillbinder" (Linux), "quillbinder.exe" (Windows).
QString programFileName();

// The system's name for add-on packages that carry libraries: "linux-x86_64" or "windows-x64".
// Add-ons without libraries have no platform and fit every system.
QString packagePlatform();

// Windows 0.106.0 (item 317): the path of an installed program by its name, as QStandardPaths::findExecutable finds it on the PATH;
// on Windows also LibreOffice in its own folder ("soffice", "libreoffice": %ProgramFiles%\LibreOffice\program\soffice.exe), whose
// setup does not put it on the PATH. "" when it is not installed.
QString findProgram(const QString &name);

// Windows 0.106.0 (C-34): a path for Windows' own file functions (MoveFileEx, RemoveDirectory ...) that also works past 260
// characters: absolute, with backslashes and the prefix \\?\ (\\?\UNC\ for a network path), as Qt's own file functions use
// it. Without it a deep project folder (a Scrivener project's working copy in a deep data folder) could not be saved.
std::wstring winPath(const QString &path);

// Windows 0.106.0 (C-34): brings an open file's data (a C runtime descriptor) to the disk (FlushFileBuffers). True when it
// reached the disk, and when the file system cannot sync (ERROR_INVALID_FUNCTION, ERROR_NOT_SUPPORTED, ERROR_INVALID_PARAMETER,
// ERROR_CALL_NOT_IMPLEMENTED: as EINVAL, ENOTSUP and ENOSYS from fsync on Linux), which is no error; false for a real error
// (an I/O error, a full disk). _commit counted every answer as an error.
bool commitFile(int fd);

// Windows 0.112.0: removes a file; one that another program, or another thread of this one, reads at that moment cannot be removed on
// Windows: tried again for up to 0.5 s. (Live Sync removes a deleted document's files once, right after the commit.)
bool removeFile(const QString &path);

// Windows 0.114.0: a running program, this one or another, has this library or program file loaded. Such a file cannot be replaced, and
// the folder it lies in cannot be moved aside, before that program has ended.
bool isLoadedFile(const QString &path);

// Windows 0.112.0: the network interface with this index (QNetworkInterface::index) is a piece of hardware with a connector or an
// antenna: a network card, also one on USB, or Wi-Fi. Not one that a program made: a VPN's (TAP adapters call themselves Ethernet),
// those of Hyper-V, WSL and other virtual machines, a network bridge.
bool isNetworkHardware(int interfaceIndex);

// 0.90.4 (Windows requirement W-03): Windows reports the AltGr key as Ctrl+Alt, so on a German keyboard AltGr+7
// ("{") ran the command on Ctrl+Alt+7 instead of typing. Qt's Windows platform tells the two apart when it is
// started with the switch "altgr" (then AltGr is Qt::GroupSwitchModifier). Given the present value of
// QT_QPA_PLATFORM this returns the value to set ("windows:altgr", or the value with ",altgr" added to its
// switches), or "" when nothing is to change: another platform is named, or the switch is there already.
QByteArray qpaWithAltGr(const QByteArray &current);

} // namespace platform
} // namespace qb
