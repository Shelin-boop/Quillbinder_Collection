// 0.114.0 (points 1 and 2), on a tablet: a project that this device shared before Live Sync was set up anew (the app was removed and installed again, for
// example), and Live Sync's switches while File > Options shows "This project". Linux checks the same with its server (its suite v0113n, the parts
// "left..."); a tablet has no server program, so this suite has what goes without one:
//   who       a folder that really is another device's: a paired one, one that is not paired, and one that stops; saved in Scrivener's format
//   window    Share This Project... asks, in English and in German: Cancel changes nothing, "It Is Not Shared Any More" puts aside what the earlier
//             sharing left, and every text and every setting is as it was
//   copies    the project saved as a new one, and restored from a backup, has nothing of the sharing
//   switches  OK in "This project" leaves alone what was switched elsewhere
//   ./qb_v0114a_tests /tmp/shots        (QB_V0114A_PART=<who|window|copies|switches>[,...] runs those parts)
static const char *kSuite = "v0114a";
#include "keys_here_fixture.h"

#include "core/SettingsLayer.h"
#include "ui/AppSettings.h"
#include "ui/LiveSyncControl.h"
#include "ui/LiveSyncDialogs.h"
#include "ui/OptionsDialog.h"

#include <QCheckBox>
#include <QLineEdit>
#include <QMessageBox>
#include <QScreen>
#include <QThread>
#include <QTimer>
#include <QTranslator>

// two devices that reach the same folder (in a cloud or on a network drive), and a plain project in Scrivener's format
static void testWho(const QString &tmp)
{
    std::printf("== a folder that another device shares\n");
    QString err;
    Dev a(tmp, QS("Workshop")), b(tmp, QS("Laptop"));
    const Made m = makeProject(tmp + QS("/cloud"), QS("My Novel"));
    const QString uuid = a.svc->shareProject(m.folder, &err);
    check(!uuid.isEmpty() && !a.svc->earlierSharing(m.folder).there && a.svc->shareProject(m.folder, &err) == uuid, QS("a device shares a project; for itself there is nothing to ask"), err);
    Service::EarlierSharing e = b.svc->earlierSharing(m.folder);
    check(e.there && !e.paired && !e.sameName && e.hostName == QLatin1String("Workshop") && e.hostId == a.id->deviceId() && e.last.isValid(), QS("a device that reaches the folder as well reads who it is"), e.hostName);
    check(b.svc->shareProject(m.folder, &err).isEmpty() && err.contains(QLatin1String("Another device shares this project")), QS("... and does not share it by itself"), err);
    b.svc->openPairing(&err);
    a.svc->pairWith(QS("127.0.0.1"), b.svc->port());
    check(waitFor([&] { return !a.code.isEmpty() && a.code == b.code; }), QS("(the two are paired)"), a.code + QLatin1Char(' ') + b.code);
    a.svc->confirmPairing(true);
    b.svc->confirmPairing(true);
    check(waitFor([&] { return a.paired && b.paired; }), QS("(... both say yes)"));
    e = b.svc->earlierSharing(m.folder);
    err.clear();
    check(e.there && e.paired && !b.svc->putEarlierSharingAside(m.folder, &err) && err.contains(QLatin1String("\"Workshop\" shares this project")) && QFileInfo::exists(m.folder + QS("/livesync/authority.json")),
          QS("a paired device is there: what it shares cannot be put aside"), err);
    b.svc->removeDevice(a.id->deviceId());
    check(!b.svc->earlierSharing(m.folder).paired, QS("... until it is removed"));
    a.svc->stopSharing(uuid);
    check(!b.svc->earlierSharing(m.folder).there, QS("Stop Sharing on the other device frees the folder"));
    check(!b.svc->shareProject(m.folder, &err).isEmpty(), QS("... and this one shares it"), err);
    {
        auto p = Project::open(m.folder + QS("/My Novel.qbx"), &err);
        auto wc = p ? scrivener::convertToScrivener(p.get(), tmp + QS("/My Novel.scriv"), &err, false, {}, QS("My Novel")) : nullptr;
        const QString to = wc ? wc->folderPath() : QString();
        check(!to.isEmpty() && !QFileInfo::exists(to + QS("/livesync")) && !QFileInfo::exists(to + QS("/livesync-local")) && !QFileInfo::exists(tmp + QS("/My Novel.scriv/livesync")), QS("saved in Scrivener's format, it takes nothing of the sharing along"), err + to);
    }
}

// every file of a project as the program reads it, without what belongs to Live Sync
static QMap<QString, QByteArray> insideOf(const QString &folder)
{
    const vault::Scope scope(folder);
    QMap<QString, QByteArray> m;
    for (const QString &f : filesOf(folder)) {
        QByteArray b;
        if (f.startsWith(QLatin1String("livesync")) || f == QLatin1String("settings/lock"))
            continue;
        m.insert(f, vault::readFile(folder + QLatin1Char('/') + f, &b) ? b : QByteArray("(cannot be read)"));
    }
    return m;
}

// a project with keys of its own that "Desk", this tablet before it was set up anew, shares; its files hold what Live Sync kept
static QString sharedBefore(const QString &tmp, const QString &name, Made *m)
{
    QString err;
    *m = makeProject(tmp + QS("/mine"), name);
    const pk::Created made = pk::create(QS("K7T2M"), name);
    check(made.ok && pk::writeFiles(m->folder, made.files, &err) && crypto::encryptFolder(m->folder, made.recipients, {}, &err, made.set), QS("(a project with keys of its own)"), err);
    Here before(tmp, QS("Desk"));
    const QString uuid = before.dev.svc->shareProject(m->folder, &err);
    check(!uuid.isEmpty() && before.w->openProject(m->folder + QLatin1Char('/') + name + QS(".qbx")), QS("the device shares it, and it is open as a shared one"), err);
    QTextCursor(before.w->project()->docs()->text(m->ch1)).insertText(QS("Written while it was shared. "));
    pause(2000);
    return uuid;
}

static void testWindow(const QString &tmp)
{
    std::printf("== Share This Project... after Live Sync was set up anew\n");
    AppSettings::instance().backupDir = tmp + QS("/backups");
    QString err;
    for (const bool inGerman : {false, true}) {
        QTranslator german, ofQt;
        if (inGerman) {
            check(german.load(QS(":/translations/quillbinder_de.qm")) && ofQt.load(QS(":/translations/qt_de.qm")), QS("(the German texts)"));
            QApplication::installTranslator(&german);
            QApplication::installTranslator(&ofQt);
        }
        const QString at = tmp + (inGerman ? QS("/de") : QS("/en")), name = inGerman ? QS("The Weir") : QS("My Novel");
        Made m;
        const QString first = sharedBefore(at, name, &m);
        {
            Here pc(at, QS("DeskAnew"));
            check(pc.w->openProject(m.folder + QLatin1Char('/') + name + QS(".qbx")), QS("set up anew, the device opens it"));
            const auto text = [&] { return pc.w->project() ? pc.w->project()->docs()->text(m.ch1)->toPlainText() : QString(); };
            check(text().startsWith(QS("Written while it was shared. ")), QS("... with its latest text"), text());
            const QMap<QString, QByteArray> asOpened = insideOf(m.folder);
            const auto kept = [&] { return QDir(m.folder + QS("/livesync-local/earlier")).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(); };
            QString title, said, button;
            bool fits = false;
            const auto answer = [&](bool yes) {
                title.clear();
                QTimer::singleShot(600, qApp, [&, yes] {
                    for (QWidget *x : QApplication::topLevelWidgets())
                        if (auto *box = qobject_cast<QMessageBox *>(x); box && box->isVisible()) {
                            title = box->windowTitle();
                            said = box->text();
                            button = box->button(QMessageBox::Yes)->text();
                            // (a tablet held upright has 800 units of width at 1,280 x 800, and 1,200 here)
                            fits = box->screen()->availableGeometry().contains(box->frameGeometry()) && box->width() <= 800;
                            std::printf("      the window: %d x %d\n", box->width(), box->height());
                            shot(box, inGerman ? QS("earlier-asked-de") : QS("earlier-asked"));
                            box->button(yes ? QMessageBox::Yes : QMessageBox::No)->click();
                        }
                });
                pc.menu("lsShareProject")->trigger();
            };
            answer(false);
            check(title == (inGerman ? QS("Dieses Projekt wurde schon einmal geteilt") : QS("This Project Was Shared Before")), QS("the command asks first"), title);
            check(said.contains(QLatin1String("\"Desk\"")) && button == (inGerman ? QS("Es wird nicht mehr geteilt") : QS("It Is Not Shared Any More")), QS("... and names the device"), said + QLatin1Char('|') + button);
            check(fits, QS("... in a window that has room on a tablet held upright"));
            check(QFileInfo::exists(m.folder + QS("/livesync/authority.json")) && kept() == 0 && !pc.dev.svc->registry()->findByFolder(m.folder) && insideOf(m.folder) == asOpened, QS("Cancel changes nothing"));
            answer(true);
            RegistryEntry e;
            check(!title.isEmpty() && kept() == 1 && waitFor([&] { return pc.dev.svc->registry()->findByFolder(m.folder, &e) && pc.dev.svc->isHosting(e.uuid); }) && e.uuid != first, QS("\"%1\": what was there is put aside, and this device shares the project anew").arg(button), err);
            pause(1500);
            check(text().startsWith(QS("Written while it was shared. ")), QS("... and the text is as it was"), text());
            pc.w->closeProject();
        }
        if (inGerman) {
            QApplication::removeTranslator(&ofQt);
            QApplication::removeTranslator(&german);
        }
    }
}

static void testCopies(const QString &tmp)
{
    std::printf("== copies of a project that this device shared before\n");
    AppSettings::instance().backupDir = tmp + QS("/backups");
    QString err;
    Made m;
    sharedBefore(tmp, QS("My Novel"), &m);
    const auto unshared = [](const QString &folder) { return !folder.isEmpty() && !QFileInfo::exists(folder + QS("/livesync")) && !QFileInfo::exists(folder + QS("/livesync-local")) && !QFileInfo::exists(folder + QS("/livesync-replica.json")); };
    const auto reads = [&](const QString &folder) {
        QString why;
        const auto p = Project::open(folder, &why);
        return p && p->docs()->text(m.ch1)->toPlainText().startsWith(QS("Written while it was shared. "));
    };
    auto p = Project::open(m.folder, &err);
    check(p != nullptr, QS("(the project opens)"), err);
    if (!p)
        return;
    auto c = scrivener::copyAsQuillbinder(p.get(), tmp + QS("/copies"), QS("My Novel Again"), &err);
    const QString copy = c ? c->folderPath() : QString();
    c.reset();
    QString zip, file;
    const bool backed = backup::backupProject(p.get(), tmp + QS("/backups"), 0, &zip, &err);
    p.reset();
    const bool back = backed && !backup::restore(zip, tmp + QS("/restored"), &file, &err).isEmpty();
    const QString restored = QFileInfo(file).absolutePath();
    check(unshared(copy) && reads(copy), QS("the project is saved as a new one: its text is there, and nothing of the sharing"), err + copy);
    check(back && unshared(restored) && reads(restored), QS("... and so is one that is restored from a backup"), err + restored);
    check(QFileInfo::exists(m.folder + QS("/livesync/authority.json")), QS("... the original keeps its own"));
    Dev anew(tmp, QS("DeskAnew"));
    check(!anew.svc->earlierSharing(copy).there && !anew.svc->shareProject(copy, &err).isEmpty(), QS("the new project is shared at once, without a question"), err);
}

// Live Sync's own switches and servers: which of them are this program's, and which belong to the sharing that ends
static void testSwitches(const QString &tmp)
{
    std::printf("== the switches and servers of Live Sync\n");
    AppSettings::instance().backupDir = tmp + QS("/backups");
    QString err;
    const Made m = makeProject(tmp + QS("/mine"), QS("My Novel"));
    const pk::Created made = pk::create(QS("K7T2M"), QS("My Novel"));
    check(made.ok && pk::writeFiles(m.folder, made.files, &err) && crypto::encryptFolder(m.folder, made.recipients, {}, &err, made.set), QS("a project with keys of its own"), err);
    const QString file = m.folder + QS("/My Novel.qbx");
    const auto inFile = [](const char *key) { return settingslayer::programValues().value(QS("livesync/") + QLatin1String(key)).toString(); };
    const auto switches = [&] {
        QStringList l;
        for (const char *k : {"enabled", "deviceName", "keepHosting", "wanOn", "wanKeep", "wanOfficial", "wanServer", "wanPins", "coopColor"})
            l << QLatin1String(k) + QLatin1Char('=') + (QLatin1String(k) == QLatin1String("wanPins") ? livesync::prefWanPin(QS("sync.example")) : inFile(k));
        return l.join(QLatin1Char(' '));
    };
    const auto set = [] {
        livesync::setPrefEnabled(true);
        livesync::setPrefDeviceName(QS("Old Desk"));
        livesync::setPrefKeepHosting(true);
        livesync::setPrefWanOn(true);
        livesync::setPrefWanKeep(true);
        livesync::setPrefWanServer(QS("sync.example"));
        livesync::setPrefWanPin(QS("sync.example"), QS("aa11"));
        QSettings().setValue(QS("livesync/coopColor"), QS("#336699"));
    };
    set();
    const QString all = switches(), tablet = QString(40, QLatin1Char('a'));
    QString first;
    {
        Here before(tmp, QS("Desk"));
        first = before.dev.svc->shareProject(m.folder, &err);
        check(!first.isEmpty() && before.dev.svc->setProjectServer(first, QS("own.example"), QS("bb22"), &err) && before.ctl.projectServer(first).host == QLatin1String("own.example"), QS("the project is shared, with a sync server of its own"), err);
        before.dev.svc->setAccess(first, tablet, Role::Reader);
        QSettings().setValue(QS("livesync/fonts/") + first, QS("send"));
        pause(500);
    }
    Here pc(tmp, QS("DeskAnew"));
    RegistryEntry e;
    livesync::dialogHooks().confirm = [&](QWidget *, const QString &title, const QString &, const QString &action) { return title == QLatin1String("This Project Was Shared Before") && action == QLatin1String("It Is Not Shared Any More"); };
    check(pc.w->openProject(file), QS("the project is open"));
    pc.menu("lsShareProject")->trigger();
    check(pc.dev.svc->registry()->findByFolder(m.folder, &e) && pc.dev.svc->isHosting(e.uuid), QS("Share This Project... asks, puts the earlier sharing aside, and this device hosts it"));
    livesync::dialogHooks().confirm = {};
    check(pc.dev.svc->registry()->findByFolder(m.folder, &e) && e.uuid != first, QS("it is a new sharing"));
    check(switches() == all, QS("every switch and the server of File > Options > Live Sync are as before"), all + QS(" | ") + switches());
    check(e.wanHost.isEmpty() && !pc.ctl.projectServer(e.uuid).isSet(), QS("known: the project's own sync server is not taken along"), e.wanHost);
    check(!e.access.contains(tablet), QS("known: nor is the list of the devices with their rights"), dump(e.access));
    check(QSettings().value(QS("livesync/fonts/") + e.uuid).toString().isEmpty(), QS("known: nor is the answer about the fonts"));

    // the options window, in "This project"
    pause(500);
    {
        const vault::Scope scope(m.folder);
        QSettings().setValue(QS("editing/quoteStyle"), QS("en"));
        settingslayer::sync();
    }
    check(settingslayer::active(), QS("(the project's options are in use)"));
    for (const bool here : {false, true}) {
        set();
        pc.w->closeProject();
        check(pc.w->openProject(file), QS("the project is opened anew"));
        OptionsDialog::setNextScope(here ? OptionsDialog::ThisProject : OptionsDialog::AllProjects);
        OptionsDialog dlg(pc.w);
        dlg.show();
        auto *keep = in<QCheckBox>(&dlg, "liveSyncKeep"), *wanKeep = in<QCheckBox>(&dlg, "liveSyncWanKeep");
        auto *server = in<QLineEdit>(&dlg, "liveSyncWanServer");
        const QString shown = QS("%1 %2 %3").arg(keep && keep->isChecked()).arg(wanKeep && wanKeep->isChecked()).arg(server ? server->text() : QString());
        // (a tablet offers no "Keep hosting": its box is hidden and off, and what the settings say of it stays as it is)
        check(shown == QLatin1String("0 1 sync.example") && keep && keep->isHidden(), QS("Options, \"%1\": Live Sync shows what is set").arg(here ? QS("This project") : QS("All projects")), shown);
        keep->setChecked(false);
        wanKeep->setChecked(false);
        server->setText(QS("other.example"));
        emit server->editingFinished();
        const QString now = switches();
        dlg.apply();
        dlg.accept();
        check(now == switches() && inFile("wanServer") == QLatin1String("other.example") && inFile("keepHosting") == QLatin1String("true") && inFile("wanKeep") == QLatin1String("false"), QS("... and OK keeps what was changed there"), now + QS(" | ") + switches());
    }
    // switched outside the options window, then OK in "This project"
    set();
    pc.w->closeProject();
    check(pc.w->openProject(file), QS("the project is opened anew"));
    livesync::setPrefWanOn(false);
    livesync::setPrefWanServer(QS("third.example"));
    {
        const QString now = switches();
        OptionsDialog::setNextScope(OptionsDialog::ThisProject);
        OptionsDialog dlg(pc.w);
        dlg.show();
        dlg.apply();
        dlg.accept();
        check(now == switches() && inFile("wanServer") == QLatin1String("third.example"), QS("OK in \"This project\" leaves alone what was switched elsewhere"), now + QS(" | ") + switches());
    }
    // Apply, then a switch elsewhere, then OK; the color of Co-Op back to its standard; and an option of the project beside it
    {
        set();
        pc.w->closeProject();
        check(pc.w->openProject(file), QS("the project is opened anew"));
        OptionsDialog::setNextScope(OptionsDialog::ThisProject);
        OptionsDialog dlg(pc.w);
        dlg.show();
        in<QCheckBox>(&dlg, "liveSyncKeep")->setChecked(false);
        in<QAbstractButton>(&dlg, "liveSyncCoopColorStandard")->click(); // (on a page that is not in front)
        if (auto *q = in<QComboBox>(&dlg, "optQuoteStyle"))
            q->setCurrentIndex(q->findData(QS("de")));
        dlg.apply();
        livesync::setPrefKeepHosting(true);
        livesync::setPrefWanServer(QS("fourth.example"));
        dlg.apply();
        dlg.accept();
        const vault::Scope scope(m.folder);
        check(inFile("keepHosting") == QLatin1String("true") && inFile("wanServer") == QLatin1String("fourth.example"), QS("Apply, a switch elsewhere, and OK: the last word counts"), switches());
        check(!settingslayer::programValues().contains(QS("livesync/coopColor")), QS("\"Standard\" takes the color of Co-Op out, in \"This project\" as well"), inFile("coopColor"));
        check(settingslayer::projectValues().value(QS("editing/quoteStyle")).toString() == QLatin1String("de") && settingslayer::programValues().value(QS("editing/quoteStyle")).toString() == QLatin1String("en")
                  && settingslayer::projectValues().size() == 1, QS("... and an option of the project is the project's, as before"), QStringList(settingslayer::projectValues().keys()).join(QLatin1Char(' ')));
    }
    // a thread that asks for the switches for the first time while a project is open (its settings are then a copy that is made anew for the next project)
    {
        check(settingslayer::active(), QS("(a project with options of its own is open)"));
        std::unique_ptr<QThread> t(QThread::create([] { livesync::setPrefWanServer(QS("fifth.example")); }));
        t->start();
        t->wait();
        check(inFile("wanServer") == QLatin1String("fifth.example"), QS("the switches always go into the program's own settings"), inFile("wanServer"));
    }
    pc.w->closeProject();
    check(inFile("wanServer") == QLatin1String("fifth.example"), QS("... and stay when the project is closed"), inFile("wanServer"));
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
    qbtest::setDataHome(home.path() + QLatin1String("/data"));
    qputenv("HOME", home.path().toUtf8());
    qputenv("QB_TEST_KEYSTORE", (QLatin1String("file:") + home.path() + QLatin1String("/store")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    QApplication::setStyle(QStyleFactory::create(QS("Fusion")));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.backupOnClose = as.backupOnOpen = as.backupOnManualSave = false;
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    if (!crypto::available()) {
        std::printf("this build has no encryption\n1 failure(s)\n");
        return 1;
    }
    const QStringList parts = qEnvironmentVariable("QB_V0114A_PART").split(QLatin1Char(','), Qt::SkipEmptyParts);
    const QList<QPair<QString, void (*)(const QString &)>> all{{QS("who"), testWho}, {QS("window"), testWindow}, {QS("copies"), testCopies}, {QS("switches"), testSwitches}};
    for (const auto &[name, run] : all)
        if (parts.isEmpty() || parts.contains(name)) {
            QTemporaryDir tmp;
            run(tmp.path());
        }
    std::printf("%d checks passed\n%d failure(s)\n", passes, failures); // (the last line is what every runner looks for)
    return failures ? 1 : 0;
}
