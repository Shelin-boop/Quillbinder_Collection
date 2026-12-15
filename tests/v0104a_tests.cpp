// The functions and fixes of 0.104.0 (rc4) without a suite of their own (xvfb-run -a ./qb_v0104a_tests /tmp/shots; exit code =
// number of failed checks):
//   - 228: the spelling language of a first start follows the program's language
//   - 233: the source of power (Linux's rule), the energy-saving mode, the battery warning, the processor and the small voice in the mode
//   - 235: what Help > Uninstall removes and what stays, and its window; 244 (0.105.0): the invitation links' registration on Linux
//   - 236: the connecting server's Legal Notice in English and German; U2: the official server's refusal no longer says "not open yet"
//   - 230, 231: the inspector's bottom row in the window's color under a theme with other strips (Shelin's Dark Theme), no Zoom list
//   - 234: the built-in profile's toolbars, and a profile file from before 0.104.0 de-cluttered when it is read
// (229, the crash of the Options window: qb_v0100j_tests; 220, the cores: qb_v0990b_tests; 236's server script: sync_server_tests.py)
#include "core/AiCatalog.h"
#include "core/AiEngine.h"
#include "core/Launcher.h"
#include "core/ModelMemory.h"
#include "core/Paths.h"
#include "core/Power.h"
#include "core/ReadAloud.h"
#include "core/SettingsLayer.h"
#include "core/Portable.h"
#include "core/Uninstall.h"
#include "core/collab/WanNode.h"
#include "core/ProjectTypes.h"
#include "text/MarkdownIO.h"
#include "text/TextProps.h"
#include "text/TextUtil.h"
#include "tools/QbWan.h"
#include "ui/AppSettings.h"
#include "ui/BatteryWarning.h"
#include "ui/Inspector.h"
#include "ui/JoinLinks.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/Profiles.h"
#include "ui/SpellChecker.h"
#include "ui/Theme.h"
#include "ui/UninstallDialog.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QTextCursor>
#include <QTextDocument>
#include <QTextBrowser>
#include <QTimer>
#include <cstdio>

using namespace qb;

static int failures = 0;
static QString outDir;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(1500)));
    }
    std::fflush(stdout);
}
static void shot(QWidget *w, const QString &name) { w->grab().save(outDir + QLatin1Char('/') + name + QStringLiteral(".png")); }
static void settle(int ms = 150)
{
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QTest::qWait(10);
    }
}
static void writeFile(const QString &path, const QByteArray &data)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    if (f.open(QIODevice::WriteOnly))
        f.write(data);
}

// ------------------------------------------------------------------ 228
static void spellingTests()
{
    std::printf("== 228: the spelling language of a first start\n");
    struct Case {
        const char *program, *system;
        QStringList installed;
        const char *want;
    };
    const QList<Case> cases = {
        {"de", "de_AT", {"de_AT", "de_DE", "en_US"}, "de_AT"},  {"de", "en_US", {"de_DE", "en_US"}, "de_DE"},
        {"de", "de_DE", {"en_US"}, "en_US"},                    {"en", "en_AU", {"en_GB", "en_US"}, "en_GB"},
        {"en", "en_US", {"en_GB", "en_US"}, "en_US"},           {"en", "C", {"en_US"}, "en_US"},
        {"fr", "fr_CA", {"fr_FR", "en_US"}, "fr_FR"},           {"pt", "pt_BR", {"pt_BR"}, "pt_BR"},
        {"pt", "de_DE", {"pt_BR"}, "pt_BR"},                    {"nl", "", {}, "en_US"},
    };
    QStringList bad;
    for (const Case &c : cases) {
        const QString got = SpellChecker::firstStartLanguage(QLatin1String(c.program), QLatin1String(c.system), c.installed);
        if (got != QLatin1String(c.want))
            bad << QStringLiteral("%1/%2 -> %3 (want %4)").arg(QLatin1String(c.program), QLatin1String(c.system), got, QLatin1String(c.want));
    }
    check(bad.isEmpty(), QStringLiteral("the program's language when its dictionary is installed (the system's variant first), else en_US"),
          bad.join(QLatin1String("; ")));
}

// ------------------------------------------------------------------ 233
static void powerTests(const QString &tmp)
{
    std::printf("== 233: the source of power and the energy-saving mode\n");
    using power::Source;
    auto supply = [&](const QString &root, const QString &name, const QMap<QString, QString> &files) {
        for (auto it = files.cbegin(); it != files.cend(); ++it)
            writeFile(root + QLatin1Char('/') + name + QLatin1Char('/') + it.key(), it.value().toUtf8() + "\n");
    };
    const QString a = tmp + QStringLiteral("/ps-a"), b = tmp + QStringLiteral("/ps-b"), c = tmp + QStringLiteral("/ps-c"),
                  d = tmp + QStringLiteral("/ps-d"), e = tmp + QStringLiteral("/ps-e");
    QDir().mkpath(a);   // a desktop: no supply at all
    supply(b, QStringLiteral("BAT0"), {{"type", "Battery"}, {"status", "Discharging"}});
    supply(b, QStringLiteral("AC"), {{"type", "Mains"}, {"online", "0"}});
    supply(c, QStringLiteral("BAT0"), {{"type", "Battery"}, {"status", "Charging"}});
    supply(c, QStringLiteral("ADP1"), {{"type", "Mains"}, {"online", "1"}});
    supply(d, QStringLiteral("hid-mouse-battery"), {{"type", "Battery"}, {"scope", "Device"}, {"status", "Discharging"}});
    supply(e, QStringLiteral("BAT1"), {{"type", "Battery"}, {"status", "Discharging"}});
    supply(e, QStringLiteral("ucsi-source-psy"), {{"type", "USB"}, {"online", "1"}});
    check(power::readSysfs(a) == Source::Mains && power::readSysfs(b) == Source::Battery && power::readSysfs(c) == Source::Mains
              && power::readSysfs(d) == Source::Mains && power::readSysfs(e) == Source::Mains
              && power::readSysfs(tmp + QStringLiteral("/none")) == Source::Unknown,
          QStringLiteral("Linux: on battery only with a system battery and no supply online (a mouse's battery, USB power and a desktop count as mains)"));
    // a battery alone, without a supply entry: its status decides
    const QString f = tmp + QStringLiteral("/ps-f");
    supply(f, QStringLiteral("BAT0"), {{"type", "Battery"}, {"status", "Discharging"}});
    check(power::readSysfs(f) == Source::Battery, QStringLiteral("... a battery alone that discharges: on battery"));

    power::Monitor &pm = power::Monitor::instance();
    qputenv("QB_TEST_POWER", "mains");
    pm.refresh();
    pm.setSaving(false);
    QWidget window;
    window.resize(600, 400);
    window.show();
    BatteryWarning warning(&window);
    modelmem::ModelMemory &mm = modelmem::ModelMemory::instance();
    mm.reset();
    qputenv("QB_TEST_POWER", "battery");
    pm.refresh();
    settle(100);
    check(pm.onBattery() && !warning.box(), QStringLiteral("on battery with no AI function at work: no warning"));
    mm.modelLoaded(QStringLiteral("v0104a-model"));
    settle(200);
    QMessageBox *box = warning.box();
#ifdef Q_OS_ANDROID
    // (Android 0.106.0, items 233 and 340) a tablet on battery is in the energy-saving mode by itself, without a warning (the manual)
    check(!box && power::savingActive(), QStringLiteral("Android: an AI model loads on battery: no warning; the energy-saving mode is on by itself"));
#else
    check(box && box->isVisible() && !box->isModal() && box->findChild<QPushButton *>(QStringLiteral("batterySaving"))
              && box->findChild<QPushButton *>(QStringLiteral("batteryContinue")),
          QStringLiteral("an AI model loads on battery: the warning, a window that does not stop the work, with Energy-Saving Mode and Continue"));
    if (box)
        shot(box, QStringLiteral("01-battery-warning"));
    if (QPushButton *s = box ? box->findChild<QPushButton *>(QStringLiteral("batterySaving")) : nullptr)
        s->click();
    settle(200);
    check(pm.saving() && power::savingActive() && !warning.box(), QStringLiteral("Energy-Saving Mode: the mode is on, the window closed"));
#endif
    mm.modelUsed(QStringLiteral("v0104a-model"));
    settle(100);
    check(!warning.box(), QStringLiteral("... and no second warning while the computer stays on battery"));
    // the processor in the mode, whatever the choice
    QList<ai::Device> devices;
    ai::Device cpu;
    cpu.index = 0;
    cpu.name = QStringLiteral("CPU");
    ai::Device card;
    card.index = 1;
    card.gpu = true;
    card.id = QStringLiteral("Vulkan0");
    card.name = QStringLiteral("Test Card");
    card.free = card.total = 8LL << 30;
    devices << cpu << card;
    QString why;
    const ai::Device picked = ai::pickDevice(devices, card.where(), 1LL << 30, &why);
    const ai::Device autoPick = ai::pickDevice(devices, QStringLiteral("auto"), 1LL << 30);
    check(!picked.gpu && !autoPick.gpu && why.contains(QLatin1String("Energy-saving")),
          QStringLiteral("... the AI functions use the processor, also when a graphics card is chosen"), why);
    readaloud::Settings rs;
    rs.language = QStringLiteral("en");
    rs.engine = QStringLiteral("qwen");
    const readaloud::EngineChoice ch = readaloud::chooseEngine(rs, devices, false);
    check(ch.model && ch.small && ch.reason == QLatin1String("saving"),
          QStringLiteral("... Read Aloud takes its small voice, also when Qwen3-TTS is chosen"), ch.model ? ch.model->id + QLatin1Char(' ') + ch.reason : QString());
    // plugged in again: the mode ends by itself; the next time on battery warns again (here: unplugged while a model is loaded)
    qputenv("QB_TEST_POWER", "mains");
    pm.refresh();
    settle(100);
    check(!pm.saving() && !power::savingActive() && ai::pickDevice(devices, card.where(), 1LL << 30).gpu,
          QStringLiteral("plugged in again: the mode ends by itself, the graphics card is used again"));
    qputenv("QB_TEST_POWER", "battery");
    pm.refresh();
    settle(200);
    box = warning.box();
#ifdef Q_OS_ANDROID
    check(!box && power::savingActive(), QStringLiteral("Android: unplugged while a model is loaded: no warning, the mode is on by itself again"));
#else
    check(box && box->text().contains(QLatin1String("unplugged")), QStringLiteral("unplugged while a model is loaded: the warning comes again"),
          box ? box->text() : QString());
    if (QPushButton *cn = box ? box->findChild<QPushButton *>(QStringLiteral("batteryContinue")) : nullptr)
        cn->click();
    settle(150);
    check(!pm.saving() && !warning.box(), QStringLiteral("Continue: the window closes, the mode stays off"));
#endif
    mm.modelUnloaded(QStringLiteral("v0104a-model"));
    qputenv("QB_TEST_POWER", "mains");
    pm.refresh();
    qunsetenv("QB_TEST_POWER");
}

// ------------------------------------------------------------------ 235
static void uninstallTests(const QString &home)
{
    std::printf("== 235: Help > Uninstall\n");
#ifdef Q_OS_ANDROID
    // (Android 0.106.0, item 340) the program has no Uninstall on Android (Help has none there): an app is removed through Android's own
    // settings, which take its folders with it
    Q_UNUSED(home);
    std::printf("SKIP  235: Help > Uninstall: Android removes an app through its own settings; the program has no Uninstall there\n");
    return;
#endif
    const QString data = dataDir();
    check(data.startsWith(home), QStringLiteral("(the data folder is the test's own)"), data);
    if (!data.startsWith(home))
        return;
    writeFile(data + QStringLiteral("/Backups/Novel #ab12c/2026-12-11.zip"), "backup");
    writeFile(data + QStringLiteral("/Emergency/notice.txt"), "emergency");
    writeFile(data + QStringLiteral("/ScrivenerProjects/Old.qbx/project.xml"), "project");
    writeFile(data + QStringLiteral("/Welcome/Welcome.qbx/project.xml"), "welcome");
    writeFile(data + QStringLiteral("/addons/sticky-notes/manifest.json"), "{}");
    writeFile(data + QStringLiteral("/profiles/Mine.qbprofile"), "[profile]\nversion=2\n");
    writeFile(data + QStringLiteral("/keyring/key.asc"), "key");
    writeFile(data + QStringLiteral("/wallet.qbw"), "wallet");
    writeFile(data + QStringLiteral("/livesync/registry.json"), "{}");
    const QString project = home + QStringLiteral("/Documents/Novel/Novel.qbx/project.xml");
    writeFile(project, "my novel");
    {
        QSettings s;
        s.setValue(QStringLiteral("v0104a/marker"), true);
        s.sync();
    }
    const QString settingsFile = settingslayer::programFile();
    const QString cache = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
#ifndef Q_OS_WIN
    // (the portable Windows program keeps no cache there: its session folder is in data)
    writeFile(cache + QStringLiteral("/web pages/x/page.html"), "cache");
#endif
#ifdef Q_OS_WIN
    // Windows 0.104.0 (item 235): the program folder goes too, the program file last; a project inside it stays
    const QString progDir = home + QStringLiteral("/Programs/Quillbinder");
    writeFile(progDir + QStringLiteral("/quillbinder.exe"), "program");
    writeFile(progDir + QStringLiteral("/Qt6Core.dll"), "qt");
    writeFile(progDir + QStringLiteral("/plugins/qb-x.dll"), "plugin");
    writeFile(progDir + QStringLiteral("/My Novel/My Novel.qbx"), "project");
    qputenv("QB_TEST_UNINSTALL_PROGRAM_DIR", QDir::toNativeSeparators(progDir).toUtf8());
    const QString appimage = progDir + QStringLiteral("/quillbinder.exe");
#else
    const QString appimage = home + QStringLiteral("/Applications/Quillbinder-0.104.0-rc4-x86_64.AppImage");
    writeFile(appimage, "appimage");
    writeFile(appimage + QStringLiteral(".before-update"), "old");
    qputenv("QB_TEST_APPIMAGE", appimage.toUtf8());
#endif
    const uninstall::Plan plan = uninstall::plan({data + QStringLiteral("/Welcome")});
    auto has = [](const QStringList &l, const QString &p) { return l.contains(QDir::cleanPath(p)); };
    check(has(plan.keep, data + QStringLiteral("/Backups")) && has(plan.keep, data + QStringLiteral("/Emergency"))
              && has(plan.keep, data + QStringLiteral("/ScrivenerProjects")) && has(plan.keep, data + QStringLiteral("/Welcome")),
          QStringLiteral("the plan keeps the backups, the emergency copies, the Scrivener working copies and the welcome project"), plan.keep.join(QLatin1String("; ")));
    check(has(plan.remove, data + QStringLiteral("/addons")) && has(plan.remove, data + QStringLiteral("/profiles"))
              && has(plan.remove, data + QStringLiteral("/keyring")) && has(plan.remove, data + QStringLiteral("/wallet.qbw"))
              && has(plan.remove, data + QStringLiteral("/livesync")) && !plan.remove.contains(QDir::cleanPath(data)),
          QStringLiteral("... and removes the add-ons, profiles, keys, wallet and Live Sync's data, but not the data folder itself"),
          plan.remove.join(QLatin1String("; ")));
    bool settingsGo = has(plan.remove, settingsFile);
    for (const QString &p : plan.remove)
        settingsGo |= QDir::cleanPath(settingsFile).startsWith(p + QLatin1Char('/'));   // (or a folder it is in: Windows' data\settings)
    check(!settingsFile.isEmpty() && settingsGo, QStringLiteral("... the settings file (or a folder of the program's that holds it)"), settingsFile);
#ifdef Q_OS_WIN
    check(!plan.remove.isEmpty() && plan.remove.last() == QDir::cleanPath(appimage) && plan.program == QDir::cleanPath(appimage)
              && has(plan.remove, progDir + QStringLiteral("/Qt6Core.dll")) && has(plan.remove, progDir + QStringLiteral("/plugins"))
              && has(plan.keep, progDir + QStringLiteral("/My Novel")) && uninstall::programFolder(plan) == QDir::cleanPath(progDir),
          QStringLiteral("... and the program folder's files, the program last; a project inside the program folder stays"),
          plan.remove.isEmpty() ? QString() : plan.remove.last());
    {
        // the helper that removes after the program's end: its script names the program folder's files, never the project
        const QString script = home + QStringLiteral("/helper.ps1");
        qputenv("QB_TEST_UNINSTALL_HELPER", QDir::toNativeSeparators(script).toUtf8());
        QString why;
        const bool started = uninstall::finishAfterExit(plan, &why);
        qunsetenv("QB_TEST_UNINSTALL_HELPER");
        QFile f(script);
        const QString text = f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
        check(started && text.contains(QDir::toNativeSeparators(progDir + QStringLiteral("/Qt6Core.dll")))
                  && text.contains(QDir::toNativeSeparators(appimage)) && !text.contains(QStringLiteral("My Novel"))
                  && text.contains(QStringLiteral("Get-Process")),
              QStringLiteral("... the helper waits for the folder's programs and removes the rest, not the project"), why + text.left(300));
    }
#else
    check(!plan.remove.isEmpty() && plan.remove.last() == QDir::cleanPath(appimage) && plan.program == QDir::cleanPath(appimage)
              && has(plan.remove, appimage + QStringLiteral(".before-update")),
          QStringLiteral("... and the AppImage last, with the copy an update left"), plan.remove.isEmpty() ? QString() : plan.remove.last());
#endif
    QStringList outside;
    for (const QString &p : plan.remove)
        if (!p.startsWith(home))
            outside << p;
    check(outside.isEmpty() && !has(plan.remove, home + QStringLiteral("/Documents")), QStringLiteral("... nothing outside the user's folder, no project"),
          outside.join(QLatin1String("; ")));

    // the window: Uninstall waits for the keys
    {
        UninstallDialog dlg(plan, true);
        dlg.show();
        settle(100);
        auto *run = dlg.findChild<QPushButton *>(QStringLiteral("uninstallRun"));
        auto *noCopy = dlg.findChild<QCheckBox *>(QStringLiteral("uninstallNoCopy"));
        const bool waited = run && !run->isEnabled();
        if (noCopy)
            noCopy->setChecked(true);
        check(waited && run->isEnabled() && dlg.findChild<QPushButton *>(QStringLiteral("uninstallSaveKeys"))
                  && dlg.listText().contains(QDir::toNativeSeparators(data + QStringLiteral("/Backups"))),
              QStringLiteral("the window: with keys on the computer Uninstall waits until they were saved or the writer ticks that no copy is needed; "
                             "it names the places that stay"));
        shot(&dlg, QStringLiteral("02-uninstall"));
        UninstallDialog none(plan, false);
        auto *run2 = none.findChild<QPushButton *>(QStringLiteral("uninstallRun"));
        check(run2 && run2->isEnabled() && none.findChild<QPushButton *>(QStringLiteral("uninstallSaveKeys"))->isHidden(),
              QStringLiteral("... without keys no question about them"));
    }

#if !defined(Q_OS_WIN) && !defined(Q_OS_ANDROID)
    // 0.105.0 (item 244): the invitation links' registration goes with the rest; another program's line in mimeapps.list stays
    {
        writeFile(joinlink::mimeAppsFile(), "[Default Applications]\ntext/plain=other-editor.desktop;\n");
        QString why;
        const bool registered = joinlink::registerHandler(&why) && joinlink::isRegistered() && QFileInfo::exists(joinlink::desktopFile());
        uninstallui::removeSystemEntries();
        QFile m(joinlink::mimeAppsFile());
        const QString mime = m.open(QIODevice::ReadOnly) ? QString::fromUtf8(m.readAll()) : QString();
        check(registered && !QFileInfo::exists(joinlink::desktopFile()) && !joinlink::isRegistered()
                  && !mime.contains(QLatin1String("x-scheme-handler/quillbinder")) && mime.contains(QLatin1String("text/plain=other-editor.desktop;")),
              QStringLiteral("244: Uninstall removes quillbinder-join.desktop and its line in mimeapps.list; another program's line stays"),
              why + QStringLiteral(" | ") + mime.simplified());
    }
#endif
    QStringList failed;
    const bool ok = uninstall::run(plan, &failed);
    QStringList still;
    for (const QString &p : {data + QStringLiteral("/addons"), data + QStringLiteral("/wallet.qbw"), settingsFile, cache + QStringLiteral("/web pages"),
                             appimage, appimage + QStringLiteral(".before-update")})
        if (QFileInfo::exists(p))
            still << p;
    check(ok && failed.isEmpty() && still.isEmpty(),
          QStringLiteral("run: everything of the plan is gone (add-ons, wallet, settings, cache, the AppImage)"),
          failed.join(QLatin1String("; ")) + QStringLiteral(" | still there: ") + still.join(QLatin1String("; ")));
    check(QFileInfo::exists(data + QStringLiteral("/Backups/Novel #ab12c/2026-12-11.zip")) && QFileInfo::exists(data + QStringLiteral("/Emergency/notice.txt"))
              && QFileInfo::exists(data + QStringLiteral("/ScrivenerProjects/Old.qbx/project.xml"))
              && QFileInfo::exists(data + QStringLiteral("/Welcome/Welcome.qbx/project.xml")) && QFileInfo::exists(project),
          QStringLiteral("... the backups, the emergency copies, the Scrivener working copies, the welcome project and the projects stay"));
#ifdef Q_OS_WIN
    check(QFileInfo::exists(progDir + QStringLiteral("/My Novel/My Novel.qbx")) && !QFileInfo::exists(progDir + QStringLiteral("/plugins")),
          QStringLiteral("... and the project inside the program folder"));
    qunsetenv("QB_TEST_UNINSTALL_PROGRAM_DIR");
#endif
    qunsetenv("QB_TEST_APPIMAGE");
}

// ------------------------------------------------------------------ 236, U2
static void legalTests()
{
    std::printf("== 236: the connecting server's Legal Notice; U2\n");
    const QString en = livesync::connectingServerNotice(QStringLiteral("en")), de = livesync::connectingServerNotice(QStringLiteral("de")),
                  fr = livesync::connectingServerNotice(QStringLiteral("fr"));
    check(en.startsWith(QLatin1String("# Legal Notice")) && en.contains(QLatin1String("The server stores none of this data"))
              && de.startsWith(QLatin1String("# Rechtlicher Hinweis")) && de.contains(QLatin1String("Der Server speichert keine dieser Daten"))
              && fr == en,
          QStringLiteral("the Legal Notice in English, in German for the German program, in English for the others"));
    QString shown;
    QTimer::singleShot(400, [&shown] {
        for (QWidget *w : QApplication::topLevelWidgets())
            if (w->objectName() == QLatin1String("legalNoticeDialog") && w->isVisible()) {
                if (auto *t = w->findChild<QTextBrowser *>(QStringLiteral("legalNoticeText")))
                    shown = t->toPlainText();
                shot(w, QStringLiteral("03-legal-notice"));
                static_cast<QDialog *>(w)->reject();
            }
    });
    livesync::showConnectingServerNotice(nullptr);
    check(shown.contains(QLatin1String("non-commercial hobby project")) && !shown.contains(QLatin1String("# ")),
          QStringLiteral("... its window shows the text (as formatted text)"), shown.left(200));
    const QString refused = livesync::wanRelaySentence(QBWAN_RELAY_NO_SECRET, collab::officialServerHost());
    check(!refused.contains(QLatin1String("not open to everyone")) && refused.contains(QLatin1String("turned this device away")),
          QStringLiteral("U2: a refusal of the official server no longer says that it is not open yet"), refused);
}

// ------------------------------------------------------------------ 230, 231
static void bottomRowTests()
{
    std::printf("== 230, 231: the inspector's bottom row\n");
    AppSettings &as = AppSettings::instance();
    as.theme = QStringLiteral("shelins-dark");
    as.save();
    theme::apply();
    Inspector insp;
    insp.resize(420, 500);
    insp.show();
    settle(300);
    QWidget *foot = insp.findChild<QWidget *>(QStringLiteral("inspectorFoot"));
    const QColor window = QApplication::palette().color(QPalette::Window);
    const QColor strips = theme::color(theme::Role::InspectorBackground);
    QColor seen;
    if (foot) {
        const QImage img = foot->grab().toImage();
        seen = img.pixelColor(img.width() - 3, img.height() / 2);
        shot(&insp, QStringLiteral("04-inspector-foot-shelins-dark"));
    }
    check(foot && strips != window && seen == window, QStringLiteral("230: under Shelin's Dark Theme the bottom row has the window's color, not the strips'"),
          QStringLiteral("seen %1, window %2, strips %3").arg(seen.name(), window.name(), strips.name()));
    check(!insp.findChild<QComboBox *>(QStringLiteral("inspectorZoom")) && !insp.findChild<QWidget *>(QStringLiteral("inspectorZoomTitle")),
          QStringLiteral("231: no Zoom list and no zoom title in the inspector's bottom row"));
    as.theme = QStringLiteral("light");
    as.save();
    theme::apply();
}

// ------------------------------------------------------------------ Windows 0.104.0: S-E04's find
// The Markdown form keeps markers off white space at a run's end (0.64.2, by design): a superscript space before a comment comes
// back plain; the letters keep their superscript, and the comment its text and format (the system test's S-E04, seed 894417,
// found the space; its record of the formats does not count a space's superscript any more, as it did not count its bold).
static void markdownSuperscriptTests()
{
    std::printf("== S-E04: a superscript space before a comment, through the Markdown form\n");
    QTextDocument d;
    QTextCursor c(&d);
    QTextCharFormat plain, sup;
    sup.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
    c.insertText(QStringLiteral("x "), plain);
    c.insertText(QStringLiteral("ab "), sup);
    QTextCharFormat note = text::noteFormat(NoteKind::Comment, QStringLiteral("s-e04"), QStringLiteral("a comment"));
    note.setVerticalAlignment(QTextCharFormat::AlignSuperScript);
    c.insertText(QStringLiteral("cd"), note);
    c.insertText(QStringLiteral(" y"), plain);
    Formatting f;
    const QString md = md::write(&d, f);
    QTextDocument back;
    md::read(md, &back, f);
    auto at = [&back](int pos) {
        QTextCursor k(&back);
        k.setPosition(pos + 1);   // (the format of the character before the cursor)
        return k.charFormat();
    };
    const bool same = back.toPlainText() == d.toPlainText();
    check(same, QStringLiteral("S-E04: the text comes back as it was"), md);
    check(same && at(2).verticalAlignment() == QTextCharFormat::AlignSuperScript && at(3).verticalAlignment() == QTextCharFormat::AlignSuperScript,
          QStringLiteral("S-E04: the superscript letters before the comment keep their superscript"), md);
    check(same && at(4).verticalAlignment() == QTextCharFormat::AlignNormal,
          QStringLiteral("S-E04: the space at the run's end comes back plain (the markers stay off white space, by design)"), md);
    check(same && at(5).verticalAlignment() == QTextCharFormat::AlignSuperScript && at(6).verticalAlignment() == QTextCharFormat::AlignSuperScript
              && NoteKind(at(5).intProperty(props::NoteKind)) == NoteKind::Comment && at(6).stringProperty(props::NoteText) == QLatin1String("a comment"),
          QStringLiteral("S-E04: the comment keeps its superscript, its text and its place"), md);
}

// ------------------------------------------------------------------ 234
// ---------------------------------------------------------------- 232: the Live Sync service starts from the program file
static QString readSource(const QString &rel)
{
    QFile f(QStringLiteral(QB_TEST_SOURCE_DIR "/") + rel);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

static void launcherTests()
{
    const QByteArray old = qgetenv("APPIMAGE");
    qputenv("APPIMAGE", "/tmp/a folder/Quillbinder-x86_64.AppImage");
#ifdef Q_OS_WIN
    // (Windows 0.104.0) no AppImage: the program file that starts anew is the built-in program, here this process's file
    check(QDir::cleanPath(launcher::startProgram()) == QDir::cleanPath(QCoreApplication::applicationFilePath()),
          QStringLiteral("232: on Windows the program file that starts anew is the program itself"), launcher::startProgram());
#else
    check(launcher::startProgram() == QLatin1String("/tmp/a folder/Quillbinder-x86_64.AppImage"),
          QStringLiteral("232: from an AppImage, the program file that starts anew is the AppImage itself"), launcher::startProgram());
#endif
    if (old.isEmpty())
        qunsetenv("APPIMAGE");
    else
        qputenv("APPIMAGE", old);
    for (const QString &rel : {QStringLiteral("src/ui/MainWindowLiveSync.cpp"), QStringLiteral("src/ui/LiveSyncServiceControl.cpp")}) {
        const QString src = readSource(rel);
        const qsizetype at = src.indexOf(QLatin1String("--live-sync-service"));
        const QString around = at < 0 ? QString() : src.mid(qMax<qsizetype>(0, at - 1200), 1400);
        check(at > 0 && around.contains(QLatin1String("launcher::startProgram()")) && !around.contains(QLatin1String("applicationFilePath")),
              QStringLiteral("232: %1 starts the service through the program file (launcher::startProgram), on every system").arg(rel));
    }
    char p0[] = "quillbinder", svc[] = "--live-sync-service", proj[] = "/tmp/Novel.scriv";
    char *asService[] = {p0, svc, nullptr};
    char *plain[] = {p0, nullptr};
    char *withProject[] = {p0, proj, nullptr};
    check(!launcher::countsAsStart(asService) && launcher::countsAsStart(plain) && launcher::countsAsStart(withProject)
              && launcher::countsAsStart(nullptr),
          QStringLiteral("232: the start of the Live Sync service is no counted start of a program update; a window's start is"));
    const QString l = readSource(QStringLiteral("src/core/Launcher.cpp"));
    const qsizetype inc = l.indexOf(QLatin1String("attempts + 1"));
    check(inc > 0 && l.lastIndexOf(QLatin1String("countsAsStart(argv)"), inc) > l.indexOf(QLatin1String("static void runCore")),
          QStringLiteral("... and the loader counts a start of an installed update only when countsAsStart says so"));
}

static void profileTests()
{
    std::printf("== 234: the built-in profile and older profile files\n");
    profiles::Content c;
    const bool read = profiles::read(profiles::builtInName(), &c);
    const QStringList tools = c.values.value(QStringLiteral("toolbars/bar-tools")).toStringList();
    check(read && tools.contains(QLatin1String("image")) && !tools.contains(QLatin1String("showInvisibles"))
              && !tools.contains(QLatin1String("tool:speech-transcription.record"))
              && !tools.contains(QLatin1String("tool:translation-proofreading.window"))
              && c.values.value(QStringLiteral("toolbars/extraShown")).toStringList().contains(QLatin1String("status"))
              && c.values.value(QStringLiteral("editing/newFontFamily")).toString() == QLatin1String("Sitka")
              && !c.values.contains(QStringLiteral("backup/dir")),
          QStringLiteral("Shelin's: the toolbars as 0.103.1 settled them, Labels and Status shown, Sitka kept, no backup folder"), tools.join(QLatin1String(", ")));
    // a profile file of 0.103.1 or older (version 1) with the toolbars of before 0.103.1
    const QString file = profiles::userDir() + QStringLiteral("/Older.qbprofile");
    writeFile(file, "[profile]\nversion=1\nname=Older\n\n[toolbars]\n"
                    "bar-tools=bookmarks, quickRef, notes, |, compile, |, showInvisibles, composition, tool:speech-transcription.record, showInspector\n");
    profiles::Content o;
    const bool readOld = profiles::read(QStringLiteral("Older"), &o);
    const QStringList t2 = o.values.value(QStringLiteral("toolbars/bar-tools")).toStringList();
    const QStringList para = o.values.value(QStringLiteral("toolbars/bar-paragraph")).toStringList();
    check(readOld && !t2.contains(QLatin1String("showInvisibles")) && !t2.contains(QLatin1String("tool:speech-transcription.record"))
              && t2.contains(QLatin1String("image")) && (para.isEmpty() || para.contains(QLatin1String("showInvisibles"))),
          QStringLiteral("a profile file from before 0.104.0 gets the de-cluttering when it is read"),
          t2.join(QLatin1String(", ")) + QLatin1String(" / ") + para.join(QLatin1String(", ")));
    QString err;
    const bool wrote = profiles::write(QStringLiteral("Older"), o, &err);
    QSettings back(file, QSettings::IniFormat);
    check(wrote && back.value(QStringLiteral("profile/version")).toInt() == 2, QStringLiteral("... and a profile written now is version 2"), err);
}

int main(int argc, char **argv)
{
#ifdef Q_OS_WIN
    setvbuf(stdout, nullptr, _IONBF, 0);
#else
    setvbuf(stdout, nullptr, _IOLBF, 0);
#endif
    QTemporaryDir tmp;
    const QString home = tmp.path() + QLatin1String("/h");
    QDir().mkpath(home);
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_CONFIG_HOME", (home + QLatin1String("/.config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home + QLatin1String("/.local/share")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home + QLatin1String("/.cache")).toUtf8());
#ifdef Q_OS_WIN
    // (Windows 0.104.0) HOME and XDG_* mean nothing there: the program's data folder (the portable "data") inside the run's home,
    // and its settings file in data\settings, as main() makes it
    qputenv("QB_DATA_DIR", QDir::toNativeSeparators(home + QLatin1String("/data")).toUtf8());
    QSettings::setDefaultFormat(QSettings::IniFormat);
    portable::useProgramFolder();
#endif
    qputenv("QB_KEYBOARD_LAYOUT", "us");
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_TEST_KEYSTORE", ("file:" + tmp.path() + "/keys.json").toUtf8());
    QCoreApplication::setOrganizationName(QStringLiteral("Quillbinder"));
    QCoreApplication::setApplicationName(QStringLiteral("Quillbinder"));
    QApplication app(argc, argv);
    QLocale::setDefault(QLocale::c());
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QIcon::setThemeSearchPaths(QIcon::themeSearchPaths() << QStringLiteral(":/icons"));
    QIcon::setThemeName(QStringLiteral("qbicons"));
    QIcon::setFallbackThemeName(QStringLiteral("qbicons"));
    QApplication::setFont(QFont(QStringLiteral("Noto Sans"), 10));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.theme = QStringLiteral("light");
    as.save();
    theme::apply();
    spellingTests();
    powerTests(tmp.path());
    legalTests();
    bottomRowTests();
    markdownSuperscriptTests();
    profileTests();
    launcherTests();
    uninstallTests(home);   // (last: it removes the settings and the data folder of this run)
    std::printf("%d failure(s)\n", failures);
    return failures;
}
