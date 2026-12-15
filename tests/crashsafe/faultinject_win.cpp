/* Fault injection for the system test on Windows (Windows 0.106.0, item 303): the counterpart of faultinject.cpp, which Linux loads
 * with LD_PRELOAD. A test build of the program and the system test's program load this library when QB_TEST_PRELOAD names it
 * (core/TestPreload.h) and call qb_preload_init(), which points the imports of Windows' file functions in every loaded module (the
 * program, Qt, the C runtime; not Windows' own libraries) at the functions here; a module loaded later is treated the same.
 * Everything passes through to Windows until a rule says otherwise.
 *
 * The rules are Linux's, unchanged: the file QB_FAULT_CTL (looked at again at most every 50 ms, or at once through
 * qbfault_reload()), one rule a line:   <op> <pattern> <errno> [<after> [<times>]]
 *   op       open | write | fsync | close | rename | link | mkdir | unlink | truncate | kill
 *   pattern  a part of the path ("*" = every path), written with "/" (paths are compared with "/", without "\\?\")
 *   errno    a Linux name or number; Windows gets the error of its own that means the same (ENOSPC: ERROR_DISK_FULL, EIO:
 *            ERROR_IO_DEVICE, EACCES and EPERM: ERROR_ACCESS_DENIED, EROFS: ERROR_WRITE_PROTECT, EDQUOT: ERROR_DISK_QUOTA_EXCEEDED,
 *            EFBIG: ERROR_FILE_TOO_LARGE, ENOENT: ERROR_FILE_NOT_FOUND, EBUSY: ERROR_SHARING_VIOLATION, EINTR:
 *            ERROR_OPERATION_ABORTED, EINVAL: ERROR_INVALID_PARAMETER, ENOTSUP and EOPNOTSUPP: ERROR_NOT_SUPPORTED, ENOSYS:
 *            ERROR_CALL_NOT_IMPLEMENTED)
 *   after    write and kill: bytes that still go through (summed over the matching files) before the fault; the write that
 *            crosses the limit is cut there (a partial write)
 *   times    how often the rule fires (0 or missing: always)
 * open: CreateFile for writing (write access or a disposition that creates or truncates); write: WriteFile; fsync:
 * FlushFileBuffers; close: CloseHandle of a file opened for writing (the handle is closed all the same); rename: MoveFile(Ex,
 * WithProgress), ReplaceFile, SetFileInformationByHandle's rename (the new name, else the old, matches); link: CreateHardLink;
 * mkdir: CreateDirectory(Ex); unlink: DeleteFile and SetFileInformationByHandle's delete; truncate: SetEndOfFile and
 * SetFileInformationByHandle's end of file; kill: the process ends at once (TerminateProcess with STATUS_CONTROL_C_EXIT, an
 * end that Qt reports as a crash, as the kill signal on Linux) once the limit is crossed.
 * Each fired fault is a line in QB_FAULT_LOG, as Linux writes it: "<op> <pattern> <errno> <path>".
 * Written for this test only; no code of other projects. */
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef PSAPI_VERSION
#define PSAPI_VERSION 2
#endif
#include <windows.h>
#include <psapi.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>

namespace {

enum { OP_OPEN, OP_WRITE, OP_FSYNC, OP_CLOSE, OP_RENAME, OP_LINK, OP_MKDIR, OP_UNLINK, OP_TRUNCATE, OP_KILL, OP_COUNT };
const char *const opNames[OP_COUNT] = {"open", "write", "fsync", "close", "rename", "link", "mkdir", "unlink", "truncate", "kill"};

struct Rule {
    int op = 0;
    std::string pattern;
    int err = 0;      // Linux's number, as written in the log
    long long after = 0;
    long long passed = 0;
    int times = 0;
    int fired = 0;
};

constexpr int kMaxRules = 32;
Rule rules[kMaxRules];
int nrules = 0;
std::recursive_mutex lock;
std::unordered_map<HANDLE, std::string> handlePath;   // files opened for writing
ULONGLONG lastCheck = 0;
FILETIME ctlTime = {};
long long ctlSize = -1;
thread_local int inside = 0;                         // no faults for the library's own calls
bool installed = false;

// ---------------------------------------------------------------- the real functions
using CreateFileW_t = HANDLE(WINAPI *)(LPCWSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
using CreateFileA_t = HANDLE(WINAPI *)(LPCSTR, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE);
using CreateFile2_t = HANDLE(WINAPI *)(LPCWSTR, DWORD, DWORD, DWORD, LPCREATEFILE2_EXTENDED_PARAMETERS);
using WriteFile_t = BOOL(WINAPI *)(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED);
using FlushFileBuffers_t = BOOL(WINAPI *)(HANDLE);
using CloseHandle_t = BOOL(WINAPI *)(HANDLE);
using DuplicateHandle_t = BOOL(WINAPI *)(HANDLE, HANDLE, HANDLE, LPHANDLE, DWORD, BOOL, DWORD);
using MoveFileExW_t = BOOL(WINAPI *)(LPCWSTR, LPCWSTR, DWORD);
using MoveFileW_t = BOOL(WINAPI *)(LPCWSTR, LPCWSTR);
using MoveFileWithProgressW_t = BOOL(WINAPI *)(LPCWSTR, LPCWSTR, LPPROGRESS_ROUTINE, LPVOID, DWORD);
using ReplaceFileW_t = BOOL(WINAPI *)(LPCWSTR, LPCWSTR, LPCWSTR, DWORD, LPVOID, LPVOID);
using CreateHardLinkW_t = BOOL(WINAPI *)(LPCWSTR, LPCWSTR, LPSECURITY_ATTRIBUTES);
using CreateDirectoryW_t = BOOL(WINAPI *)(LPCWSTR, LPSECURITY_ATTRIBUTES);
using CreateDirectoryExW_t = BOOL(WINAPI *)(LPCWSTR, LPCWSTR, LPSECURITY_ATTRIBUTES);
using DeleteFileW_t = BOOL(WINAPI *)(LPCWSTR);
using SetEndOfFile_t = BOOL(WINAPI *)(HANDLE);
using SetFileInformationByHandle_t = BOOL(WINAPI *)(HANDLE, FILE_INFO_BY_HANDLE_CLASS, LPVOID, DWORD);
using LoadLibraryW_t = HMODULE(WINAPI *)(LPCWSTR);
using LoadLibraryA_t = HMODULE(WINAPI *)(LPCSTR);
using LoadLibraryExW_t = HMODULE(WINAPI *)(LPCWSTR, HANDLE, DWORD);
using LoadLibraryExA_t = HMODULE(WINAPI *)(LPCSTR, HANDLE, DWORD);

CreateFileW_t realCreateFileW;
CreateFileA_t realCreateFileA;
CreateFile2_t realCreateFile2;
WriteFile_t realWriteFile;
FlushFileBuffers_t realFlushFileBuffers;
CloseHandle_t realCloseHandle;
DuplicateHandle_t realDuplicateHandle;
MoveFileExW_t realMoveFileExW;
MoveFileW_t realMoveFileW;
MoveFileWithProgressW_t realMoveFileWithProgressW;
ReplaceFileW_t realReplaceFileW;
CreateHardLinkW_t realCreateHardLinkW;
CreateDirectoryW_t realCreateDirectoryW;
CreateDirectoryExW_t realCreateDirectoryExW;
DeleteFileW_t realDeleteFileW;
SetEndOfFile_t realSetEndOfFile;
SetFileInformationByHandle_t realSetFileInformationByHandle;
LoadLibraryW_t realLoadLibraryW;
LoadLibraryA_t realLoadLibraryA;
LoadLibraryExW_t realLoadLibraryExW;
LoadLibraryExA_t realLoadLibraryExA;

template <typename T>
void resolveOne(HMODULE k32, const char *name, T *out)
{
    *out = reinterpret_cast<T>(reinterpret_cast<void *>(GetProcAddress(k32, name)));
}

void resolve()
{
    if (realWriteFile)
        return;
    HMODULE k = GetModuleHandleW(L"kernel32.dll");
    resolveOne(k, "CreateFileW", &realCreateFileW);
    resolveOne(k, "CreateFileA", &realCreateFileA);
    resolveOne(k, "CreateFile2", &realCreateFile2);
    resolveOne(k, "FlushFileBuffers", &realFlushFileBuffers);
    resolveOne(k, "CloseHandle", &realCloseHandle);
    resolveOne(k, "DuplicateHandle", &realDuplicateHandle);
    resolveOne(k, "MoveFileExW", &realMoveFileExW);
    resolveOne(k, "MoveFileW", &realMoveFileW);
    resolveOne(k, "MoveFileWithProgressW", &realMoveFileWithProgressW);
    resolveOne(k, "ReplaceFileW", &realReplaceFileW);
    resolveOne(k, "CreateHardLinkW", &realCreateHardLinkW);
    resolveOne(k, "CreateDirectoryW", &realCreateDirectoryW);
    resolveOne(k, "CreateDirectoryExW", &realCreateDirectoryExW);
    resolveOne(k, "DeleteFileW", &realDeleteFileW);
    resolveOne(k, "SetEndOfFile", &realSetEndOfFile);
    resolveOne(k, "SetFileInformationByHandle", &realSetFileInformationByHandle);
    resolveOne(k, "LoadLibraryW", &realLoadLibraryW);
    resolveOne(k, "LoadLibraryA", &realLoadLibraryA);
    resolveOne(k, "LoadLibraryExW", &realLoadLibraryExW);
    resolveOne(k, "LoadLibraryExA", &realLoadLibraryExA);
    resolveOne(k, "WriteFile", &realWriteFile);
}

// ---------------------------------------------------------------- paths, errors, rules
std::string utf8(const wchar_t *w)
{
    if (!w)
        return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
    std::string s(n > 0 ? n - 1 : 0, '\0');
    if (n > 1)
        WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr);
    return s;
}

// "/" for "\", without the long-path prefix: the form the rules are written in
std::string normal(std::string p)
{
    for (char &c : p)
        if (c == '\\')
            c = '/';
    if (p.rfind("//?/UNC/", 0) == 0)
        p = "//" + p.substr(8);
    else if (p.rfind("//?/", 0) == 0)
        p = p.substr(4);
    return p;
}

std::string pathOf(const wchar_t *w) { return normal(utf8(w)); }

std::string pathOfA(const char *a)
{
    if (!a)
        return std::string();
    const int n = MultiByteToWideChar(CP_ACP, 0, a, -1, nullptr, 0);
    std::wstring w(n > 0 ? n - 1 : 0, L'\0');
    if (n > 1)
        MultiByteToWideChar(CP_ACP, 0, a, -1, &w[0], n);
    return pathOf(w.c_str());
}

int errnoOf(const char *s)
{
    static const struct { const char *n; int v; } names[] = {
        {"ENOSPC", 28}, {"EIO", 5}, {"EACCES", 13}, {"EROFS", 30}, {"EDQUOT", 122}, {"EPERM", 1}, {"EFBIG", 27},
        {"ENOENT", 2}, {"EBUSY", 16}, {"EINTR", 4}, {"EINVAL", 22}, {"ENOTSUP", 95}, {"EOPNOTSUPP", 95}, {"ENOSYS", 38}};
    for (const auto &n : names)
        if (std::strcmp(s, n.n) == 0)
            return n.v;
    return std::atoi(s);
}

DWORD win32Of(int e)
{
    switch (e) {
    case 28: return ERROR_DISK_FULL;
    case 5: return ERROR_IO_DEVICE;
    case 13: case 1: return ERROR_ACCESS_DENIED;
    case 30: return ERROR_WRITE_PROTECT;
    case 122: return ERROR_DISK_QUOTA_EXCEEDED;
    case 27: return ERROR_FILE_TOO_LARGE;
    case 2: return ERROR_FILE_NOT_FOUND;
    case 16: return ERROR_SHARING_VIOLATION;
    case 4: return ERROR_OPERATION_ABORTED;
    case 22: return ERROR_INVALID_PARAMETER;
    case 95: return ERROR_NOT_SUPPORTED;
    case 38: return ERROR_CALL_NOT_IMPLEMENTED;
    default: return ERROR_GEN_FAILURE;
    }
}

std::wstring envW(const wchar_t *name)
{
    wchar_t buf[2048];
    const DWORD n = GetEnvironmentVariableW(name, buf, 2048);
    return n > 0 && n < 2048 ? std::wstring(buf, n) : std::wstring();
}

void loadRulesLocked()
{
    nrules = 0;
    const std::wstring ctl = envW(L"QB_FAULT_CTL");
    if (ctl.empty() || !realCreateFileW)
        return;
    ++inside;
    HANDLE h = realCreateFileW(ctl.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                               OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    char buf[8192];
    DWORD got = 0;
    if (h != INVALID_HANDLE_VALUE) {
        ReadFile(h, buf, sizeof buf - 1, &got, nullptr);
        realCloseHandle(h);
    }
    --inside;
    if (got == 0)
        return;
    buf[got] = 0;
    char *save = nullptr;
    for (char *line = strtok_s(buf, "\r\n", &save); line && nrules < kMaxRules; line = strtok_s(nullptr, "\r\n", &save)) {
        char op[32] = {0}, pat[256] = {0}, err[32] = {0};
        long long after = 0;
        int times = 0;
        if (line[0] == '#' || sscanf_s(line, "%31s %255s %31s %lld %d", op, (unsigned)sizeof op, pat, (unsigned)sizeof pat, err,
                                       (unsigned)sizeof err, &after, &times) < 3)
            continue;
        for (int k = 0; k < OP_COUNT; ++k)
            if (std::strcmp(op, opNames[k]) == 0) {
                Rule &r = rules[nrules++];
                r = Rule();
                r.op = k;
                r.pattern = pat;
                r.err = errnoOf(err);
                r.after = after;
                r.times = times;
            }
    }
}

void checkCtlLocked(bool force)
{
    const ULONGLONG now = GetTickCount64();
    if (!force && now - lastCheck < 50)
        return;
    lastCheck = now;
    const std::wstring ctl = envW(L"QB_FAULT_CTL");
    WIN32_FILE_ATTRIBUTE_DATA a;
    if (ctl.empty() || !GetFileAttributesExW(ctl.c_str(), GetFileExInfoStandard, &a)) {
        nrules = 0;
        ctlSize = -1;
        return;
    }
    const long long size = (static_cast<long long>(a.nFileSizeHigh) << 32) | a.nFileSizeLow;
    if (!force && CompareFileTime(&a.ftLastWriteTime, &ctlTime) == 0 && size == ctlSize)
        return;
    ctlTime = a.ftLastWriteTime;
    ctlSize = size;
    loadRulesLocked();
}

void logFault(const Rule &r, const std::string &path)
{
    const std::wstring logf = envW(L"QB_FAULT_LOG");
    if (logf.empty() || !realCreateFileW)
        return;
    ++inside;
    HANDLE h = realCreateFileW(logf.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                               OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        char line[700];
        const int n = std::snprintf(line, sizeof line, "%s %s %d %s\n", opNames[r.op], r.pattern.c_str(), r.err,
                                    path.empty() ? "?" : path.c_str());
        DWORD w = 0;
        if (n > 0)
            realWriteFile(h, line, static_cast<DWORD>(n < static_cast<int>(sizeof line) ? n : static_cast<int>(sizeof line) - 1), &w, nullptr);
        realCloseHandle(h);
    }
    --inside;
}

bool matches(const Rule &r, const std::string &path)
{
    return r.pattern == "*" || (!path.empty() && path.find(r.pattern) != std::string::npos);
}

// the first rule of op that matches path and may still fire; -1 if none
int findRule(int op, const std::string &path)
{
    if (inside)
        return -1;
    std::lock_guard<std::recursive_mutex> g(lock);
    checkCtlLocked(false);
    for (int i = 0; i < nrules; ++i)
        if (rules[i].op == op && matches(rules[i], path) && (rules[i].times == 0 || rules[i].fired < rules[i].times))
            return i;
    return -1;
}

// the fault: counted, written to the log, Windows' error set; the caller returns its failure
void fire(int i, const std::string &path)
{
    Rule copy;
    {
        std::lock_guard<std::recursive_mutex> g(lock);
        rules[i].fired++;
        copy = rules[i];
    }
    logFault(copy, path);
    SetLastError(win32Of(copy.err));
}

[[noreturn]] void killNow()
{
    TerminateProcess(GetCurrentProcess(), 0xC000013A);   // STATUS_CONTROL_C_EXIT: Qt reports a crash, as for SIGKILL
    ExitProcess(0xC000013A);
}

std::string handleFile(HANDLE h)
{
    std::lock_guard<std::recursive_mutex> g(lock);
    auto it = handlePath.find(h);
    return it == handlePath.end() ? std::string() : it->second;
}

bool forWriting(DWORD access, DWORD disposition)
{
    return (access & (GENERIC_WRITE | GENERIC_ALL | FILE_WRITE_DATA | FILE_APPEND_DATA)) != 0
        || disposition == CREATE_ALWAYS || disposition == CREATE_NEW || disposition == OPEN_ALWAYS || disposition == TRUNCATE_EXISTING;
}

void remember(HANDLE h, const std::string &path)
{
    if (h == INVALID_HANDLE_VALUE || h == nullptr || inside)
        return;
    std::lock_guard<std::recursive_mutex> g(lock);
    handlePath[h] = path;
}

// ---------------------------------------------------------------- the stand-ins
HANDLE openCommon(const std::string &path, DWORD access, DWORD disposition)
{
    if (forWriting(access, disposition)) {
        const int r = findRule(OP_OPEN, path);
        if (r >= 0) {
            fire(r, path);
            return INVALID_HANDLE_VALUE;
        }
    }
    return nullptr;   // go on
}

HANDLE WINAPI myCreateFileW(LPCWSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags, HANDLE tmpl)
{
    const std::string path = pathOf(name);
    if (openCommon(path, access, disp) == INVALID_HANDLE_VALUE)
        return INVALID_HANDLE_VALUE;
    HANDLE h = realCreateFileW(name, access, share, sa, disp, flags, tmpl);
    if (forWriting(access, disp))
        remember(h, path);
    return h;
}

HANDLE WINAPI myCreateFileA(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES sa, DWORD disp, DWORD flags, HANDLE tmpl)
{
    const std::string path = pathOfA(name);
    if (openCommon(path, access, disp) == INVALID_HANDLE_VALUE)
        return INVALID_HANDLE_VALUE;
    HANDLE h = realCreateFileA(name, access, share, sa, disp, flags, tmpl);
    if (forWriting(access, disp))
        remember(h, path);
    return h;
}

HANDLE WINAPI myCreateFile2(LPCWSTR name, DWORD access, DWORD share, DWORD disp, LPCREATEFILE2_EXTENDED_PARAMETERS ext)
{
    const std::string path = pathOf(name);
    if (openCommon(path, access, disp) == INVALID_HANDLE_VALUE)
        return INVALID_HANDLE_VALUE;
    HANDLE h = realCreateFile2(name, access, share, disp, ext);
    if (forWriting(access, disp))
        remember(h, path);
    return h;
}

// write and kill rules: bytes up to "after" go through; the write that crosses it is cut (as on Linux)
BOOL WINAPI myWriteFile(HANDLE h, LPCVOID buf, DWORD n, LPDWORD written, LPOVERLAPPED ov)
{
    const std::string path = inside ? std::string() : handleFile(h);
    if (!path.empty()) {
        for (int op = OP_WRITE; op <= OP_KILL; op += (OP_KILL - OP_WRITE)) {
            const int i = findRule(op, path);
            if (i < 0)
                continue;
            long long room;
            {
                std::lock_guard<std::recursive_mutex> g(lock);
                room = rules[i].after - rules[i].passed;
                if (room > 0 && static_cast<long long>(n) <= room) {
                    rules[i].passed += n;
                    continue;   // still under the limit of this rule
                }
            }
            if (room > 0) {
                DWORD w = 0;
                const BOOL ok = realWriteFile(h, buf, static_cast<DWORD>(room), &w, ov);
                {
                    std::lock_guard<std::recursive_mutex> g(lock);
                    rules[i].passed += ok ? w : 0;
                }
                if (op == OP_KILL) {
                    fire(i, path);
                    killNow();
                }
                fire(i, path);
                if (written)
                    *written = ok ? w : 0;
                return ok;   // a partial write: the caller sees fewer bytes
            }
            if (op == OP_KILL) {
                fire(i, path);
                killNow();
            }
            fire(i, path);
            if (written)
                *written = 0;
            return FALSE;
        }
    }
    return realWriteFile(h, buf, n, written, ov);
}

BOOL WINAPI myFlushFileBuffers(HANDLE h)
{
    const std::string path = handleFile(h);
    const int i = path.empty() ? -1 : findRule(OP_FSYNC, path);
    if (i >= 0) {
        fire(i, path);
        return FALSE;
    }
    return realFlushFileBuffers(h);
}

BOOL WINAPI myCloseHandle(HANDLE h)
{
    std::string path;
    {
        std::lock_guard<std::recursive_mutex> g(lock);
        auto it = handlePath.find(h);
        if (it != handlePath.end()) {
            path = it->second;
            handlePath.erase(it);
        }
    }
    const int i = path.empty() ? -1 : findRule(OP_CLOSE, path);
    const BOOL ok = realCloseHandle(h);   // the handle is closed in any case
    if (i >= 0) {
        fire(i, path);
        return FALSE;
    }
    return ok;
}

// a copy of a handle writes to the same file: it carries the path (as dup on Linux)
BOOL WINAPI myDuplicateHandle(HANDLE sp, HANDLE src, HANDLE tp, LPHANDLE out, DWORD access, BOOL inherit, DWORD opts)
{
    const BOOL ok = realDuplicateHandle(sp, src, tp, out, access, inherit, opts);
    if (ok && out && sp == GetCurrentProcess() && tp == GetCurrentProcess()) {
        const std::string path = handleFile(src);
        if (!path.empty())
            remember(*out, path);
    }
    return ok;
}

int renameRule(const std::string &from, const std::string &to)
{
    const int i = findRule(OP_RENAME, to);
    return i >= 0 ? i : findRule(OP_RENAME, from);
}

BOOL WINAPI myMoveFileExW(LPCWSTR from, LPCWSTR to, DWORD flags)
{
    const std::string f = pathOf(from), t = pathOf(to);
    const int i = (flags & MOVEFILE_DELAY_UNTIL_REBOOT) ? -1 : renameRule(f, t);
    if (i >= 0) {
        fire(i, t);
        return FALSE;
    }
    return realMoveFileExW(from, to, flags);
}

BOOL WINAPI myMoveFileW(LPCWSTR from, LPCWSTR to)
{
    const std::string f = pathOf(from), t = pathOf(to);
    const int i = renameRule(f, t);
    if (i >= 0) {
        fire(i, t);
        return FALSE;
    }
    return realMoveFileW(from, to);
}

BOOL WINAPI myMoveFileWithProgressW(LPCWSTR from, LPCWSTR to, LPPROGRESS_ROUTINE pr, LPVOID data, DWORD flags)
{
    const std::string f = pathOf(from), t = pathOf(to);
    const int i = renameRule(f, t);
    if (i >= 0) {
        fire(i, t);
        return FALSE;
    }
    return realMoveFileWithProgressW(from, to, pr, data, flags);
}

BOOL WINAPI myReplaceFileW(LPCWSTR replaced, LPCWSTR replacement, LPCWSTR backup, DWORD flags, LPVOID ex, LPVOID res)
{
    const std::string t = pathOf(replaced), f = pathOf(replacement);
    const int i = renameRule(f, t);
    if (i >= 0) {
        fire(i, t);
        return FALSE;
    }
    return realReplaceFileW(replaced, replacement, backup, flags, ex, res);
}

BOOL WINAPI myCreateHardLinkW(LPCWSTR name, LPCWSTR existing, LPSECURITY_ATTRIBUTES sa)
{
    const std::string t = pathOf(name);
    const int i = findRule(OP_LINK, t);
    if (i >= 0) {
        fire(i, t);
        return FALSE;
    }
    return realCreateHardLinkW(name, existing, sa);
}

BOOL WINAPI myCreateDirectoryW(LPCWSTR name, LPSECURITY_ATTRIBUTES sa)
{
    const std::string p = pathOf(name);
    const int i = findRule(OP_MKDIR, p);
    if (i >= 0) {
        fire(i, p);
        return FALSE;
    }
    return realCreateDirectoryW(name, sa);
}

BOOL WINAPI myCreateDirectoryExW(LPCWSTR tmpl, LPCWSTR name, LPSECURITY_ATTRIBUTES sa)
{
    const std::string p = pathOf(name);
    const int i = findRule(OP_MKDIR, p);
    if (i >= 0) {
        fire(i, p);
        return FALSE;
    }
    return realCreateDirectoryExW(tmpl, name, sa);
}

BOOL WINAPI myDeleteFileW(LPCWSTR name)
{
    const std::string p = pathOf(name);
    const int i = findRule(OP_UNLINK, p);
    if (i >= 0) {
        fire(i, p);
        return FALSE;
    }
    return realDeleteFileW(name);
}

BOOL WINAPI mySetEndOfFile(HANDLE h)
{
    const std::string path = handleFile(h);
    const int i = path.empty() ? -1 : findRule(OP_TRUNCATE, path);
    if (i >= 0) {
        fire(i, path);
        return FALSE;
    }
    return realSetEndOfFile(h);
}

std::string fullPathOfHandle(HANDLE h)
{
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = GetFinalPathNameByHandleW(h, buf, MAX_PATH * 4, FILE_NAME_NORMALIZED);
    return n > 0 && n < MAX_PATH * 4 ? pathOf(buf) : std::string();
}

BOOL WINAPI mySetFileInformationByHandle(HANDLE h, FILE_INFO_BY_HANDLE_CLASS cls, LPVOID info, DWORD size)
{
    int op = -1;
    std::string path;
    if ((cls == FileRenameInfo || cls == FILE_INFO_BY_HANDLE_CLASS(22) /* FileRenameInfoEx */) && info && size >= sizeof(FILE_RENAME_INFO)) {
        const auto *ri = static_cast<const FILE_RENAME_INFO *>(info);
        const std::wstring to(ri->FileName, ri->FileNameLength / sizeof(wchar_t));
        const std::string t = pathOf(to.c_str());
        const int i = findRule(OP_RENAME, t);
        if (i >= 0) {
            fire(i, t);
            return FALSE;
        }
        op = OP_RENAME;
        path = fullPathOfHandle(h);
    } else if (cls == FileDispositionInfo || cls == FILE_INFO_BY_HANDLE_CLASS(21) /* FileDispositionInfoEx */) {
        op = OP_UNLINK;
        path = fullPathOfHandle(h);
    } else if (cls == FileEndOfFileInfo || cls == FileAllocationInfo) {
        op = OP_TRUNCATE;
        path = handleFile(h);
        if (path.empty())
            path = fullPathOfHandle(h);
    }
    if (op >= 0 && !path.empty()) {
        const int i = findRule(op, path);
        if (i >= 0) {
            fire(i, path);
            return FALSE;
        }
    }
    return realSetFileInformationByHandle(h, cls, info, size);
}

void patchAll();

HMODULE WINAPI myLoadLibraryW(LPCWSTR n)
{
    HMODULE h = realLoadLibraryW(n);
    if (h)
        patchAll();
    return h;
}
HMODULE WINAPI myLoadLibraryA(LPCSTR n)
{
    HMODULE h = realLoadLibraryA(n);
    if (h)
        patchAll();
    return h;
}
HMODULE WINAPI myLoadLibraryExW(LPCWSTR n, HANDLE f, DWORD fl)
{
    HMODULE h = realLoadLibraryExW(n, f, fl);
    if (h && !(fl & (LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE)))
        patchAll();
    return h;
}
HMODULE WINAPI myLoadLibraryExA(LPCSTR n, HANDLE f, DWORD fl)
{
    HMODULE h = realLoadLibraryExA(n, f, fl);
    if (h && !(fl & (LOAD_LIBRARY_AS_DATAFILE | LOAD_LIBRARY_AS_DATAFILE_EXCLUSIVE | LOAD_LIBRARY_AS_IMAGE_RESOURCE)))
        patchAll();
    return h;
}

// ---------------------------------------------------------------- the imports
struct Hook {
    const char *name;
    void *mine;
};

const Hook hooks[] = {
    {"CreateFileW", reinterpret_cast<void *>(&myCreateFileW)},
    {"CreateFileA", reinterpret_cast<void *>(&myCreateFileA)},
    {"CreateFile2", reinterpret_cast<void *>(&myCreateFile2)},
    {"WriteFile", reinterpret_cast<void *>(&myWriteFile)},
    {"FlushFileBuffers", reinterpret_cast<void *>(&myFlushFileBuffers)},
    {"CloseHandle", reinterpret_cast<void *>(&myCloseHandle)},
    {"DuplicateHandle", reinterpret_cast<void *>(&myDuplicateHandle)},
    {"MoveFileExW", reinterpret_cast<void *>(&myMoveFileExW)},
    {"MoveFileW", reinterpret_cast<void *>(&myMoveFileW)},
    {"MoveFileWithProgressW", reinterpret_cast<void *>(&myMoveFileWithProgressW)},
    {"ReplaceFileW", reinterpret_cast<void *>(&myReplaceFileW)},
    {"CreateHardLinkW", reinterpret_cast<void *>(&myCreateHardLinkW)},
    {"CreateDirectoryW", reinterpret_cast<void *>(&myCreateDirectoryW)},
    {"CreateDirectoryExW", reinterpret_cast<void *>(&myCreateDirectoryExW)},
    {"DeleteFileW", reinterpret_cast<void *>(&myDeleteFileW)},
    {"SetEndOfFile", reinterpret_cast<void *>(&mySetEndOfFile)},
    {"SetFileInformationByHandle", reinterpret_cast<void *>(&mySetFileInformationByHandle)},
    {"LoadLibraryW", reinterpret_cast<void *>(&myLoadLibraryW)},
    {"LoadLibraryA", reinterpret_cast<void *>(&myLoadLibraryA)},
    {"LoadLibraryExW", reinterpret_cast<void *>(&myLoadLibraryExW)},
    {"LoadLibraryExA", reinterpret_cast<void *>(&myLoadLibraryExA)},
};

// Windows' own libraries call each other through their imports: they keep theirs (the stand-ins call the real functions). Their
// handles are taken once, at the start (qb_preload_init, before any other thread): asking a module's name while patching takes the
// loader's lock, and a thread in a library's DllMain that closes a handle (the hook) while another patches would wait for each other
HMODULE skip[4] = {};
void findSkipped()
{
    skip[0] = GetModuleHandleW(L"kernel32.dll");
    skip[1] = GetModuleHandleW(L"kernelbase.dll");
    skip[2] = GetModuleHandleW(L"ntdll.dll");
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&findSkipped), &skip[3]);
}
bool systemModule(HMODULE m)
{
    for (HMODULE s : skip)
        if (s && s == m)
            return true;
    return false;
}
// the patching has a lock of its own: the rules' lock is taken by every hook (CloseHandle above all), also inside the loader's lock
std::mutex patchLock;

void patchModule(HMODULE mod)
{
    auto *base = reinterpret_cast<BYTE *>(mod);
    const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE)
        return;
    const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE)
        return;
    const IMAGE_DATA_DIRECTORY &dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!dir.VirtualAddress || !dir.Size)
        return;
    for (auto *imp = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR *>(base + dir.VirtualAddress); imp->Name; ++imp) {
        if (!imp->OriginalFirstThunk || !imp->FirstThunk)
            continue;
        auto *orig = reinterpret_cast<IMAGE_THUNK_DATA *>(base + imp->OriginalFirstThunk);
        auto *thunk = reinterpret_cast<IMAGE_THUNK_DATA *>(base + imp->FirstThunk);
        for (; orig->u1.AddressOfData; ++orig, ++thunk) {
            if (IMAGE_SNAP_BY_ORDINAL(orig->u1.Ordinal))
                continue;
            const auto *byName = reinterpret_cast<const IMAGE_IMPORT_BY_NAME *>(base + orig->u1.AddressOfData);
            for (const Hook &hk : hooks) {
                if (std::strcmp(reinterpret_cast<const char *>(byName->Name), hk.name) != 0)
                    continue;
                if (reinterpret_cast<void *>(thunk->u1.Function) == hk.mine)
                    break;
                DWORD old = 0;
                if (VirtualProtect(&thunk->u1.Function, sizeof(void *), PAGE_READWRITE, &old)) {
                    thunk->u1.Function = reinterpret_cast<ULONG_PTR>(hk.mine);
                    VirtualProtect(&thunk->u1.Function, sizeof(void *), old, &old);
                }
                break;
            }
        }
    }
}

void patchAll()
{
    std::lock_guard<std::mutex> g(patchLock);
    HMODULE mods[1024];
    DWORD need = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), mods, sizeof mods, &need))
        return;
    const DWORD n = need / sizeof(HMODULE) < 1024 ? need / sizeof(HMODULE) : 1024;
    for (DWORD i = 0; i < n; ++i)
        if (!systemModule(mods[i]))
            patchModule(mods[i]);
}

} // namespace

extern "C" {

// called by core/TestPreload.cpp right after the library is loaded
__declspec(dllexport) void qb_preload_init()
{
    if (installed)
        return;
    installed = true;
    findSkipped();
    resolve();
    {
        std::lock_guard<std::recursive_mutex> g(lock);
        checkCtlLocked(true);
    }
    patchAll();
}

// the test program: read the rules now (as on Linux)
__declspec(dllexport) void qbfault_reload()
{
    resolve();
    std::lock_guard<std::recursive_mutex> g(lock);
    checkCtlLocked(true);
}

} // extern "C"
