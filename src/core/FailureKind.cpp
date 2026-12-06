#include "core/FailureKind.h"

namespace qb {
namespace failure {

Kind &slot()
{
    static thread_local Kind k = Kind::None;
    return k;
}

} // namespace failure
} // namespace qb
