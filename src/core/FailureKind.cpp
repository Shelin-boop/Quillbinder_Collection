#include "core/FailureKind.h"

#include <windows.h>

namespace qb {
namespace failure {

Kind &slot()
{
    static thread_local Kind k = Kind::None;
    return k;
}

unsigned long lastWindowsError()
{
    return ::GetLastError();
}

} // namespace failure
} // namespace qb
