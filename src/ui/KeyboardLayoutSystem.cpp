#include "core/TestSwitches.h"
#include "ui/KeyboardLayout.h"

#include <QFile>
#include <QGuiApplication>
#include <QInputMethod>
#include <QLocale>
#include <QProcess>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

#include <windows.h>

namespace qb {
namespace keyboardlayout {

namespace {

// "de(nodeadkeys)", "DE", "de-DE", "de,us" -> "de"
QString firstCode(QString text)
{
    text = text.trimmed().toLower();
    const QRegularExpression re(QStringLiteral("^[\"']?([a-z]{2,3})"));
    const auto m = re.match(text);
    return m.hasMatch() ? m.captured(1) : QString();
}


QString windowsLayout()
{
    // the language of the keyboard layout of the thread that has the keyboard: 0x07 = German (sub-language 1 Germany,
    // 3 Austria); the other languages are not told apart
    const HKL hkl = GetKeyboardLayout(0);
    const unsigned lang = unsigned(reinterpret_cast<quintptr>(hkl)) & 0xFFFFu;
    const unsigned primary = lang & 0x3FFu;
    const unsigned sub = lang >> 10;
    if (primary == 0x07)
        return sub == 3 ? QStringLiteral("at") : sub == 1 ? QStringLiteral("de") : QStringLiteral("de-other");
    if (primary == 0x09)
        return QStringLiteral("en");
    // 0.95.0 (item 102): the other languages of the program (the layout is the language's usual one)
    switch (primary) {
    case 0x0C: return QStringLiteral("fr");
    case 0x0A: return QStringLiteral("es");
    case 0x10: return QStringLiteral("it");
    case 0x16: return sub == 1 ? QStringLiteral("br") : QStringLiteral("pt");
    case 0x1F: return QStringLiteral("tr");
    case 0x13: return QStringLiteral("nl");
    case 0x15: return QStringLiteral("pl");
    case 0x19: return QStringLiteral("ru");
    case 0x21: return QStringLiteral("id");
    default: break;
    }
    return QStringLiteral("other");
}

} // namespace

QString systemLayout()
{
    // a test names the layout itself ("de", "us", "fr", ...; "none": the system does not tell)
    if (QB_TEST_ENV_SET("QB_KEYBOARD_LAYOUT")) {
        const QString v = QB_TEST_ENV("QB_KEYBOARD_LAYOUT").trimmed().toLower();
        return v == QLatin1String("none") ? QString() : v;
    }
    return windowsLayout();
}

} // namespace keyboardlayout
} // namespace qb
