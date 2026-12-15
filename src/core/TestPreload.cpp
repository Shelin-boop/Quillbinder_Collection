#include "core/TestPreload.h"

#include <QtGlobal>

#if defined(Q_OS_WIN) && defined(QB_TEST_SWITCHES)
#include <windows.h>
#include <string>
#endif
#if defined(Q_OS_ANDROID) && defined(QB_TEST_SWITCHES)
#include <dlfcn.h>
#include <cstdlib>
#include <cstring>
#include <string>
#endif

#if defined(Q_OS_ANDROID) && defined(QB_TEST_SWITCHES)
// (the suites app's shim, linked into the same library as this file there; nothing in the program, where it stays null)
extern "C" int qb_preload_faultshim(void) __attribute__((weak));
#endif

namespace qb {
namespace testpreload {

void load()
{
#if defined(Q_OS_WIN) && defined(QB_TEST_SWITCHES)
    wchar_t buf[8192];
    const DWORD n = GetEnvironmentVariableW(L"QB_TEST_PRELOAD", buf, 8192);
    if (n == 0 || n >= 8192)
        return;
    const std::wstring all(buf, n);
    size_t start = 0;
    while (start <= all.size()) {
        size_t end = all.find(L';', start);
        if (end == std::wstring::npos)
            end = all.size();
        const std::wstring one = all.substr(start, end - start);
        if (!one.empty()) {
            // (the library's own folder first for what it needs, then the usual places: Qt on the test machine's PATH)
            if (HMODULE h = LoadLibraryExW(one.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH)) {
                // the hooks are put in place here, not in the library's DllMain (no work under the loader's lock)
                if (auto init = reinterpret_cast<void (*)()>(reinterpret_cast<void *>(GetProcAddress(h, "qb_preload_init"))))
                    init();
            }
        }
        start = end + 1;
    }
#endif
#if defined(Q_OS_ANDROID) && defined(QB_TEST_SWITCHES)
    // (Android 0.106.0, item 340) an app has no LD_PRELOAD and loads no library from outside it: the test apps carry the hooks
    // themselves; each name in QB_TEST_PRELOAD (";" between them) names the function qb_preload_<name> of the app's libraries that
    // puts them in place (the suites app's tests/android/faultshim_android.cpp: "faultshim")
    const char *all = std::getenv("QB_TEST_PRELOAD");
    if (!all)
        return;
    std::string names(all);
    size_t start = 0;
    while (start <= names.size()) {
        size_t end = names.find(';', start);
        if (end == std::string::npos)
            end = names.size();
        const std::string one = names.substr(start, end - start);
        if (one == "faultshim" && qb_preload_faultshim)
            qb_preload_faultshim();
        else if (!one.empty())
            if (auto init = reinterpret_cast<int (*)()>(dlsym(RTLD_DEFAULT, ("qb_preload_" + one).c_str())))
                init();
        start = end + 1;
    }
#endif
}

} // namespace testpreload
} // namespace qb
