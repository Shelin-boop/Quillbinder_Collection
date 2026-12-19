#include "core/TestPreload.h"

#include <QtGlobal>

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
