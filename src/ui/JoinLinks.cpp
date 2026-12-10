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

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>
#endif

namespace qb {
namespace joinlink {

namespace {
const char *kAnswerKey = "livesync/joinLinks"; // "yes", "no", or not set
const char *kMime = "x-scheme-handler/quillbinder";
const char *kDesktop = "quillbinder-join.desktop";

QString programFile()
{
#if defined(Q_OS_WIN)
    return QDir::toNativeSeparators(QFileInfo(launcher::startProgram()).absoluteFilePath());
#else
    const QString appImage = qEnvironmentVariable("APPIMAGE"); // (the AppImage, not the file inside its mount)
    return appImage.isEmpty() ? QCoreApplication::applicationFilePath() : appImage;
#endif
}

#if !defined(Q_OS_WIN) && !defined(Q_OS_ANDROID)
// the user's mimeapps.list with the line for the scheme set ("" = removed); other lines stay as they are
bool writeMimeApps(const QString &value, QString *why)
{
    const QString path = mimeAppsFile();
    QStringList lines;
    QFile in(path);
    if (in.open(QIODevice::ReadOnly | QIODevice::Text)) {
        lines = QString::fromUtf8(in.readAll()).split(QLatin1Char('\n'));
    } else if (in.exists()) { // (item 176: never written over without having read it)
        if (why)
            *why = QCoreApplication::translate("JoinLinks", "%1 could not be read.").arg(path);
        return false;
    }
    in.close();
    while (!lines.isEmpty() && lines.last().isEmpty())
        lines.removeLast();
    const QString key = QLatin1String(kMime) + QLatin1Char('=');
    QString section;
    int defaults = -1, at = -1;
    for (int i = 0; i < lines.size(); ++i) {
        const QString l = lines.at(i).trimmed();
        if (l.startsWith(QLatin1Char('['))) {
            section = l;
            if (l == QLatin1String("[Default Applications]"))
                defaults = i;
        } else if (section == QLatin1String("[Default Applications]") && l.startsWith(key)) {
            at = i;
        }
    }
    if (value.isEmpty()) {
        if (at < 0)
            return true;
        lines.removeAt(at);
    } else if (at >= 0) {
        lines[at] = key + value + QLatin1Char(';');
    } else if (defaults >= 0) {
        lines.insert(defaults + 1, key + value + QLatin1Char(';'));
    } else {
        if (!lines.isEmpty())
            lines << QString();
        lines << QStringLiteral("[Default Applications]") << key + value + QLatin1Char(';');
    }
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile out(path);
    if (!out.open(QIODevice::WriteOnly | QIODevice::Text) || out.write((lines.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8()) < 0 || !out.commit()) {
        if (why)
            *why = QCoreApplication::translate("JoinLinks", "%1 could not be written.").arg(path);
        return false;
    }
    return true;
}
#endif

#ifdef Q_OS_ANDROID
bool switchAlias(bool on)
{
    const QJniObject ctx(QNativeInterface::QAndroidApplication::context());
    if (!ctx.isValid())
        return false;
    const QJniObject pkg = ctx.callObjectMethod("getPackageName", "()Ljava/lang/String;");
    QJniObject pm = ctx.callObjectMethod("getPackageManager", "()Landroid/content/pm/PackageManager;");
    QJniObject comp("android/content/ComponentName", "(Ljava/lang/String;Ljava/lang/String;)V", pkg.object<jstring>(),
                    QJniObject::fromString(QStringLiteral("io.github.shelin_boop.quillbinder.JoinLink")).object<jstring>());
    if (!pm.isValid() || !comp.isValid())
        return false;
    // COMPONENT_ENABLED_STATE_ENABLED 1, _DISABLED 2; DONT_KILL_APP 1
    pm.callMethod<void>("setComponentEnabledSetting", "(Landroid/content/ComponentName;II)V", comp.object(), jint(on ? 1 : 2), jint(1));
    return pm.callMethod<jint>("getComponentEnabledSetting", "(Landroid/content/ComponentName;)I", comp.object()) == (on ? 1 : 2);
}
#endif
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
#ifdef Q_OS_WIN
    return QStringLiteral("\"%1\" \"%2\"").arg(programFile(), QStringLiteral("%1"));
#else
    QString p = programFile();
    p.replace(QLatin1Char('\\'), QStringLiteral("\\\\")).replace(QLatin1Char('"'), QStringLiteral("\\\""));
    return QStringLiteral("\"%1\" %u").arg(p);
#endif
}

bool registerHandler(QString *why)
{
#if defined(Q_OS_ANDROID)
    if (!switchAlias(true)) {
        if (why)
            *why = QCoreApplication::translate("JoinLinks", "Android did not take the link handler.");
        return false;
    }
    return true;
#elif defined(Q_OS_WIN)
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
#else
    const QString text = QStringLiteral("[Desktop Entry]\nType=Application\nName=Quillbinder\nComment=%1\nExec=%2\n"
                                        "Icon=quillbinder\nTerminal=false\nNoDisplay=true\nMimeType=%3;\n")
                             .arg(QCoreApplication::translate("JoinLinks", "Opens Quillbinder's invitation links in the Join window"),
                                  openCommand(), QLatin1String(kMime));
    QDir().mkpath(QFileInfo(desktopFile()).absolutePath());
    QSaveFile f(desktopFile());
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text) || f.write(text.toUtf8()) < 0 || !f.commit()) {
        if (why)
            *why = QCoreApplication::translate("JoinLinks", "%1 could not be written.").arg(desktopFile());
        return false;
    }
    return writeMimeApps(QLatin1String(kDesktop), why);
#endif
}

bool unregisterHandler(QString *why)
{
#if defined(Q_OS_ANDROID)
    Q_UNUSED(why)
    return switchAlias(false);
#elif defined(Q_OS_WIN)
    Q_UNUSED(why)
    QSettings reg(winshell::classesKey(), QSettings::NativeFormat);
    reg.remove(QStringLiteral("quillbinder"));
    reg.sync();
    return !isRegistered();
#else
    bool ok = true;
    if (QFileInfo::exists(desktopFile()) && !QFile::remove(desktopFile())) {
        ok = false;
        if (why)
            *why = QCoreApplication::translate("JoinLinks", "%1 could not be removed.").arg(desktopFile());
    }
    return writeMimeApps(QString(), why) && ok;
#endif
}

bool isRegistered()
{
#if defined(Q_OS_ANDROID)
    const QJniObject ctx(QNativeInterface::QAndroidApplication::context());
    if (!ctx.isValid())
        return false;
    const QJniObject pkg = ctx.callObjectMethod("getPackageName", "()Ljava/lang/String;");
    QJniObject pm = ctx.callObjectMethod("getPackageManager", "()Landroid/content/pm/PackageManager;");
    QJniObject comp("android/content/ComponentName", "(Ljava/lang/String;Ljava/lang/String;)V", pkg.object<jstring>(),
                    QJniObject::fromString(QStringLiteral("io.github.shelin_boop.quillbinder.JoinLink")).object<jstring>());
    return pm.isValid() && comp.isValid()
           && pm.callMethod<jint>("getComponentEnabledSetting", "(Landroid/content/ComponentName;)I", comp.object()) == 1;
#elif defined(Q_OS_WIN)
    QSettings reg(winshell::classesKey(), QSettings::NativeFormat);
    return reg.value(QStringLiteral("quillbinder/shell/open/command/Default")).toString().compare(openCommand(), Qt::CaseInsensitive) == 0;
#else
    QFile f(desktopFile());
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const QString d = QString::fromUtf8(f.readAll());
    QFile m(mimeAppsFile());
    const QString apps = m.open(QIODevice::ReadOnly) ? QString::fromUtf8(m.readAll()) : QString();
    return d.contains(QStringLiteral("Exec=") + openCommand() + QLatin1Char('\n'))
           && apps.contains(QLatin1String(kMime) + QLatin1Char('=') + QLatin1String(kDesktop));
#endif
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
