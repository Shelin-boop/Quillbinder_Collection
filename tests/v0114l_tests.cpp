// 0.114.0: Project > Check and Clean Up... for a project that lies on a Quillbinder server (nas-server/) and is open here with Live Sync. The real server runs
// as a process of its own. Checks:
//   served     this device's own backups and files go aside; before that, the collection "Old Passages" reaches the server; texts, pictures, and
//              snapshots stay; and back
//   away       the server is out of reach: nothing is put aside, and the program says why
//   handed     the server is switched off in order: the PC hosts the project, and cleans up
//   sharedSince  cleaned up alone, shared afterward, then undone: what all devices have in common stays aside
//   QB_V0114L_PART=<served|away|handed|sharedSince>[,...] ./qb_v0114l_tests /tmp/shots
static const char *kSuite = "v0114l";
#include "keys_here_fixture.h"
#include "nas_locks_fixture.h"

#include "core/OldPassages.h"
#include "core/ProjectCheck.h"
#include "core/ProjectCleanup.h"
#include "core/SafeSave.h"
#include "core/Snapshots.h"
#include "ui/AppSettings.h"
#include "ui/ProjectCheckDialog.h"
#include "ui/PutOnServerDialog.h"

#include <QCheckBox>
#include <QTextCursor>
#include <QTimer>

namespace check_ = qb::projectcheck;
namespace clean_ = qb::cleanup;

// the server with its page, and locks that the ticked devices open
struct Nas {
    Server s;
    Browser b;
    LocksForm f;
    explicit Nas(const QString &tmp) : s(tmp + QS("/nas")), f{b}
    {
        s.env = {{QS("QUILLBINDER_PASSWORD"), QS("page password")}, {QS("QB_TEST_NAS_VAULT_PORT"), QString::number(freePort())},
                 {QS("QB_TEST_NAS_LOOK_MS"), QS("300")}, {QS("QB_TEST_NAS_GONE_MS"), QS("2500")}};
        b.port = s.page;
    }
    bool start() { return s.start() && (b.cookie.clear(), b.login(QS("page password"))); }
    bool lock(const QStringList &devices)
    {
        b.get("/");
        b.get("/locks");
        return waitFor([&] {
            QStringList there;
            for (const auto &x : f.boxes())
                there << x.first.mid(7);
            return std::all_of(devices.begin(), devices.end(), [&](const QString &d) { return there.contains(d); });
        }, 20000) && f.set(true, QString(), false, devices) && waitFor([&] { return f.live().contains(QLatin1String("id=\"done\"")); });
    }
    bool isOpen(int ms = 20000) { return waitFor([&] { return pageSays(b) == QLatin1String("open"); }, ms); }
    QString copy(const QString &uuid) const
    {
        QDirIterator it(s.data + QS("/encrypted/projects/") + uuid, {QS("*.quillbinder")}, QDir::Dirs);
        return it.hasNext() ? it.next() : QString();
    }
    bool hosts(const QString &title, int ms = 90000)
    {
        return waitFor([&] {
            const QString l = b.live();
            const int at = int(l.indexOf(QS("<h3>") + title));
            return at >= 0 && l.indexOf(QLatin1String("This server hosts it"), at) > 0 && l.indexOf(QLatin1String("This server hosts it"), at) < l.indexOf(QLatin1String("</li>"), at);
        }, ms);
    }
    QString says()
    {
        s.readLog();
        return b.live() + QLatin1Char('\n') + s.log;
    }
};

static QMap<QString, QByteArray> bytesOf(const QString &folder)
{
    QMap<QString, QByteArray> m;
    for (const QString &f : filesOf(folder))
        m.insert(f, readAll(folder + QLatin1Char('/') + f));
    return m;
}
static QStringList passagesOf(const QString &folder) { return filesOf(folder).filter(QRegularExpression(QS("^tooldata/old-passages/.*\\.json$"))); }

// a project with keys of its own on the server, open in this program's window, with old backups, a snapshot, and a file that was kept aside
struct Served {
    Nas n;
    QString folder, backups, uuid, doc;
    std::unique_ptr<Here> pc;
    // alone: what happens to it before it is shared
    explicit Served(const QString &tmp, const std::function<void(Served &)> &alone = {}) : n(tmp), backups(tmp + QS("/backups"))
    {
        QString err;
        AppSettings::instance().backupDir = backups;
        QDir().mkpath(backups);
        check(n.start(), QS("the server runs"), [&] { return n.s.log; });
        const Made m = makeProject(tmp + QS("/mine"), QS("My Novel"));
        folder = m.folder;
        doc = m.ch1;
        const pk::Created made = pk::create(QS("K7T2M"), QS("My Novel"));
        check(made.ok && pk::writeFiles(folder, made.files, &err) && crypto::encryptFolder(folder, made.recipients, {}, &err, made.set), QS("a project with keys of its own"), err);
        const QString file = folder + QS("/My Novel.qbx");
        pc = std::make_unique<Here>(tmp, QS("Desk"));
        check(letIn(n.b, n.s, pc->dev, &err) && n.lock({pc->dev.id->deviceId()}) && n.isOpen() && waitFor([&] { return pc->dev.svc->vaultOf(pc->dev.serverId()).open; }), QS("the PC is let in at the server"), [&] { return err + n.says(); });
        check(pc->w->openProject(file), QS("the project is open in the window"));
        Project *p = pc->w->project();
        const auto write = [&](const QString &text) {
            QTextCursor c(p->docs()->text(doc));
            c.select(QTextCursor::Document);
            c.insertText(text);
            p->docs()->recount(doc);
            p->save(&err);
        };
        for (int i = 0; i < 3; ++i) {
            write(QS("The lighthouse keeper counted the ships. Only the backup of day %1 has this.").arg(i));
            QString zip;
            check(backup::backupProject(p, backups, 0, &zip, &err), QS("(a backup)"), err);
            QString name = QFileInfo(zip).fileName();
            name.replace(QRegularExpression(QS("\\d{4}-\\d{2}-\\d{2} \\d{2}-\\d{2}-\\d{2}( \\(\\d+\\))?")), QDateTime::currentDateTime().addDays(-400 + i).toString(QS("yyyy-MM-dd HH-mm-ss")));
            QFile::rename(zip, backups + QLatin1Char('/') + name);
        }
        write(QS("The lighthouse keeper counted the ships. Only the snapshot has this."));
        snapshots::take(p, doc, QS("Saved"), &err);
        write(QS("The lighthouse keeper counted the ships, and one was missing."));
        QDir().mkpath(folder + QS("/settings/conflicts"));
        check(safesave::writeFile(folder + QS("/settings/conflicts/content-%1-notes (other version 2026-12-01 10-00-00).md").arg(doc), "Only what was kept aside has this.", &err), QS("(a file that was kept aside)"), err);
        if (alone)
            alone(*this);
        pc->menu("lsPutOnServer")->trigger();
        auto *d = top<livesync::PutOnServerDialog>("putOnServerDialog");
        click(d, "putButton");
        check(d && waitFor([&] { return says(d, "putState").startsWith(QLatin1String("Done.")); }, 60000) && n.hosts(QS("My Novel")), QS("it goes on the server"), [&] { return says(d, "putState") + n.says(); });
        if (d)
            d->close();
        check(waitFor([&] { return pc->w->project() && pc->w->project()->isFollower() && !pc->w->project()->follower()->isReadOnly(); }, 30000), QS("the window goes on with it as one device among others"));
        pause(1500);
        QDirIterator it(n.s.data + QS("/encrypted/projects"), QDir::Dirs | QDir::NoDotAndDotDot);
        uuid = it.hasNext() ? (it.next(), it.fileName()) : QString();
    }
    QStringList zips() const { return QDir(backups).entryList({QS("*.zip")}, QDir::Files); }
};

static clean_::Wanted everything(const Project *p, const check_::Result &r)
{
    clean_::Wanted w;
    w.areas = clean_::areasThatMayGo(p);
    w.snapshots = clean_::Wanted::None;
    for (const check_::Copy &c : r.copies)
        if (c.backup)
            w.backups << c.path;
    return w;
}

static void served(const QString &tmp)
{
    std::printf("== a project on the server, open here\n");
    Served x(tmp);
    Project *p = x.pc->w->project();
    if (!p)
        return;
    const QStringList before = x.zips();
    ProjectCheckDialog d(p, x.backups, x.pc->w, [&] { x.pc->w->manualSave(); });
    d.show();
    check(d.run(), QS("the look goes through"), says(&d, "checkSaid"));
    d.showCleanups();
    const clean_::Wanted w = everything(p, d.result());
    const QMap<QString, QByteArray> was = bytesOf(x.folder);
    // what goes with it, by the buttons as well
    in<QPushButton>(&d, "checkBack")->click();
    click(&d, "checkCleanUp");
    pause(100);
    shot(&d, QS("1-choose"));
    check(says(&d, "cleanHead").contains(QLatin1String("The project is shared")) && !shows(&d, "cleanSnapshots") && says(&d, "cleanNot").isEmpty(), QS("the page says that texts, pictures, and snapshots stay, and does not offer the snapshots"), says(&d, "cleanNot"));
    const clean_::Outcome out = d.cleanUp(w);
    shot(&d, QS("2-done"));
    const QMap<QString, QByteArray> now = bytesOf(x.folder);
    check(out.ok, QS("the cleanup goes through while the project is shared"), out.error);
    check(std::none_of(before.begin(), before.end(), [&](const QString &z) { return x.zips().contains(z); }) && x.zips().size() == 1, QS("... the old backups are put aside, the new one is there"), x.zips().join(QLatin1Char(' ')));
    QStringList touched;
    for (auto it = was.cbegin(); it != was.cend(); ++it)
        if ((it.key().startsWith(QLatin1String("content/")) || it.key().startsWith(QLatin1String("snapshots/"))) && now.value(it.key()) != it.value())
            touched << it.key();
    check(touched.isEmpty() && now.keys().filter(QS("settings/conflicts/")).isEmpty(), QS("... every text, picture, and snapshot is as it was; what was kept aside here is gone from the folder"), touched.join(QLatin1Char(' ')));
    // the collection, everywhere
    const QStringList mine = passagesOf(x.folder);
    QSet<QString> has;
    for (const check_::Finding &f : out.after.kept)
        for (const check_::Passage &q : f.passages)
            for (const QString &s : q.sentences)
                has << s.trimmed();
    check(!mine.isEmpty() && has.contains(QS("Only the backup of day 0 has this.")) && has.contains(QS("Only what was kept aside has this.")), QS("the collection has what stood only in the old copies"), QStringList(has.values()).join(QLatin1Char('|')));
    const QString there = x.n.copy(x.uuid);
    check(!there.isEmpty() && passagesOf(there) == mine && std::all_of(mine.begin(), mine.end(), [&](const QString &f) { return readAll(there + QLatin1Char('/') + f) == now.value(f); }), QS("... and it lies on the server, byte for byte"), passagesOf(there).join(QLatin1Char(' ')));
    check(!mine.isEmpty() && !now.value(mine.first()).contains("Only the backup"), QS("... encrypted"));
    const clean_::Report back = d.undo(out.first);
    const QMap<QString, QByteArray> end = bytesOf(x.folder);
    check(back.ok && std::all_of(before.begin(), before.end(), [&](const QString &z) { return x.zips().contains(z); }) && end.keys().filter(QS("settings/conflicts/")) == was.keys().filter(QS("settings/conflicts/")), QS("Undo the Cleanup... brings the backups and the file back"), back.error + back.left.join(QLatin1Char('\n')));
    // once more, and for good
    check(d.run(), QS("(a second look)"), says(&d, "checkSaid"));
    const clean_::Outcome again = d.cleanUp(everything(p, d.result()));
    check(again.ok && passagesOf(x.folder).size() == mine.size(), QS("a second cleanup finds everything in the collection already"), again.error);
    const clean_::Outcome gone = d.deleteForGood(again.first);
    check(gone.ok && x.zips().size() >= 1, QS("... and deletes for good what it put aside"), gone.error);
    d.close();
}

static void away(const QString &tmp)
{
    std::printf("== the server is out of reach\n");
    Served x(tmp);
    Project *p = x.pc->w->project();
    if (!p)
        return;
    const QStringList before = x.zips();
    check_::Options o = check_::optionsFor(p, x.backups);
    const check_::Result r = check_::look(o);
    const clean_::Wanted w = everything(p, r);
    x.n.s.killIt(); // (a power failure of the NAS; when it is switched off in order, it hands the project back to the PC, which hosts it then)
    clean_::Steps steps;
    steps.wait = [](const std::function<bool()> &there) { return waitFor(there, 6000); };
    const QStringList kept = filesOf(x.folder).filter(QS("settings/conflicts/"));
    const clean_::Outcome soon = clean_::cleanUp(p, o, r, w, steps); // (the program may not know yet that it is gone)
    QStringList now = x.zips();
    check(!soon.ok && !soon.error.isEmpty() && soon.first.isEmpty() && std::all_of(before.begin(), before.end(), [&](const QString &z) { return now.contains(z); }) && filesOf(x.folder).filter(QS("settings/conflicts/")) == kept,
          QS("the server has just gone: nothing is put aside, and the program says why"), soon.error);
    std::printf("      %s\n", qPrintable(soon.error));
    pause(8000);
    const clean_::Outcome later = clean_::cleanUp(p, o, r, w, steps);
    now = x.zips();
    check(!later.ok && later.first.isEmpty() && std::all_of(before.begin(), before.end(), [&](const QString &z) { return now.contains(z); }), QS("... nor a while later"), later.error);
    std::printf("      %s\n", qPrintable(later.error));
    check(x.n.start() && x.n.isOpen(60000), QS("the server is there again"), [&] { return x.n.says(); });
    check(waitFor([&] { return p->isFollower() && !p->follower()->isReadOnly() && !passagesOf(x.n.copy(x.uuid)).isEmpty(); }, 90000), QS("... and has the collection now"), [&] { return x.n.says(); });
    const check_::Result again = check_::look(o);
    const clean_::Outcome out = clean_::cleanUp(p, o, again, everything(p, again), steps);
    check(out.ok, QS("... then the cleanup goes through"), out.error);
}

// The server is switched off in order: it hands the project back to the PC, which hosts it from then on. The cleanup goes on with that
static void handed(const QString &tmp)
{
    std::printf("== the server is switched off in order\n");
    Served x(tmp);
    Project *p = x.pc->w->project();
    if (!p)
        return;
    check(!x.pc->dev.svc->isHosting(x.uuid), QS("(the server hosts it)"));
    x.n.s.stop();
    check(waitFor([&] { return x.pc->dev.svc->isHosting(x.uuid) && p->follower() && p->follower()->isWithHost(); }, 60000), QS("the PC hosts the project again"));
    check_::Options o = check_::optionsFor(p, x.backups);
    const check_::Result r = check_::look(o);
    const clean_::Outcome out = clean_::cleanUp(p, o, r, everything(p, r));
    check(out.ok && !passagesOf(x.folder).isEmpty(), QS("... and is the place that the collection has to reach: the cleanup goes through"), out.error);
    check(x.n.start() && x.n.isOpen(60000) && waitFor([&] { return passagesOf(x.n.copy(x.uuid)) == passagesOf(x.folder); }, 90000), QS("the server is there again, and gets the collection"), [&] { return x.n.says(); });
}

// Cleaned up alone, put on the server afterward, and then undone: what all devices have in common does not turn up here behind the host's back
static void sharedSince(const QString &tmp)
{
    std::printf("== cleaned up before it was shared\n");
    clean_::Outcome out;
    Served x(tmp, [&](Served &s) {
        Project *p = s.pc->w->project();
        QString err;
        QDir().mkpath(s.folder + QS("/content/%1/images").arg(s.doc));
        check(safesave::writeFile(s.folder + QS("/content/%1/images/unused.png").arg(s.doc), "\x89PNG\r\n\x1a\nabc", &err), QS("(a picture that no text shows)"), err);
        const check_::Options o = check_::optionsFor(p, s.backups);
        const check_::Result r = check_::look(o);
        out = clean_::cleanUp(p, o, r, everything(p, r));
        check(out.ok && filesOf(s.folder).filter(QRegularExpression(QS("^snapshots/.*\\.(md|rtf)$"))).isEmpty(), QS("a cleanup while the project belongs to this device alone: the snapshot goes, too"), out.error);
    });
    Project *p = x.pc->w->project();
    if (!p || !out.ok)
        return;
    const auto common = [](const QString &folder) {
        QMap<QString, QByteArray> m = bytesOf(folder);
        for (auto it = m.begin(); it != m.end();)
            it = it.key().startsWith(QLatin1String("content/")) || it.key().startsWith(QLatin1String("snapshots/")) ? std::next(it) : m.erase(it);
        return m;
    };
    const QString there = x.n.copy(x.uuid);
    const QMap<QString, QByteArray> was = common(x.folder);
    check(!was.isEmpty() && common(there) == was, QS("(the server has the same texts)"), QStringList(common(there).keys()).join(QLatin1Char(' ')));
    const int waits = clean_::waitsForSharing(p, out.first);
    ProjectCheckDialog d(p, x.backups, x.pc->w, [&] { x.pc->w->manualSave(); });
    d.show();
    d.showCleanups();
    pause(200);
    shot(&d, QS("3-shared-since"));
    check(waits == 2 && says(&d, "cleanWhat").contains(QLatin1String("The project is shared now")) && in<QPushButton>(&d, "cleanUndo")->isEnabled(), QS("the window says that two files stay aside"), QString::number(waits) + says(&d, "cleanWhat"));
    const clean_::Report half = d.undo(out.first);
    pause(200);
    shot(&d, QS("4-undone"));
    check(half.ok && half.waiting == waits && x.zips().size() == 4 && says(&d, "cleanReport").contains(QLatin1String("The project is shared now")), QS("Undo the Cleanup... brings the backups back, and says what stays aside"), half.error + half.left.join(QLatin1Char('\n')) + says(&d, "cleanReport"));
    check(!in<QPushButton>(&d, "cleanUndo")->isEnabled(), QS("... and has nothing more to do as long as the project is shared"));
    d.close();
    pause(3000);
    check(common(x.folder) == was && common(there) == was, QS("... nothing turned up among the files of all devices, neither here nor on the server"));
    // and everybody goes on writing
    QTextCursor c(p->docs()->text(x.doc));
    c.movePosition(QTextCursor::End);
    c.insertText(QS(" The fog came later."));
    x.pc->w->manualSave();
    const QString text = QDir(x.folder).relativeFilePath(p->docs()->textPath(x.doc));
    check(waitFor([&] { return readAll(there + QLatin1Char('/') + text) != was.value(text) && readAll(there + QLatin1Char('/') + text) == readAll(x.folder + QLatin1Char('/') + text); }, 30000), QS("... and what is written afterward reaches the server"), [&] { return x.n.says(); });
}

int main(int argc, char **argv)
{
    QTemporaryDir home;
    const bool far = qEnvironmentVariableIsSet("QB_TEST_DEVICE");
    if (!far) {
        qputenv("XDG_CONFIG_HOME", (home.path() + QLatin1String("/config")).toUtf8());
        qputenv("XDG_DATA_HOME", (home.path() + QLatin1String("/data")).toUtf8());
        qputenv("HOME", home.path().toUtf8());
        qputenv("QB_TEST_KEYSTORE", (QLatin1String("file:") + home.path() + QLatin1String("/store")).toUtf8());
    }
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_NO_DIALOGS", "1");
    if (!qEnvironmentVariableIsSet("QT_QPA_PLATFORM"))
        qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    if (far)
        return keyDeviceMain();
    QApplication::setStyle(QStyleFactory::create(QS("Fusion")));
    AppSettings::instance().load();
    AppSettings::instance().backupOnClose = AppSettings::instance().backupOnOpen = AppSettings::instance().backupOnManualSave = false;
    outDir = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QDir::currentPath() + QLatin1String("/shots");
    QDir().mkpath(outDir);
    if (!crypto::available() || !net::DeviceIdentity::available() || !net::TlsLink::available()) {
        std::printf("this build has no encryption\n0 failure(s)\n");
        return 0;
    }
    const QStringList parts = qEnvironmentVariable("QB_V0114L_PART").split(QLatin1Char(','), Qt::SkipEmptyParts);
    const QList<QPair<QString, void (*)(const QString &)>> all{{QS("served"), served}, {QS("away"), away}, {QS("handed"), handed}, {QS("sharedSince"), sharedSince}};
    for (const auto &[name, run] : all)
        if (parts.isEmpty() || parts.contains(name)) {
            QTemporaryDir tmp;
            run(tmp.path());
        }
    std::printf("%d checks passed\n%d failure(s)\n", passes, failures); // (tools/run-all-tests.sh reads the last line)
    return failures ? 1 : 0;
}
