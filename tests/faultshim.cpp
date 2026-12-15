// A small LD_PRELOAD library for the checks of qb_audit1_tests (0.64.1): makes write(), fsync() and
// fdatasync() fail for files below one folder, as a full disk (ENOSPC) or a failing drive (EIO) would.
//   QB_SHIM_DIR=<folder>   the files whose path starts with it
//   QB_SHIM_MODE=write     write() fails with ENOSPC
//   QB_SHIM_MODE=fsync     fsync() and fdatasync() fail with EIO
//   QB_SHIM_MODE=dirsync   fsync() of a folder (only) fails with EIO (0.93.0: the drive reports an error for a folder), but only
//                          for a folder that holds no temporary file (.qbstage) and no journal.json: the sync after the files
//                          are put in place, not the ones before
//   QB_SHIM_MODE=dirsync-early   the other folders: those with a temporary file or journal.json (before anything is replaced)
//   QB_SHIM_MODE=dirsync-notsup   fsync() of a folder (only) fails with ENOTSUP (a file system that cannot sync folders)
//   QB_SHIM_MODE=dirsync-err   fsync() of a folder fails with the error number in QB_SHIM_ERRNO (EBADF, EACCES, EPERM ...)
//   QB_SHIM_ARM=<file>     the dirsync modes act only once this file exists (the program switches the fault on after opening)
//   QB_SHIM_MODE=close     close() fails with EIO (the descriptor is closed all the same, as the kernel does)
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

namespace {
bool below(int fd)
{
    const char *dir = getenv("QB_SHIM_DIR");
    if (!dir || !*dir || fd < 0)
        return false;
    char link[64], path[PATH_MAX], real[PATH_MAX];
    snprintf(link, sizeof link, "/proc/self/fd/%d", fd);
    const ssize_t n = readlink(link, path, sizeof path - 1);
    if (n <= 0)
        return false;
    path[n] = 0;
    // (Android 0.106.0, item 340) the descriptor's path is the real one, and the folder is compared as the system names it: on Android
    // /data/user/0 is a link to /data/data, so a folder under the app's cache never matched and no fault ever came (the tablet's run of
    // 2026-12-15: audit1, v0810, v0903, v0930)
    const char *want = realpath(dir, real) ? real : dir;
    return strncmp(path, want, strlen(want)) == 0;
}
bool mode(const char *m)
{
    const char *v = getenv("QB_SHIM_MODE");
    return v && strcmp(v, m) == 0;
}
bool armed()
{
    const char *f = getenv("QB_SHIM_ARM");
    return !f || !*f || access(f, F_OK) == 0;
}
// does the folder hold a temporary file of a save (.qbstage) or the journal?
bool holdsSaveFiles(int fd)
{
    char link[64], path[PATH_MAX];
    snprintf(link, sizeof link, "/proc/self/fd/%d", fd);
    const ssize_t n = readlink(link, path, sizeof path - 1);
    if (n <= 0)
        return false;
    path[n] = 0;
    DIR *d = opendir(path);
    if (!d)
        return false;
    bool found = false;
    while (struct dirent *e = readdir(d)) {
        const size_t len = strlen(e->d_name);
        if ((len > 8 && strcmp(e->d_name + len - 8, ".qbstage") == 0) || strcmp(e->d_name, "journal.json") == 0)
            found = true;
    }
    closedir(d);
    return found;
}
bool isFolder(int fd)
{
    struct stat st;
    return fstat(fd, &st) == 0 && S_ISDIR(st.st_mode);
}
} // namespace

#ifdef __ANDROID__
// (Android 0.106.0, item 340) the wrappers named qbshim_<function> in the tablet's suites app, the C library's own functions found
// in the C library itself, and put into the libraries' call tables by tests/android/faultshim_android.cpp
#define QBS(name) qbshim_##name
static void *libcSym(const char *name)
{
    static void *libc = dlopen("libc.so", RTLD_NOW | RTLD_NOLOAD);
    return libc ? dlsym(libc, name) : nullptr;
}
#define REAL(name) libcSym(name)
#else
#define QBS(name) name
#define REAL(name) dlsym(RTLD_NEXT, name)
#endif

extern "C" {
ssize_t QBS(write)(int fd, const void *buf, size_t count)
{
    using Fn = ssize_t (*)(int, const void *, size_t);
    static Fn real = reinterpret_cast<Fn>(REAL("write"));
    if (mode("write") && below(fd)) {
        errno = ENOSPC;
        return -1;
    }
    return real(fd, buf, count);
}
int QBS(fsync)(int fd)
{
    using Fn = int (*)(int);
    static Fn real = reinterpret_cast<Fn>(REAL("fsync"));
    if (mode("fsync") && below(fd)) {
        errno = EIO;
        return -1;
    }
    if ((mode("dirsync") || mode("dirsync-early") || mode("dirsync-notsup") || mode("dirsync-err")) && armed() && below(fd) && isFolder(fd)) {
        const bool hold = (mode("dirsync-notsup") || mode("dirsync-err")) ? true : holdsSaveFiles(fd);
        if (mode("dirsync-err")) {
            errno = getenv("QB_SHIM_ERRNO") ? atoi(getenv("QB_SHIM_ERRNO")) : EIO;
            return -1;
        }
        if (mode("dirsync-notsup") || (mode("dirsync") && !hold) || (mode("dirsync-early") && hold)) {
            errno = mode("dirsync-notsup") ? ENOTSUP : EIO;
            return -1;
        }
    }
    return real(fd);
}
int QBS(close)(int fd)
{
    using Fn = int (*)(int);
    static Fn real = reinterpret_cast<Fn>(REAL("close"));
    const bool fail = mode("close") && below(fd);
    const int rc = real(fd);
    if (fail) {
        errno = EIO;
        return -1;
    }
    return rc;
}
int QBS(fdatasync)(int fd)
{
    using Fn = int (*)(int);
    static Fn real = reinterpret_cast<Fn>(REAL("fdatasync"));
    if (mode("fsync") && below(fd)) {
        errno = EIO;
        return -1;
    }
    return real(fd);
}
}
