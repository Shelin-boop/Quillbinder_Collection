// Invitation links: see JoinLinks.h.
#include "ui/JoinLinks.h"

#include "core/Launcher.h"
#include "core/TestSwitches.h"
#include "core/collab/JoinCode.h"
#include "ui/LiveSyncControl.h"
#include "ui/ToolHost.h"
#include "ui/WinShell.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonObject>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUrl>


namespace qb {
namespace joinlink {

namespace {
const char *kAnswerKey = "livesync/joinLinks"; // "yes", "no", or not set
const char *kMime = "x-scheme-handler/quillbinder";
const char *kDesktop = "quillbinder-join.desktop";

QString programFile()
{
    return QDir::toNativeSeparators(QFileInfo(launcher::startProgram()).absoluteFilePath());
}


} // namespace

Answer answer()
{
    const QString v = QSettings().value(QLatin1String(kAnswerKey)).toString();
    return v == QLatin1String("yes") ? Answer::Yes : v == QLatin1String("no") ? Answer::No : Answer::Unasked;
}

void setAnswer(Answer a)
{
    QSettings s;
    if (a == Answer::Unasked)
        s.remove(QLatin1String(kAnswerKey));
    else
        s.setValue(QLatin1String(kAnswerKey), a == Answer::Yes ? QStringLiteral("yes") : QStringLiteral("no"));
}

QString desktopFile()
{
    QString base = qEnvironmentVariable("XDG_DATA_HOME");
    if (base.isEmpty())
        base = QDir::homePath() + QStringLiteral("/.local/share");
    return base + QStringLiteral("/applications/") + QLatin1String(kDesktop);
}

QString mimeAppsFile()
{
    QString base = qEnvironmentVariable("XDG_CONFIG_HOME");
    if (base.isEmpty())
        base = QDir::homePath() + QStringLiteral("/.config");
    return base + QStringLiteral("/mimeapps.list");
}

QString openCommand()
{
    return QStringLiteral("\"%1\" \"%2\"").arg(programFile(), QStringLiteral("%1"));
}

bool registerHandler(QString *why)
{
    QSettings reg(winshell::classesKey(), QSettings::NativeFormat);
    reg.setValue(QStringLiteral("quillbinder/Default"), QStringLiteral("URL:Quillbinder invitation"));
    reg.setValue(QStringLiteral("quillbinder/URL Protocol"), QString());
    reg.setValue(QStringLiteral("quillbinder/DefaultIcon/Default"), QStringLiteral("\"%1\",0").arg(programFile()));
    reg.setValue(QStringLiteral("quillbinder/shell/open/command/Default"), openCommand());
    reg.sync();
    if (reg.status() != QSettings::NoError || !isRegistered()) {
        if (why)
            *why = QCoreApplication::translate("JoinLinks", "The registry entries could not be written.");
        return false;
    }
    return true;
}

bool unregisterHandler(QString *why)
{
    Q_UNUSED(why)
    QSettings reg(winshell::classesKey(), QSettings::NativeFormat);
    reg.remove(QStringLiteral("quillbinder"));
    reg.sync();
    return !isRegistered();
}

bool isRegistered()
{
    QSettings reg(winshell::classesKey(), QSettings::NativeFormat);
    return reg.value(QStringLiteral("quillbinder/shell/open/command/Default")).toString().compare(openCommand(), Qt::CaseInsensitive) == 0;
}

void follow(bool wanOn)
{
    if (QB_TEST_ENV_SET("QB_NO_LINK_HANDLER")) // (the suites that switch WAN on leave the test machine's settings alone)
        return;
    if (wanOn && answer() == Answer::Yes) {
        if (!isRegistered()) // (Linux: written again when the AppImage moved)
            registerHandler();
    } else if (isRegistered()) {
        unregisterHandler();
    }
}

Notifier &Notifier::instance()
{
    static Notifier n;
    return n;
}

void Notifier::openUrl(const QUrl &url) { open(url.toString()); }

void open(const QString &codeOrLink)
{
    livesync::setPendingJoinCode(codeOrLink);
    emit Notifier::instance().linkOpened();
}

bool handToRunning(const QString &link)
{
    for (const QString &peer : toolhost::host().peers()) {
        const QJsonObject r = toolhost::Host::query(peer, QJsonObject{{QStringLiteral("cmd"), QStringLiteral("joinLink")}, {QStringLiteral("link"), link}}, 3000);
        if (r.value(QStringLiteral("ok")).toBool())
            return true;
    }
    return false;
}

} // namespace joinlink
} // namespace qb
