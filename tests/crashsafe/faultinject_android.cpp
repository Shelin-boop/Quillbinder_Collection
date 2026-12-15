// Android 0.106.0 (item 342): the system test's fault rules (faultinject.cpp, the same file, its wrappers named qbf_<function> here) in
// the system test's app: qbfault_install() puts the wrappers into the call tables of the app's own libraries and Qt's
// (tests/android/plthook.h), as LD_PRELOAD does on Linux and qbfault.dll's patch of the import tables on Windows. The app's main()
// calls it when QB_TEST_PRELOAD names "qbfault" (a sub-run of a case with faults, cs_faults.cpp); a library loaded later gets the
// hooks with the next call.
#include "faultinject.cpp"

#include "plthook.h"

extern "C" {

static int g_installed = 0;

/* bionic's checked forms, which a library built with _FORTIFY_SOURCE calls in place of write, pwrite and openat: the same rules */
static ssize_t qbf___write_chk(int fd, const void *buf, size_t n, size_t) { return write_common(fd, buf, n, 0, 0); }
static ssize_t qbf___pwrite_chk(int fd, const void *buf, size_t n, off_t off, size_t) { return write_common(fd, buf, n, off, 1); }
static ssize_t qbf___pwrite64_chk(int fd, const void *buf, size_t n, off_t off, size_t) { return write_common(fd, buf, n, off, 1); }
static int qbf___openat_2(int dirfd, const char *path, int flags) { return open_common(dirfd, path, flags, 0, 2); }

__attribute__((visibility("default"))) int qbfault_install(void)
{
    resolve();
    static const plthook::Hook hooks[] = {
        {"open", reinterpret_cast<void *>(&qbf_open)}, {"open64", reinterpret_cast<void *>(&qbf_open64)},
        {"openat", reinterpret_cast<void *>(&qbf_openat)}, {"openat64", reinterpret_cast<void *>(&qbf_openat64)},
        {"__open_2", reinterpret_cast<void *>(&qbf___open_2)}, {"write", reinterpret_cast<void *>(&qbf_write)},
        {"pwrite", reinterpret_cast<void *>(&qbf_pwrite)}, {"pwrite64", reinterpret_cast<void *>(&qbf_pwrite64)},
        {"fsync", reinterpret_cast<void *>(&qbf_fsync)}, {"fdatasync", reinterpret_cast<void *>(&qbf_fdatasync)},
        {"dup", reinterpret_cast<void *>(&qbf_dup)}, {"dup2", reinterpret_cast<void *>(&qbf_dup2)},
        {"dup3", reinterpret_cast<void *>(&qbf_dup3)}, {"close", reinterpret_cast<void *>(&qbf_close)},
        {"rename", reinterpret_cast<void *>(&qbf_rename)}, {"renameat", reinterpret_cast<void *>(&qbf_renameat)},
        {"renameat2", reinterpret_cast<void *>(&qbf_renameat2)}, {"linkat", reinterpret_cast<void *>(&qbf_linkat)},
        {"mkdir", reinterpret_cast<void *>(&qbf_mkdir)}, {"unlink", reinterpret_cast<void *>(&qbf_unlink)},
        {"ftruncate", reinterpret_cast<void *>(&qbf_ftruncate)}, {"ftruncate64", reinterpret_cast<void *>(&qbf_ftruncate64)},
        {"__open64_2", reinterpret_cast<void *>(&qbf___open64_2)}, {"__openat_2", reinterpret_cast<void *>(&qbf___openat_2)},
        {"__write_chk", reinterpret_cast<void *>(&qbf___write_chk)}, {"__pwrite_chk", reinterpret_cast<void *>(&qbf___pwrite_chk)},
        {"__pwrite64_chk", reinterpret_cast<void *>(&qbf___pwrite64_chk)},
    };
    g_installed = plthook::install(hooks, int(sizeof hooks / sizeof hooks[0]));
    qbfault_reload();
    return g_installed;
}

__attribute__((visibility("default"))) int qbfault_installed(void) { return g_installed; }

} // extern "C"
