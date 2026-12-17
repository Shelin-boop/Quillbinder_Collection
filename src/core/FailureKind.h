#pragma once
// 0.92.0 (audit finding QBA-F06): the kind of a failed write, carried as a value beside its text. Before, the plain
// reason of a failed save ("The disk is full.") was chosen by English words in the error text ("no space left",
// "permission denied"); a system that words its errors in another language got "The files could not be written."
// The kind is noted where the write fails (from the system's error number) and read by the window that tells the
// failure. One slot for the save that runs: Project's save clears it at its start, and the first kind noted stays
// (the first failure is the cause).
#include <cerrno>

namespace qb {
namespace failure {

enum class Kind { None, DiskFull, ReadOnly, NoRights, DriveError, FolderGone, JournalInTheWay };

// (one slot per thread: the writer thread of a background save notes its own kind, which the save then carries over;
// defined once in FailureKind.cpp, so that a library that includes this file sees the program's slot: the suites on Android
// are libraries of their own)
Kind &slot();
inline void clear() { slot() = Kind::None; }
inline Kind last() { return slot(); }
inline void note(Kind k)
{
    if (slot() == Kind::None)
        slot() = k;
}
// The kind of a system error number; None for any other (the text then decides, as before).
inline Kind ofErrno(int e)
{
    switch (e) {
    case ENOSPC:
#ifdef EDQUOT
    case EDQUOT:
#endif
        return Kind::DiskFull;
    case EROFS:
        return Kind::ReadOnly;
    case EACCES:
    case EPERM:
        return Kind::NoRights;
    case EIO:
        return Kind::DriveError;
    default:
        return Kind::None;
    }
}
inline void noteErrno(int e) { note(ofErrno(e)); }
// Windows 0.106.0 (v0810 S-12): Qt sets no errno on Windows; the kind of Windows' own error number (GetLastError) of a failed
// write: a full disk said "The files could not be written." there instead of "The disk is full."
inline Kind ofWindowsError(unsigned long e)
{
    switch (e) {
    case 112:  // ERROR_DISK_FULL
    case 39:   // ERROR_HANDLE_DISK_FULL
    case 1295: // ERROR_DISK_QUOTA_EXCEEDED
        return Kind::DiskFull;
    case 19: // ERROR_WRITE_PROTECT
        return Kind::ReadOnly;
    case 5: // ERROR_ACCESS_DENIED
        return Kind::NoRights;
    case 1117: // ERROR_IO_DEVICE
    case 23:   // ERROR_CRC
    case 31:   // ERROR_GEN_FAILURE
        return Kind::DriveError;
    default:
        return Kind::None;
    }
}
// Windows' last error of this thread (0 elsewhere); taken right after the call that failed
unsigned long lastWindowsError();
inline void noteWindowsError(unsigned long e) { note(ofWindowsError(e)); }

} // namespace failure
} // namespace qb
