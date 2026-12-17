// Linked into every test program (tests/CMakeLists.txt, last lines): before main() the program's default locale is the
// C locale, so that the checks that compare number formats ("11.0 pt", "44,825", "1.5x") do not depend on the LANG
// of the computer the suites run on. A test that needs another locale sets it itself.
#include <QLocale>

namespace {
struct CLocaleAtStart {
    CLocaleAtStart() { QLocale::setDefault(QLocale::c()); }
} cLocaleAtStart;
} // namespace
