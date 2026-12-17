#include "core/crypto/ProjectSwitches.h"

namespace qb {
namespace crypto {

ProjectSwitches &projectSwitches()
{
    static ProjectSwitches s;
    return s;
}

} // namespace crypto
} // namespace qb
