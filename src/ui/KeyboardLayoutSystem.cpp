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

QString fromCommand(const QString &program, const QStringList &args)
{
    if (QStandardPaths::findExecutable(program).isEmpty())
        return {};
    QProcess p;
    p.start(program, args);
    if (!p.waitForFinished(1500)) {
        p.kill();
        p.waitForFinished(300);
        return {};
    }
    return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0 ? QString::fromLocal8Bit(p.readAllStandardOutput()) : QString();
}

QString linuxLayout()
{
    // 1. the variable the compositors and many sessions set
    const QString env = QString::fromLocal8Bit(qgetenv("XKB_DEFAULT_LAYOUT"));
    if (!env.isEmpty())
        return firstCode(env);
    // 2. KDE's own keyboard settings
    {
        QSettings kde(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kxkbrc"),
                      QSettings::IniFormat);
        if (kde.value(QStringLiteral("Layout/Use")).toString() == QLatin1String("true")) {
            const QString list = kde.value(QStringLiteral("Layout/LayoutList")).toStringList().join(QLatin1Char(','));
            if (!list.isEmpty())
                return firstCode(list);
        }
    }
    // 3. the X server (also through XWayland)
    const QString x = fromCommand(QStringLiteral("setxkbmap"), {QStringLiteral("-query")});
    {
        const auto m = QRegularExpression(QStringLiteral("^layout:\\s*(\\S+)"), QRegularExpression::MultilineOption).match(x);
        if (m.hasMatch())
            return firstCode(m.captured(1));
    }
    // 4. GNOME's input sources, e.g. [('xkb', 'de')]
    const QString g = fromCommand(QStringLiteral("gsettings"), {QStringLiteral("get"), QStringLiteral("org.gnome.desktop.input-sources"),
                                                               QStringLiteral("sources")});
    {
        const auto m = QRegularExpression(QStringLiteral("'xkb',\\s*'([^']+)'")).match(g);
        if (m.hasMatch())
            return firstCode(m.captured(1));
    }
    // 5. the system's default
    QFile f(QStringLiteral("/etc/default/keyboard"));
    if (f.open(QIODevice::ReadOnly)) {
        const auto m = QRegularExpression(QStringLiteral("^XKBLAYOUT=(.*)$"), QRegularExpression::MultilineOption)
                           .match(QString::fromLocal8Bit(f.readAll()));
        if (m.hasMatch())
            return firstCode(m.captured(1));
    }
    return {};
}


} // namespace

QString systemLayout()
{
    // a test names the layout itself ("de", "us", "fr", ...; "none": the system does not tell)
    if (QB_TEST_ENV_SET("QB_KEYBOARD_LAYOUT")) {
        const QString v = QB_TEST_ENV("QB_KEYBOARD_LAYOUT").trimmed().toLower();
        return v == QLatin1String("none") ? QString() : v;
    }
    return linuxLayout();
}

} // namespace keyboardlayout
} // namespace qb
