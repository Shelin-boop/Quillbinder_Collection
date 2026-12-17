#include "core/FailureKind.h"


namespace qb {
namespace failure {

Kind &slot()
{
    static thread_local Kind k = Kind::None;
    return k;
}

unsigned long lastWindowsError()
{
    return 0;
}

} // namespace failure
} // namespace qb
