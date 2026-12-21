// The shared changes of Android 0.106.0 (xvfb-run -a ./qb_v0106d_tests /tmp/shots; exit code = number of failed checks), on every
// system:
//   - 329: View > Customize Toolbars: the Handwriting button switched off is on no bar for the writer, and the dialog offers it among
//     the available items; put on a bar it is switched on and shows there; taken off every bar it is switched off; left alone, the
//     bars stay the standard ones
//   - 252: a tablet's "auto" device for a model (core/AiEngine.h, devicespeed): the processor until it is measured, then the graphics
//     chip once, then the faster of the two; short jobs measure nothing; without a graphics chip the processor; the energy-saving
//     mode uses the processor whatever was measured (pickDevice)
//   - 347: Android 17's memory limit of an app (core/SystemMemory.h): the limit of the process's cgroup (memory.high, memory.current),
//     the limit of the Memory Limiter's configuration by the device's MemTotal, and the figures the model rule then counts with
#include "core/AiEngine.h"
#include "core/ModelMemory.h"
#include "core/Power.h"
#include "core/SystemMemory.h"
#include "ui/AppSettings.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/ToolbarConfig.h"
#include "ui/handwriting/HandwritingSettings.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QHash>
#include <QListWidget>
#include <QStyleFactory>
#include <QTemporaryDir>
#include <QTest>
#include <QToolBar>
#include <QToolButton>

#include <atomic>
#include <cstdio>
#include <memory>

using namespace qb;

static int failures = 0;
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
static void settle(int ms = 150) { QTest::qWait(ms); }

// ---------------------------------------------------------------- 329
static bool hwShown() { return handwriting::HandwritingConfig::instance().get().buttonShown; }
static void setHwShown(bool on)
{
    handwriting::HandwritingSettings s = handwriting::HandwritingConfig::instance().get();
    s.buttonShown = on;
    handwriting::HandwritingConfig::instance().set(s);
}
static bool inAnyList(ToolbarDialog &dlg)
{
    for (toolbars::Bar b : toolbars::allBars()) {
        dlg.setBar(b);
        if (dlg.items().contains(QStringLiteral("handwriting")))
            return true;
    }
    return false;
}
static bool offered(ToolbarDialog &dlg)
{
    const QList<QListWidget *> lists = dlg.findChildren<QListWidget *>();
    for (const QListWidget *l : lists)
        for (int i = 0; i < l->count(); ++i)
            if (l->item(i)->data(Qt::UserRole).toString() == QLatin1String("handwriting") && !dlg.items().contains(QStringLiteral("handwriting")))
                return true;
    return false;
}
static bool barShows(MainWindow &w)
{
    for (QToolBar *bar : w.findChildren<QToolBar *>())
        for (QAction *a : bar->actions())
            if (QWidget *wid = bar->widgetForAction(a))
                if (wid->objectName() == QLatin1String("handwritingButton") && a->isVisible() && !bar->isHidden())
                    return true;
    return false;
}

static void handwritingOnBars()
{
    AppSettings &st = AppSettings::instance();
    for (toolbars::Bar b : toolbars::allBars())
        st.toolbarList(int(b)).clear();   // the standard bars
    st.notifyChanged();
    setHwShown(false);
    auto w = std::make_unique<MainWindow>();
    w->resize(1600, 900);
    w->show();
    settle(400);
    QAction *showAction = w->findChild<QAction *>(QStringLiteral("showHandwritingButton"));
    check(showAction && !showAction->isChecked(), QStringLiteral("(the Handwriting button is switched off at the start)"));
    check(!barShows(*w), QStringLiteral("(... and shows on no bar)"));
    check(toolbars::configured(toolbars::Bar::Tools).contains(QStringLiteral("handwriting")),
          QStringLiteral("(the standard Tools bar holds it, hidden while it is off)"));

    {
        ToolbarDialog dlg(w.get(), toolbars::Bar::Tools);
        check(!inAnyList(dlg), QStringLiteral("329: switched off, the dialog shows Handwriting on no bar"));
        dlg.setBar(toolbars::Bar::Tools);
        check(offered(dlg), QStringLiteral("329: ... and offers it among the available items of the Tools bar"));
        dlg.accept();   // nothing changed
        settle(200);
        check(!hwShown() && st.toolbarList(int(toolbars::Bar::Tools)).isEmpty(),
              QStringLiteral("329: OK without a change: still off, and the Tools bar is still the standard one (nothing of its own stored)"),
              st.toolbarList(int(toolbars::Bar::Tools)).join(QLatin1Char(',')));
    }
    {
        ToolbarDialog dlg(w.get(), toolbars::Bar::Main);
        check(dlg.addItem(QStringLiteral("handwriting")), QStringLiteral("329: Handwriting is put on the main toolbar"));
        dlg.accept();
        settle(400);
        check(hwShown() && showAction && showAction->isChecked(), QStringLiteral("329: put on a bar, the Handwriting button is switched on (View > Toolbars too)"));
        check(barShows(*w), QStringLiteral("329: ... and it shows on that bar"));
        check(toolbars::configured(toolbars::Bar::Main).contains(QStringLiteral("handwriting"))
                  && !toolbars::configured(toolbars::Bar::Tools).contains(QStringLiteral("handwriting")),
              QStringLiteral("329: ... the main toolbar holds it, the Tools bar no more"));
    }
    {
        ToolbarDialog dlg(w.get(), toolbars::Bar::Main);
        check(inAnyList(dlg), QStringLiteral("329: switched on, the dialog shows it where it stands"));
        dlg.setBar(toolbars::Bar::Main);
        check(dlg.removeItem(QStringLiteral("handwriting")), QStringLiteral("329: it is taken off the main toolbar"));
        dlg.accept();
        settle(400);
        check(!hwShown() && showAction && !showAction->isChecked(), QStringLiteral("329: taken off every bar, it is switched off"));
        check(!barShows(*w), QStringLiteral("329: ... and shows nowhere"));
    }
    {
        // the menu still switches it on: it comes back at the end of the Tools bar (0.99.0)
        showAction->trigger();
        settle(400);
        check(hwShown() && barShows(*w), QStringLiteral("329: View > Toolbars > Handwriting Button still switches it on, on a bar"));
    }
    w->close();
}

// ---------------------------------------------------------------- 252
static void deviceSpeed()
{
    namespace ds = qb::ai::devicespeed;
    std::printf("== 252: the measured device of a tablet\n");
    ds::forget();
    qb::ai::Device cpu, chip;
    cpu.name = QStringLiteral("Processor (CPU)");
    chip.gpu = true;
    chip.integrated = true;
    chip.index = 1;
    chip.name = QStringLiteral("Mali-G715");
    chip.free = chip.total = qint64(4) << 30;
    const QList<qb::ai::Device> both = {cpu, chip}, onlyCpu = {cpu};
    const QString m = QStringLiteral("qwen3-tts-0.6b");
    check(ds::autoChoice(m, both) == QLatin1String("cpu"), QStringLiteral("252: nothing measured: the processor first"));
    ds::record(m, QStringLiteral("ram"), 0.5, 2000);
    check(ds::measured(m, QStringLiteral("ram")) < 0, QStringLiteral("252: a job of less than a second of sound measures nothing"));
    ds::record(m, QStringLiteral("ram"), 4.0, 6000);
    check(qAbs(ds::measured(m, QStringLiteral("ram")) - 1.5) < 1e-9, QStringLiteral("252: the processor measured: 1.5 s of work per second of sound"),
          QString::number(ds::measured(m, QStringLiteral("ram"))));
    check(ds::autoChoice(m, both) == chip.where(), QStringLiteral("252: then the graphics chip once, to measure it"), ds::autoChoice(m, both));
    ds::record(m, chip.where(), 4.0, 9000);
    check(ds::autoChoice(m, both) == QLatin1String("cpu"), QStringLiteral("252: the graphics chip measured slower: the processor"));
    ds::record(m, chip.where(), 4.0, 1000);   // (the average of 2.25 and 0.25: 1.25, faster than 1.5)
    check(ds::autoChoice(m, both) == chip.where(), QStringLiteral("252: measured faster: the graphics chip"),
          QString::number(ds::measured(m, chip.where())));
    check(ds::autoChoice(QStringLiteral("whisper-small"), both) == QLatin1String("cpu"), QStringLiteral("252: each model is measured on its own"));
    check(ds::autoChoice(m, onlyCpu) == QLatin1String("cpu"), QStringLiteral("252: no graphics chip: the processor"));
    // the energy-saving mode (233): the processor, whatever was measured
    qb::power::Monitor::instance().setSaving(true);
    check(qb::power::savingActive() && !qb::ai::pickDevice(both, ds::autoChoice(m, both), qint64(1) << 30).gpu,
          QStringLiteral("252: in the energy-saving mode the processor, though the graphics chip was measured faster"));
    qb::power::Monitor::instance().setSaving(false);
    check(qb::ai::pickDevice(both, ds::autoChoice(m, both), qint64(1) << 30).gpu, QStringLiteral("252: ... and the graphics chip again after it"));
    ds::forget();
}

// ---------------------------------------------------------------- 347
static void memoryLimit()
{
    QHash<QString, QByteArray> files;
    auto read = [&](const QString &p) { return files.value(p); };
    files.insert(QStringLiteral("/sys/fs/cgroup/uid_10123/pid_4567/memory.high"), "3221225472\n");
    files.insert(QStringLiteral("/sys/fs/cgroup/uid_10123/pid_4567/memory.current"), "1073741824\n");
    sysmem::AppLimit a = sysmem::limitFromCgroup("0::/uid_10123/pid_4567\n", QStringLiteral("/sys/fs/cgroup"), read);
    check(a.limit == 3221225472LL && a.used == 1073741824LL, QStringLiteral("347: the cgroup's memory.high (3 GiB) and memory.current (1 GiB) are read"),
          QStringLiteral("%1 / %2").arg(a.limit).arg(a.used));
    files.insert(QStringLiteral("/sys/fs/cgroup/uid_10123/pid_4567/memory.high"), "max\n");
    a = sysmem::limitFromCgroup("0::/uid_10123/pid_4567\n", QStringLiteral("/sys/fs/cgroup"), read);
    check(a.limit == 0, QStringLiteral("347: \"max\" is no limit"), QString::number(a.limit));
    a = sysmem::limitFromCgroup("4:memory:/apps\n2:cpu:/apps\n", QStringLiteral("/sys/fs/cgroup"), read);
    check(a.limit == 0 && a.used < 0, QStringLiteral("347: cgroup v1's lines give no limit"));

    const QByteArray xml = "<MemoryLimiterConfig><version>1</version><configList>\n"
                           "<limitSet><!-- 16 GB --><minimumRequiredMemTotal>14336</minimumRequiredMemTotal>"
                           "<maximumAllowedMemTotal>18432</maximumAllowedMemTotal><memVisible>10240</memVisible><memNotVisible>5120</memNotVisible></limitSet>\n"
                           "<limitSet><!-- 12 GB --><minimumRequiredMemTotal>9216</minimumRequiredMemTotal>"
                           "<maximumAllowedMemTotal>14336</maximumAllowedMemTotal><memVisible>8192</memVisible><memNotVisible>4096</memNotVisible></limitSet>\n"
                           "<limitSet><!-- 8 GB --><minimumRequiredMemTotal>6144</minimumRequiredMemTotal>"
                           "<maximumAllowedMemTotal>9216</maximumAllowedMemTotal><memVisible>5120</memVisible><memNotVisible>2560</memNotVisible></limitSet>\n"
                           "</configList></MemoryLimiterConfig>";
    // (Android 0.109.1) 90 % of the file's figure: memory.high, where Android begins to slow the app down
    check(sysmem::limitFromConfig(xml, 15000) == 10240LL * 1024 * 1024 / 10 * 9, QStringLiteral("347: a 16 GB tablet (MemTotal 15000 MiB): 90 % of 10 GiB for the visible app"));
    check(sysmem::limitFromConfig(xml, 11500) == 8192LL * 1024 * 1024 / 10 * 9, QStringLiteral("347: a 12 GB tablet (MemTotal 11500 MiB): 90 % of 8 GiB"));
    check(sysmem::limitFromConfig(xml, 7600) == 5120LL * 1024 * 1024 / 10 * 9, QStringLiteral("347: an 8 GB tablet (MemTotal 7600 MiB): 90 % of 5 GiB"));
    check(sysmem::limitFromConfig(xml, 7600, false) == 2560LL * 1024 * 1024 / 10 * 9,
          QStringLiteral("347 (0.109.1): the same tablet while the app is not visible: 90 % of memNotVisible (2.5 GiB)"));
    check(sysmem::limitFromConfig(xml, 3000) == 0, QStringLiteral("347: a tablet below every set: no limit from the file"));
    check(sysmem::limitFromConfig("<nothing/>", 8000) == 0, QStringLiteral("347: a file without limit sets: no limit"));

    sysmem::Figures sys;
    sys.total = 12LL << 30;
    sys.available = 6LL << 30;
    sysmem::AppLimit app;
    app.limit = 8LL << 30;
    app.used = 5LL << 30;
    const sysmem::Figures f = sysmem::withinLimit(sys, app);
    check(f.total == (8LL << 30) && f.available == (3LL << 30),
          QStringLiteral("347: inside the limit: total 8 GiB, available the limit less the app's use (3 GiB), not the system's 6 GiB"),
          QStringLiteral("%1 / %2").arg(f.total).arg(f.available));
    app.used = -1;
    const sysmem::Figures g = sysmem::withinLimit(sys, app);
    check(g.total == (8LL << 30) && g.available == (6LL << 30), QStringLiteral("347: the use not known: the system's available, within the limit"));
    app.limit = 0;
    const sysmem::Figures h = sysmem::withinLimit(sys, app);
    check(h.total == sys.total && h.available == sys.available, QStringLiteral("347: no limit: the system's figures unchanged"));

    // ---- Android 0.109.1: Android 17 sets the limit on the app's UID cgroup (AOSP's page "Memory Limiter"), above the process's own
    const qint64 GiB = 1LL << 30;
    files.clear();
    files.insert(QStringLiteral("/sys/fs/cgroup/apps/uid_10123/memory.max"), QByteArray::number(5 * GiB) + "\n");
    files.insert(QStringLiteral("/sys/fs/cgroup/apps/uid_10123/memory.high"), QByteArray::number(5 * GiB / 10 * 9) + "\n");
    files.insert(QStringLiteral("/sys/fs/cgroup/apps/uid_10123/memory.current"), QByteArray::number(2 * GiB) + "\n");
    files.insert(QStringLiteral("/sys/fs/cgroup/apps/uid_10123/pid_4567/memory.high"), "max\n");
    files.insert(QStringLiteral("/sys/fs/cgroup/apps/uid_10123/pid_4567/memory.current"), QByteArray::number(GiB + GiB / 2) + "\n");
    a = sysmem::limitFromCgroup("0::/apps/uid_10123/pid_4567\n", QStringLiteral("/sys/fs/cgroup"), read);
    check(a.limit == 5 * GiB / 10 * 9 && a.used == 2 * GiB,
          QStringLiteral("347 (0.109.1): the process's memory.high is \"max\": the UID cgroup above it gives the limit (4.5 GiB) and its use (2 GiB, every process of the app)"),
          QStringLiteral("%1 / %2").arg(a.limit).arg(a.used));
    files.insert(QStringLiteral("/sys/fs/cgroup/apps/uid_10123/memory.high"), "max\n");
    a = sysmem::limitFromCgroup("0::/apps/uid_10123/pid_4567\n", QStringLiteral("/sys/fs/cgroup"), read);
    check(a.limit == 5 * GiB / 10 * 9, QStringLiteral("347 (0.109.1): only memory.max set (5 GiB): 90 % of it, where memory.high would be"),
          QString::number(a.limit));
    files.insert(QStringLiteral("/sys/fs/cgroup/apps/uid_10123/pid_4567/memory.high"), QByteArray::number(3 * GiB) + "\n");
    a = sysmem::limitFromCgroup("0::/apps/uid_10123/pid_4567\n", QStringLiteral("/sys/fs/cgroup"), read);
    check(a.limit == 3 * GiB && a.used == GiB + GiB / 2,
          QStringLiteral("347 (0.109.1): a lower limit on the process's own level wins, with that level's use"),
          QStringLiteral("%1 / %2").arg(a.limit).arg(a.used));
    files.remove(QStringLiteral("/sys/fs/cgroup/apps/uid_10123/pid_4567/memory.high"));
    a = sysmem::limitFromCgroup("0::/system/uid_10123/pid_4567\n", QStringLiteral("/sys/fs/cgroup"), read);
    check(a.limit == 0, QStringLiteral("347 (0.109.1): a process's path without a limit and no UID: none"), QString::number(a.limit));
    a = sysmem::limitFromCgroup("0::/system/uid_10123/pid_4567\n", QStringLiteral("/sys/fs/cgroup"), read, 10123);
    check(a.limit == 5 * GiB / 10 * 9 && a.used == 2 * GiB,
          QStringLiteral("347 (0.109.1): ... with the app's UID: its cgroup apps/uid_10123 is read"), QStringLiteral("%1 / %2").arg(a.limit).arg(a.used));

    // the limit while the app is not visible
    sysmem::AppLimit vis;
    vis.limit = 5 * GiB / 10 * 9;
    check(sysmem::backgroundLimit(vis, 0) == vis.limit / 2, QStringLiteral("347 (0.109.1): no configuration: half the visible limit while not visible"));
    check(sysmem::backgroundLimit(vis, 3 * GiB / 10 * 9) == 3 * GiB / 10 * 9, QStringLiteral("347 (0.109.1): the configuration's memNotVisible when known"));
    check(sysmem::backgroundLimit(vis, 8 * GiB) == vis.limit, QStringLiteral("347 (0.109.1): never above the visible limit"));
    vis.background = 2 * GiB;
    vis.used = 3 * GiB;
    check(vis.overBackground(), QStringLiteral("347 (0.109.1): 3 GiB used, 2 GiB allowed while not visible: over"));
    vis.used = -1;
    check(!vis.overBackground(), QStringLiteral("347 (0.109.1): the use not known: not over"));

    // the models when Android puts the app away
    {
        sysmem::Figures plenty;
        plenty.total = 16 * GiB;
        plenty.available = 14 * GiB;
        sysmem::setFakeRam(plenty);
        modelmem::ModelMemory mm;
        qint64 clock = 1000000;
        mm.setClock([&clock] { return clock; });
        std::atomic<int> asked{0};
        auto unloader = [&asked](const QString &) { ++asked; return true; };
        mm.requestLoad(QStringLiteral("idle"), QStringLiteral("Idle"), GiB, QStringLiteral("ram"), unloader);
        mm.modelLoaded(QStringLiteral("idle"));
        clock += 60000;
        mm.requestLoad(QStringLiteral("reading"), QStringLiteral("Reading"), GiB / 2, QStringLiteral("ram"), unloader);
        mm.modelLoaded(QStringLiteral("reading"));
        sysmem::AppLimit fake;
        fake.limit = 4 * GiB;
        fake.background = 2 * GiB;
        fake.used = GiB + GiB / 2;
        sysmem::setFakeAppLimit(fake);
        check(mm.onPutAway().isEmpty() && mm.isLoaded(QStringLiteral("idle")),
              QStringLiteral("347 (0.109.1): put away under the limit of an app that is not visible: the models stay"));
        fake.used = 3 * GiB;
        sysmem::setFakeAppLimit(fake);
        const QStringList gone = mm.onPutAway();
        QElapsedTimer t;
        t.start();
        while (mm.isLoaded(QStringLiteral("idle")) && t.elapsed() < 5000)
            QTest::qWait(20);
        check(gone == QStringList{QStringLiteral("idle")} && !mm.isLoaded(QStringLiteral("idle")) && mm.isLoaded(QStringLiteral("reading")),
              QStringLiteral("347 (0.109.1): put away above it: the idle model goes, the one in use (the last 30 s) stays"),
              gone.join(QLatin1Char(',')));
        sysmem::setFakeAppLimit(sysmem::AppLimit());
        check(mm.onPutAway().isEmpty() && mm.isLoaded(QStringLiteral("reading")), QStringLiteral("347 (0.109.1): no limit known: nothing goes"));
        sysmem::clearFakeAppLimit();
        mm.shutdown();
        sysmem::clearFakeRam();
    }
}

int main(int argc, char **argv)
{
    setvbuf(stdout, nullptr, _IOLBF, 0);
    QTemporaryDir tmp;
    const QString home = tmp.path() + QLatin1String("/h");
    QDir().mkpath(home);
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_CONFIG_HOME", (home + QLatin1String("/.config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home + QLatin1String("/.local/share")).toUtf8());
    qputenv("XDG_CACHE_HOME", (home + QLatin1String("/.cache")).toUtf8());
    qputenv("QB_NO_DIALOGS", "1");
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_NO_WELCOME", "1");
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderV0106dTest"));
    QCoreApplication::setApplicationName(QStringLiteral("QuillbinderV0106dTest"));
    QApplication app(argc, argv);
    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.welcomeShown = true;
    as.theme = QStringLiteral("light");
    as.spellCheck = false;
    as.backupOnClose = false;
    as.backupOnOpen = false;
    as.save();
    theme::apply();
    handwritingOnBars();
    memoryLimit();
    deviceSpeed();
    std::printf("\n%d failure(s)\n", failures);
    return failures;
}
