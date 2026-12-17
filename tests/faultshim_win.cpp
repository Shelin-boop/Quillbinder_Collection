// Windows 0.106.0 (item 301): the Windows form of tests/faultshim.cpp, for the child runs of qb_audit1_tests, qb_v0810_tests,
// qb_v0903_tests and qb_v0930_tests. Windows has no LD_PRELOAD: a test build loads this library first thing in main() when
// QB_TEST_PRELOAD names it (core/TestPreload.h, called by those suites' main() too), and qb_preload_init patches the import
// tables of every module but Windows' own (as tests/crashsafe/faultinject_win.cpp does for the system test). The same variables:
//   QB_SHIM_DIR=<folder>   the files whose path starts with it (compared without case and with "/", as Windows' paths are)
//   QB_SHIM_MODE=write     WriteFile fails with ERROR_DISK_FULL (ENOSPC)
//   QB_SHIM_MODE=fsync     FlushFileBuffers fails with ERROR_IO_DEVICE (EIO)
//   QB_SHIM_MODE=close     CloseHandle fails with ERROR_IO_DEVICE (the handle is closed all the same)
//   the dirsync modes: nothing (the program syncs no folder on Windows, core/SaveBatch.cpp); the suites say so
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef PSAPI_VERSION
#define PSAPI_VERSION 2
#endif
#include <windows.h>
#include <psapi.h>

#include <cstring>
#include <cwchar>
#include <mutex>
#include <string>

namespace {

using WriteFile_t = BOOL(WINAPI *)(HANDLE, LPCVOID, DWORD, LPDWORD, LPOVERLAPPED);
using FlushFileBuffers_t = BOOL(WINAPI *)(HANDLE);
using CloseHandle_t = BOOL(WINAPI *)(HANDLE);
using LoadLibraryW_t = HMODULE(WINAPI *)(LPCWSTR);
using LoadLibraryExW_t = HMODULE(WINAPI *)(LPCWSTR, HANDLE, DWORD);
using LoadLibraryA_t = HMODULE(WINAPI *)(LPCSTR);
using LoadLibraryExA_t = HMODULE(WINAPI *)(LPCSTR, HANDLE, DWORD);

WriteFile_t realWriteFile;
FlushFileBuffers_t realFlushFileBuffers;
CloseHandle_t realCloseHandle;
LoadLibraryW_t realLoadLibraryW;
LoadLibraryExW_t realLoadLibraryExW;
LoadLibraryA_t realLoadLibraryA;
LoadLibraryExA_t realLoadLibraryExA;

std::wstring g_dir;    // QB_SHIM_DIR, normalized
std::string g_mode;    // QB_SHIM_MODE
bool g_installed = false;

std::wstring envW(const wchar_t *name)
{
    wchar_t buf[4096];
    const DWORD n = GetEnvironmentVariableW(name, buf, 4096);
    return n > 0 && n < 4096 ? std::wstring(buf, n) : std::wstring();
}

// "\\?\C:\a\b" and "C:/A/B" alike: no prefix, "/", lower case
std::wstring normal(std::wstring p)
{
    if (p.rfind(L"\\\\?\\UNC\\", 0) == 0)
        p = L"//" + p.substr(8);
    else if (p.rfind(L"\\\\?\\", 0) == 0)
        p = p.substr(4);
    for (wchar_t &c : p) {
        if (c == L'\\')
            c = L'/';
        c = wchar_t(towlower(c));
    }
    while (p.size() > 3 && p.back() == L'/')
        p.pop_back();
    return p;
}

bool below(HANDLE h)
{
    if (g_dir.empty() || h == nullptr || h == INVALID_HANDLE_VALUE)
        return false;
    if (GetFileType(h) != FILE_TYPE_DISK)
        return false;
    wchar_t buf[MAX_PATH * 4];
    const DWORD n = GetFinalPathNameByHandleW(h, buf, MAX_PATH * 4, FILE_NAME_NORMALIZED);
    if (n == 0 || n >= MAX_PATH * 4)
        return false;
    const std::wstring p = normal(std::wstring(buf, n));
    return p.size() > g_dir.size() && p.compare(0, g_dir.size(), g_dir) == 0 && p[g_dir.size()] == L'/';
}

BOOL WINAPI myWriteFile(HANDLE h, LPCVOID buf, DWORD n, LPDWORD written, LPOVERLAPPED ov)
{
    if (g_mode == "write" && below(h)) {
        if (written)
            *written = 0;
        SetLastError(ERROR_DISK_FULL);
        return FALSE;
    }
    return realWriteFile(h, buf, n, written, ov);
}

BOOL WINAPI myFlushFileBuffers(HANDLE h)
{
    if (g_mode == "fsync" && below(h)) {
        SetLastError(ERROR_IO_DEVICE);
        return FALSE;
    }
    return realFlushFileBuffers(h);
}

BOOL WINAPI myCloseHandle(HANDLE h)
{
    const bool fail = g_mode == "close" && below(h);
    const BOOL rc = realCloseHandle(h);
    if (fail) {
        SetLastError(ERROR_IO_DEVICE);
        return FALSE;
    }
    return rc;
}

void patchAll();
HMODULE WINAPI myLoadLibraryW(LPCWSTR n)
{
    HMODULE h = realLoadLibraryW(n);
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
HMODULE WINAPI myLoadLibraryA(LPCSTR n)
{
    HMODULE h = realLoadLibraryA(n);
    if (h)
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

struct Hook {
    const char *name;
    void *mine;
};
const Hook hooks[] = {
    {"WriteFile", reinterpret_cast<void *>(&myWriteFile)},
    {"FlushFileBuffers", reinterpret_cast<void *>(&myFlushFileBuffers)},
    {"CloseHandle", reinterpret_cast<void *>(&myCloseHandle)},
    {"LoadLibraryW", reinterpret_cast<void *>(&myLoadLibraryW)},
    {"LoadLibraryExW", reinterpret_cast<void *>(&myLoadLibraryExW)},
    {"LoadLibraryA", reinterpret_cast<void *>(&myLoadLibraryA)},
    {"LoadLibraryExA", reinterpret_cast<void *>(&myLoadLibraryExA)},
};

// Windows' own core libraries keep their imports (the stand-ins call the real functions); handles taken once at the start
HMODULE skip[4] = {};
std::mutex patchLock;

bool skipped(HMODULE m)
{
    for (HMODULE s : skip)
        if (s && s == m)
            return true;
    return false;
}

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
        if (!skipped(mods[i]))
            patchModule(mods[i]);
}

template <typename T>
void resolveOne(HMODULE k, const char *name, T *out)
{
    *out = reinterpret_cast<T>(reinterpret_cast<void *>(GetProcAddress(k, name)));
}

} // namespace

extern "C" __declspec(dllexport) void qb_preload_init()
{
    if (g_installed)
        return;
    g_installed = true;
    HMODULE k = GetModuleHandleW(L"kernel32.dll");
    resolveOne(k, "WriteFile", &realWriteFile);
    resolveOne(k, "FlushFileBuffers", &realFlushFileBuffers);
    resolveOne(k, "CloseHandle", &realCloseHandle);
    resolveOne(k, "LoadLibraryW", &realLoadLibraryW);
    resolveOne(k, "LoadLibraryExW", &realLoadLibraryExW);
    resolveOne(k, "LoadLibraryA", &realLoadLibraryA);
    resolveOne(k, "LoadLibraryExA", &realLoadLibraryExA);
    skip[0] = k;
    skip[1] = GetModuleHandleW(L"kernelbase.dll");
    skip[2] = GetModuleHandleW(L"ntdll.dll");
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&qb_preload_init), &skip[3]);
    // the folder in the form Windows gives a handle's path (long names: GitHub's TEMP is written with 8.3 short names)
    const std::wstring given = envW(L"QB_SHIM_DIR");
    g_dir = normal(given);
    if (!given.empty()) {
        HANDLE d = CreateFileW(given.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                               FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        if (d != INVALID_HANDLE_VALUE) {
            wchar_t buf[MAX_PATH * 4];
            const DWORD n = GetFinalPathNameByHandleW(d, buf, MAX_PATH * 4, FILE_NAME_NORMALIZED);
            if (n > 0 && n < MAX_PATH * 4)
                g_dir = normal(std::wstring(buf, n));
            CloseHandle(d);
        } else {
            wchar_t buf[MAX_PATH * 4];
            const DWORD n = GetLongPathNameW(given.c_str(), buf, MAX_PATH * 4);
            if (n > 0 && n < MAX_PATH * 4)
                g_dir = normal(std::wstring(buf, n));
        }
    }
    for (wchar_t c : envW(L"QB_SHIM_MODE"))
        g_mode += char(c < 128 ? c : '?');
    patchAll();
}
