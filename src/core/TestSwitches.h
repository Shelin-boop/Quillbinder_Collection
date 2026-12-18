#pragma once
// 0.81.0 (audit of 0.80.0, S-10): the environment variables that only the test suites use. In a build without
// QB_TEST_SWITCHES (every package: the AppImage, program updates, add-ons) they are not read at all, and their names
// are not in the program (qb_audit1_tests searches a release build for them, QB_RELEASE_BINARY). Before, 35 of the
// 42 QB_... variables were read by release builds too; QB_NO_DIALOGS, for one, kept warning windows from showing.
// The variables a release still reads are listed in the manual (appendix "Environment variables").
#include <QByteArray>
#include <QString>
#include <QtGlobal>

namespace qb::testswitches {
// 0.109.0: QB_TEST_ENV_INT of a release build; "ok" may be nullptr, as in Qt's own function (the macro before took *(ok) of a
// nullptr and did not compile: the release build of 0.109.0 rc10 failed at the import's slow-file switch, item 374)
inline int notRead(bool *ok)
{
    if (ok)
        *ok = false;
    return 0;
}
} // namespace qb::testswitches

#ifdef QB_TEST_SWITCHES
#define QB_TEST_ENV_SET(name) qEnvironmentVariableIsSet(name)
#define QB_TEST_ENV(name) qEnvironmentVariable(name)
#define QB_TEST_ENV_BYTES(name) qgetenv(name)
#define QB_TEST_ENV_INT(name, ok) qEnvironmentVariableIntValue(name, ok)
#else
#define QB_TEST_ENV_SET(name) false
#define QB_TEST_ENV(name) QString()
#define QB_TEST_ENV_BYTES(name) QByteArray()
#define QB_TEST_ENV_INT(name, ok) qb::testswitches::notRead(ok)
#endif
