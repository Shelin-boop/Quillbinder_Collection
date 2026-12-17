#include "core/TestPreload.h"

#include <QtGlobal>

#if defined(Q_OS_WIN) && defined(QB_TEST_SWITCHES)
#include <windows.h>
#include <string>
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
}

} // namespace testpreload
} // namespace qb
