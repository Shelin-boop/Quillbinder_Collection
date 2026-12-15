#include "core/FailureKind.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace qb {
namespace failure {

Kind &slot()
{
    static thread_local Kind k = Kind::None;
    return k;
}

unsigned long lastWindowsError()
{
#ifdef _WIN32
    return ::GetLastError();
#else
    return 0;
#endif
}

} // namespace failure
} // namespace qb
