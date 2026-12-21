// SPDX-License-Identifier: GPL-3.0-or-later
// 0.109.0: the test switches of core/TestSwitches.h as a release build compiles them (without QB_TEST_SWITCHES), built into
// qb_audit1_tests. The test builds define QB_TEST_SWITCHES, so a use of a switch that compiled only with it went unseen until
// the release build: QB_TEST_ENV_INT(name, nullptr) (the import's slow-file switch, item 374) stopped the release build of
// 0.109.0 rc10. Without the fix this file does not compile; with it, every form of each switch gives "not set" whatever the
// environment holds.
#undef QB_TEST_SWITCHES
#include "core/TestSwitches.h"

#include <QStringList>

namespace qb::releaseswitches {

// true when every switch reads nothing; *why names the ones that did
bool readNothing(QString *why)
{
    QStringList read;
    bool ok = true;
    if (QB_TEST_ENV_INT("QB_TEST_RELEASE_CHECK", nullptr) != 0)
        read << QStringLiteral("QB_TEST_ENV_INT(name, nullptr)");
    if (QB_TEST_ENV_INT("QB_TEST_RELEASE_CHECK", &ok) != 0 || ok)
        read << QStringLiteral("QB_TEST_ENV_INT(name, &ok)");
    if (QB_TEST_ENV_SET("QB_TEST_RELEASE_CHECK"))
        read << QStringLiteral("QB_TEST_ENV_SET");
    if (!QB_TEST_ENV("QB_TEST_RELEASE_CHECK").isEmpty())
        read << QStringLiteral("QB_TEST_ENV");
    if (!QB_TEST_ENV_BYTES("QB_TEST_RELEASE_CHECK").isEmpty())
        read << QStringLiteral("QB_TEST_ENV_BYTES");
    if (why)
        *why = read.join(QStringLiteral(", "));
    return read.isEmpty();
}

} // namespace qb::releaseswitches
