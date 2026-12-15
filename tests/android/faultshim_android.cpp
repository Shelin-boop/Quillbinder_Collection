// The fault shim of the suites' child runs (tests/faultshim.cpp) in the tablet's suites app (Android 0.106.0, item 340): the same file,
// its wrappers named qbshim_<function> here, put into the call tables of the app's libraries (tests/android/plthook.h) when a child
// run's QB_TEST_PRELOAD names "faultshim" (core/TestPreload.cpp calls qb_preload_faultshim at the start of the suite's main, as it
// loads the shim's DLL on Windows). Written for this test only.
#include "../faultshim.cpp"

#include "plthook.h"

// (bionic's checked form, which a library built with _FORTIFY_SOURCE calls in place of write)
static ssize_t qbshim___write_chk(int fd, const void *buf, size_t n, size_t) { return qbshim_write(fd, buf, n); }

extern "C" __attribute__((visibility("default"))) int qb_preload_faultshim(void)
{
    static const plthook::Hook hooks[] = {
        {"write", reinterpret_cast<void *>(&qbshim_write)},
        {"__write_chk", reinterpret_cast<void *>(&qbshim___write_chk)},
        {"fsync", reinterpret_cast<void *>(&qbshim_fsync)},
        {"close", reinterpret_cast<void *>(&qbshim_close)},
        {"fdatasync", reinterpret_cast<void *>(&qbshim_fdatasync)},
    };
    return plthook::install(hooks, int(sizeof hooks / sizeof hooks[0]));
}
