#pragma once
// (0.110.1) Milliseconds from some moment on, for what lasts a time: attempts per minute, frames per second, the pairing window, how old
// an announcement is. It never goes back, and it goes on while the computer sleeps. The calendar must not be used for these: with a
// date that was set back a device refused every connection until the old date had come again.
#include <QtGlobal>

#include <chrono>
#include <ctime>

namespace qb {
namespace collab {
namespace net {

inline qint64 runningMs()
{
#ifdef CLOCK_BOOTTIME
    timespec t{};
    if (clock_gettime(CLOCK_BOOTTIME, &t) == 0)
        return qint64(t.tv_sec) * 1000 + t.tv_nsec / 1000000;
#endif
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace net
} // namespace collab
} // namespace qb
