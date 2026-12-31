// The random test of Live Sync (0.111.0; suite "lsr"). One process holds two to five devices, each with the program's real
// collab::Service, a window's real project (ServiceClient, Project::open with the follower, the gate and the capture) and a folder of its
// own; a list of steps made from a number (the seed) is done on them: writing, new items, moves, deletions, mind maps, objects,
// snapshots, cut connections, sleep, programs that end or are killed in the middle of a save, wrong clocks, folders put back from an
// old copy, full disks. Then every device is connected again and left alone until nothing changes any more, and these rules must hold:
//
//   A  no word is lost: every marker word that was written, and not taken out again by its own writer, is somewhere the writer can find
//      it: in a document, a title, a mind map, an object, a snapshot, a kept version or a recovery draft
//   K  ... and what is kept is shown: a word in a draft that the program lists but whose content it cannot show (today: a title, a label,
//      a mind map, the second text of a change) is kept, but not found. Told and counted; it fails only in the mode "new".
//   B  all devices hold the same project
//   C  no conflict (and no draft) without a cause: only when two devices changed the same document without knowing of each other
//   D  the project opens, no item is there twice, none is lost, every document's folder belongs to an item
//   E  nothing hangs: everything comes to rest in time
//   T  (in the mode "new") a writer who types into a document is answered: within 12 s the text takes the keys, or the program says who
//      writes there. An editor that gets no answer lets the keys go then, and they never come into the text.
//
// Time, chance, network and disk are simulated (lsprobe_sim.h), so an hour of a device's life takes a second and the same seed makes
// the same run.
//
//   ./qb_lsr_tests /tmp/shots                                       the suite: a few fixed seeds, and planted faults the rules must see
//   ./qb_lsr_tests --seed 17 --steps 60 --devices 3                 one run; a failing one is shortened by itself (--no-shorten: not)
//   ./qb_lsr_tests --seed 17 --steps 60 --devices 3 --only 4,9,31   only these steps of it (what the shortening prints)
//   ./qb_lsr_tests --known                                          the faults this test found in 0.110: which of them are still there
//   ./qb_lsr_tests --seconds 600 [--from 1000] [--jobs 3]           seeds one after the other for so long
//   ... --mode today | new     what the devices may do: "today" (0.110: a text needs the document's lock) or "new" (0.111: every device
//                              may write at any time, and rule C counts). --verbose: what happens, with the simulated time.
//   --without "kill,disk,copy"   leaves out the steps whose names contain one of these words
//   --no-announce   the network does not show the devices to each other (no multicast): they know only the addresses they remember
//   --late 137   the steps begin 137 ms later: the same steps, but the program's timers stand elsewhere
//   --replay 2   a device that missed more than 2 changes compares the files (500 in the program); random runs with an odd seed set it by themselves
//   --kind "A text: nowhere"   shortens to this kind of fault (as the table of a long run names them), not to the first one
//   --keep DIR   leaves the run's folders in DIR
#include "core/BinderItem.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/MindMap.h"
#include "core/Objects.h"
#include "core/Project.h"
#include "core/Snapshots.h"
#include "core/collab/Authority.h"
#include "core/collab/ClientSession.h"
#include "core/collab/Manifest.h"
#include "core/collab/OpApply.h"
#include "core/collab/Outbox.h"
#include "core/collab/PathClass.h"
#include "core/collab/Registry.h"
#include "core/collab/Service.h"
#include "core/collab/ServiceClient.h"
#include "core/collab/TakeIn.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/MemLink.h"
#include "core/collab/net/PeerStore.h"
#include "core/collab/net/TlsLink.h"
#include "core/collab/proto/Messages.h"
#include "core/crypto/KeyStore.h"
#include "lsprobe_sim.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QMap>
#include <QProcess>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTemporaryDir>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>

using namespace qb;
using namespace qb::collab;

namespace probe {

enum class Mode { Today, New };

constexpr quint16 kPort = 28610;     // of every device, at its own address
constexpr qint64 kSaveSoon = 13000;  // the program saves at the latest 10 s after a change; what is younger may go with a crash
constexpr qint64 kRestLimit = 20 * 60 * 1000; // so long the devices have at the end to come to rest
constexpr qint64 kRestFor = 100 * 1000;       // so long nothing may change then (the hosting is handed back after 60 s)

static bool g_verbose = false;
static int g_replayMost = 0;
static void say(const QString &text)
{
    if (!g_verbose)
        return;
    std::printf("  %8.2f s  %s\n", double(sim::nowMs()) / 1000.0, qPrintable(text));
    std::fflush(stdout);
}

// ---------------------------------------------------------------- the words

// what a marker word was written into
enum class Kind { Text, Notes, Title, Label, Board, Object, Snapshot };
static const char *nameOf(Kind k)
{
    static const char *const n[] = {"text", "notes", "title", "label", "mind map", "object", "snapshot title"};
    return n[int(k)];
}

struct Word {
    QString text;        // "mk0017x"
    Kind kind = Kind::Text;
    int device = 0;
    QString item;        // the document ("" for a label or an object)
    QString place;       // kind and item: what two devices can both change
    int step = 0;
    qint64 at = 0;       // the simulated time
    qint64 awake = 0;    // ... of the device, without its sleep
    QSet<int> knew;      // the words of the same place its writer had before him, and what their writers had
    bool behind = false; // the window had not taken in the newest changes: what it had then counts as not seen
    bool removed = false; // taken out again by its writer (or, a title, replaced by somebody who saw it)
    QString excused;     // why it may be gone all the same ("" = it may not)
};

// ---------------------------------------------------------------- the steps

enum class Do {
    Write, WriteNotes, Rename, NewItem, Move, Trash, Delete, Setting, Board, Object, Snapshot, // the writer
    Ask, TakeOver, HandOver, Backup,                                                           // ... with Live Sync
    CutClosed, CutSilent, Join, Isolate, JoinAll, Sleep, Wake,                                 // the network
    End, Start, KillNow, KillSoon, Calendar, TakeCopy, PutBack, DiskFull, DiskFine,            // the devices
    Wait, Solve,
    Count
};
struct StepKind {
    Do what;
    const char *name;
    int weight;
};
static const StepKind kSteps[] = {
    {Do::Write, "write", 34},        {Do::WriteNotes, "write notes", 6}, {Do::Rename, "rename", 5},       {Do::NewItem, "new item", 7},
    {Do::Move, "move", 7},           {Do::Trash, "to the trash", 4},     {Do::Delete, "delete for good", 2}, {Do::Setting, "new label", 3},
    {Do::Board, "mind map", 3},      {Do::Object, "new object", 3},      {Do::Snapshot, "snapshot", 3},   {Do::Ask, "ask to edit", 2},
    {Do::TakeOver, "take over", 2},  {Do::HandOver, "hand over the hosting", 2}, {Do::Backup, "backup", 1},
    {Do::CutClosed, "cut", 6},       {Do::CutSilent, "cut without a word", 4}, {Do::Join, "join", 10},     {Do::Isolate, "cut off from all", 3},
    {Do::JoinAll, "join all", 3},    {Do::Sleep, "sleep", 2},            {Do::Wake, "wake", 4},           {Do::End, "end", 3},
    {Do::Start, "start", 5},         {Do::KillNow, "kill", 2},           {Do::KillSoon, "kill in the middle", 4},
    {Do::Calendar, "wrong date", 2}, {Do::TakeCopy, "copy the folder", 2}, {Do::PutBack, "put the copy back", 2},
    {Do::DiskFull, "disk full", 2},  {Do::DiskFine, "disk fine", 3},     {Do::Wait, "wait", 8},           {Do::Solve, "solve a conflict", 4},
};

struct Step {
    int n = 0;
    Do what = Do::Wait;
    int device = 0, other = 0;
    quint32 r1 = 0, r2 = 0, r3 = 0;
    int pace = 0; // the time after it (ms)
};

class Dice {
public:
    explicit Dice(quint64 seed) : s(seed)
    {
        // (mixed well: seeds that follow each other must not give lists that follow each other)
        for (int i = 0; i < 3; ++i)
            s = ((s ^ (s >> 29)) + 0x632be59bd9b4e019ULL) * 0xff51afd7ed558ccdULL;
    }
    quint32 next()
    {
        s += 0x9e3779b97f4a7c15ULL;
        quint64 z = s;
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
        return quint32((z ^ (z >> 31)) >> 32);
    }
    int below(int n) { return int(next() % quint32(qMax(1, n))); }

private:
    quint64 s;
};

static QList<Step> stepsOf(quint64 seed, int count, int devices)
{
    Dice dice(seed);
    int all = 0;
    for (const StepKind &k : kSteps)
        all += k.weight;
    QList<Step> steps;
    int lastDevice = 0;
    for (int i = 0; i < count; ++i) {
        Step s;
        s.n = i + 1;
        int w = dice.below(all);
        for (const StepKind &k : kSteps) {
            if (w < k.weight) {
                s.what = k.what;
                break;
            }
            w -= k.weight;
        }
        // (often the same device again: a writer stays at one device for a while)
        s.device = dice.below(100) < 35 ? lastDevice : dice.below(devices);
        lastDevice = s.device;
        s.other = (s.device + 1 + dice.below(devices - 1)) % devices;
        s.r1 = dice.next();
        s.r2 = dice.next();
        s.r3 = dice.next();
        static const int paces[] = {0, 0, 20, 100, 700, 1500, 3000, 6000, 12000};
        s.pace = paces[dice.below(9)];
        steps << s;
    }
    return steps;
}

static QString nameOf(Do what)
{
    for (const StepKind &k : kSteps)
        if (k.what == what)
            return QLatin1String(k.name);
    return QString();
}
// the steps of a run: all, or without some kinds, or only some numbers
static QList<Step> chosen(QList<Step> steps, const QString &without, const QList<int> &only)
{
    const QStringList out = without.split(QLatin1Char(','), Qt::SkipEmptyParts);
    steps.removeIf([&](const Step &s) {
        if (!only.isEmpty() && !only.contains(s.n))
            return true;
        const QString n = nameOf(s.what);
        return std::any_of(out.begin(), out.end(), [&](const QString &o) { return n.contains(o); });
    });
    return steps;
}

static const char *const kNames[] = {"Desk", "Laptop", "Tablet", "Phone", "Studio"};

static QString lineOf(const Step &s)
{
    QString t = QStringLiteral("%1  %2: %3").arg(s.n, 3).arg(QLatin1String(kNames[s.device]), nameOf(s.what));
    switch (s.what) {
    case Do::CutClosed: case Do::CutSilent: case Do::Join: case Do::HandOver: t += QStringLiteral(" (%1)").arg(QLatin1String(kNames[s.other])); break;
    case Do::KillSoon: t += QStringLiteral(" (at change %1 of the disk)").arg(1 + s.r1 % 60); break;
    default: break;
    }
    return t + QStringLiteral("   then %1 s").arg(double(s.pace) / 1000.0);
}

// ---------------------------------------------------------------- a device's key store: a key of its own that is the same in every run

class Keys : public crypto::KeyStore {
public:
    Keys(const QString &folder, int device) : m_folder(folder), m_device(device) {}
    QString name() const override { return QStringLiteral("test"); }
    Status write(const QString &entry, const QByteArray &secret, QString *) override
    {
        QDir().mkpath(m_folder);
        QFile f(fileOf(entry));
        return f.open(QIODevice::WriteOnly) && f.write(secret) == secret.size() ? Status::Ok : Status::Failed;
    }
    Status read(const QString &entry, QByteArray *secret, QString *) override
    {
        QFile f(fileOf(entry));
        if (f.open(QIODevice::ReadOnly)) {
            *secret = f.readAll();
            return Status::Ok;
        }
        if (entry != net::DeviceIdentity::keyEntry())
            return Status::NotFound;
        // (an EC key in PKCS #8 made from the device's number: it protects nothing but this test's folders)
        const QByteArray number = QCryptographicHash::hash(QByteArrayLiteral("lsr device ") + QByteArray::number(m_device), QCryptographicHash::Sha256);
        *secret = (QByteArray::fromHex("3041020100301306072a8648ce3d020106082a8648ce3d030107042730250201010420") + number).toBase64();
        return Status::Ok;
    }
    Status remove(const QString &entry, QString *) override { return QFile::remove(fileOf(entry)) ? Status::Ok : Status::NotFound; }

private:
    QString fileOf(const QString &entry) const { return m_folder + QLatin1Char('/') + QString::fromLatin1(entry.toUtf8().toHex()); }
    QString m_folder;
    int m_device;
};

// ---------------------------------------------------------------- a window

// What the program's window does for a shared project (LiveSyncGlue in src/ui/MainWindowLiveSync.cpp and CoOpWindow), without the
// widgets: the edits go the real way (project, gate, capture, change sets, the service).
class Window : public QObject {
public:
    explicit Window(Service *svc) : m_svc(svc) {}
    ~Window() override
    {
        if (!m_folder.isEmpty())
            snapshots::setRemoteJobs(m_folder, nullptr);
        project.reset(); // (before the client, whose follower it uses)
    }

    ServiceClient *client = nullptr;
    std::unique_ptr<Project> project;
    QHash<QString, std::shared_ptr<mindmap::Board>> boards;
    bool wantsReopen = false, sharingEnded = false, ended = false;
    QStringList troubles;
    std::function<void(const QString &)> noAnswer; // (rule T: a document that was asked for)

    bool open(const QString &folder, QString *error)
    {
        net::MemLink::Pair pr = net::MemLink::createPair(QByteArray(32, 'w'), QByteArray(32, 's'), nullptr);
        m_svc->attachWindow(pr.a);
        client = new ServiceClient(pr.b, this);
        const ServiceClient::Attached a = client->attach(folder, true);
        if (!a.ok) {
            *error = QStringLiteral("%1 %2").arg(a.code, a.text);
            return false;
        }
        project = Project::open(folder, error, client->follower());
        if (!project)
            return false;
        m_folder = folder;
        begin();
        return true;
    }

    // a change of a document's text or notes: at once with its lock, else when the lock comes (the editor holds the keys for 12 s)
    void edit(const QString &doc, bool needsLock, const std::function<void()> &change)
    {
        const QString r = QStringLiteral("doc:") + doc;
        if (!needsLock || client->holds(r)) {
            change();
            m_lastEdit.insert(doc, sim::nowMs());
            return;
        }
        m_waiting[doc] << Waiting{change, sim::nowMs()};
        if (!m_asked.contains(doc)) {
            m_asked.insert(doc);
            client->lock({r});
        }
    }

    // MainWindow::closeProject: false when the project cannot be saved (the program asks then, and a careful writer keeps it open)
    bool close(QString *error)
    {
        if (ended)
            return true;
        do {
            if (!project->save(error) || !client->handOver(error))
                return false;
        } while (project->hasUnsavedChanges());
        ended = true;
        m_tick.stop();
        snapshots::setRemoteJobs(m_folder, nullptr);
        client->stopFollowing();
        client->follower()->capture().flush();
        client->sendCaptured();
        client->flush(5000);
        if (!client->follower()->mine().isEmpty()) {
            client->unlock(client->follower()->mine());
            const qint64 until = sim::nowMs() + 5000;
            while (!client->follower()->mine().isEmpty() && sim::nowMs() < until && client->linkAlive()) {
                QEventLoop l;
                QTimer::singleShot(10, &l, &QEventLoop::quit);
                l.exec();
            }
        }
        client->detach();
        return true;
    }
    // nothing on its way to the service
    bool quiet() const { return !client->busy() && !project->hasUnsavedChanges(); }

private:
    struct Waiting {
        std::function<void()> change;
        qint64 since;
    };
    class Jobs : public snapshots::RemoteJobs {
    public:
        explicit Jobs(ServiceClient *c) : m_c(c) {}
        bool take(const QString &doc, const QString &title, QString *error) override { return run({{"op", "take"}, {"doc", doc}, {"title", title}}, error); }
        bool setTitle(const QString &doc, const QString &file, const QString &title, QString *error) override
        {
            return run({{"op", "rename"}, {"doc", doc}, {"file", file}, {"title", title}}, error);
        }
        bool remove(const QString &doc, const QString &file, QString *error) override { return run({{"op", "delete"}, {"doc", doc}, {"file", file}}, error); }
        bool rollBack(const QString &doc, const QString &file, bool allowEmpty, QString *error) override
        {
            return run({{"op", "rollBack"}, {"doc", doc}, {"file", file}, {"allowEmpty", allowEmpty}}, error);
        }

    private:
        bool run(const QJsonObject &body, QString *error)
        {
            QString code, text;
            if (m_c && m_c->snapshotJob(body, &code, &text))
                return true;
            if (error)
                *error = code + QLatin1Char(' ') + text;
            return false;
        }
        QPointer<ServiceClient> m_c;
    };

    void begin()
    {
        client->follow();
        connect(client, &ServiceClient::eventApplied, this,
                [this](qint64, const QString &, const QString &, bool own, const QJsonArray &ops, const QStringList &paths, const QJsonObject &) { onEvent(own, ops, paths); });
        connect(client, &ServiceClient::lockGranted, this, [this](const QString &r) { onLock(r, true); });
        connect(client, &ServiceClient::lockDenied, this, [this](const QString &r, const QString &, const QString &) { onLock(r, false); });
        connect(client, &ServiceClient::lockRevoked, this, [this](const QString &r, const QString &) {
            if (r.startsWith(QLatin1String("doc:")))
                QTimer::singleShot(0, this, [this] {
                    QString err;
                    if (project && !ended)
                        project->save(&err);
                });
        });
        connect(client, &ServiceClient::replicaReplaced, this, [this] { wantsReopen = true; });
        connect(client, &ServiceClient::notRemoved, this, [this](const QStringList &items) {
            if (project && !ended)
                takeBack(project.get(), client, items);
        });
        connect(client, &ServiceClient::sharingEnded, this, [this] { sharingEnded = true; });
        connect(client, &ServiceClient::problem, this, [this](const QString &, const QString &code) { troubles << code; });
        m_jobs = std::make_unique<Jobs>(client);
        snapshots::setRemoteJobs(m_folder, m_jobs.get());
        connect(&m_tick, &QTimer::timeout, this, [this] { tick(); });
        m_tick.start(1000);
    }
    void onLock(const QString &r, bool granted)
    {
        if (!r.startsWith(QLatin1String("doc:")))
            return;
        const QString doc = r.mid(4);
        m_asked.remove(doc);
        const QList<Waiting> l = m_waiting.take(doc);
        if (ended)
            return; // (keys that waited for the lock when the window closed were never shown: no words)
        if (granted)
            m_lastEdit.insert(doc, sim::nowMs());
        if (granted)
            for (const Waiting &w : l)
                if (sim::nowMs() - w.since < 12000)
                    w.change();
    }
    void tick()
    {
        if (ended || !project)
            return;
        const qint64 before = std::exchange(m_ticked, sim::nowMs());
        if (sim::nowMs() - before > 1500)
            m_slept = sim::nowMs(); // (the device slept, or its program was busy: what was typed just before is no matter of the connection)
        for (auto it = m_waiting.begin(); it != m_waiting.end();) {
            if (sim::nowMs() - it->first().since >= 12000) {
                if (noAnswer && !wantsReopen && !sharingEnded && !client->readOnly() && m_slept < it->first().since)
                    noAnswer(it.key());
                m_asked.remove(it.key());
                it = m_waiting.erase(it);
            } else {
                ++it;
            }
        }
        // the lock goes 5 s after the last change, once the host has the text (CoOpWindow::tick)
        for (const QString &r : client->follower()->mine()) {
            const QString doc = r.mid(4);
            if (!r.startsWith(QLatin1String("doc:")) || sim::nowMs() - m_lastEdit.value(doc) < 5000)
                continue;
            if (!m_releasing.contains(doc)) {
                QString err;
                if (project->save(&err)) {
                    client->sendCaptured();
                    m_releasing.insert(doc);
                }
            } else if (!client->busy()) {
                client->unlock({r});
                m_releasing.remove(doc);
            }
        }
        for (const QString &doc : m_releasing.values())
            if (sim::nowMs() - m_lastEdit.value(doc) < 5000)
                m_releasing.remove(doc);
    }
    void onEvent(bool own, const QJsonArray &opsJson, const QStringList &paths)
    {
        Project *p = project.get();
        if (!p || ended)
            return;
        TakeInHooks hooks;
        hooks.readMindMap = [this](const QString &id) { boards.remove(id); }; // (read again when it is opened next)
        const TakenIn taken = takeIn(p, client, own, opsJson, paths, hooks);
        if (!taken.problem.isEmpty())
            troubles << QStringLiteral("a change of another device could not be taken in: ") + taken.problem;
        if (!taken.notSaved.isEmpty())
            troubles << QStringLiteral("not saved: ") + taken.notSaved;
    }

    Service *m_svc;
    QString m_folder;
    std::unique_ptr<Jobs> m_jobs;
    QHash<QString, QList<Waiting>> m_waiting;
    QSet<QString> m_asked, m_releasing;
    qint64 m_ticked = 0, m_slept = 0;
    QHash<QString, qint64> m_lastEdit;
    QTimer m_tick;
};

// ---------------------------------------------------------------- a device

struct Conflict {
    QString id;       // what solve() takes
    QString item;     // the document (or another place both sides changed)
    QString what;     // the file, or the fields
    QStringList versions; // the texts as the writer sees them
    bool mayBoth = false;
};

// What the test does with a device. Everything goes through these functions; the code behind them is today's (0.110).
class Device {
public:
    int index = 0;
    QString name, root, uuid;
    int life = -1;
    std::unique_ptr<net::DeviceIdentity> id;
    std::unique_ptr<Service> svc;
    Window *window = nullptr;
    Mode mode = Mode::Today;
    std::function<void(const QString &)> noAnswer;
    qint64 sleptMs = 0, asleepSince = -1, diskTrouble = -1;
    bool dying = false;      // it is killed at one of its next changes of the disk
    QString copy, copyOf;    // the copy the writer took of the project's folder on this device, and where that folder was
    QString lastWhy;

    ~Device()
    {
        if (life >= 0) {
            const sim::As as(life);
            dropProgram();
        }
    }
    bool runs() const { return life >= 0 && svc; }
    bool awake() const { return runs() && asleepSince < 0; }
    bool open() const { return awake() && window && window->project && !window->ended; }
    qint64 awakeMs() const { return (asleepSince >= 0 ? asleepSince : sim::nowMs()) - sleptMs; }
    Project *project() const { return window ? window->project.get() : nullptr; }

    // ---- the program starts, ends
    bool start()
    {
        life = sim::newLife(index);
        const sim::As as(life);
        Keys keys(root + QLatin1String("/keys"), index);
        QString error;
        id = net::DeviceIdentity::loadOrCreate(root + QLatin1String("/live-sync"), keys, &error);
        if (!id) {
            lastWhy = QStringLiteral("no identity: ") + error;
            return false;
        }
        Service::Config cfg;
        cfg.dir = root + QLatin1String("/live-sync");
        cfg.identity = id.get();
        cfg.deviceName = name;
        cfg.address = QHostAddress(sim::addressOf(index));
        cfg.port = kPort;
        cfg.discovery = false;
        cfg.localSocket = false;
        cfg.backupDir = [dir = root + QLatin1String("/backups")] { return dir; };
        cfg.backupKeep = [] { return 3; };
        cfg.replayMost = g_replayMost;
        svc = std::make_unique<Service>(cfg);
        if (!svc->start(&error)) {
            lastWhy = QStringLiteral("the service did not start: ") + error;
            return false;
        }
        return true;
    }
    // the folder of the shared project on this device ("" = none)
    QString folder() const
    {
        if (!svc)
            return QString();
        RegistryEntry e;
        return svc->registry()->find(uuid, &e) ? e.folder : QString();
    }
    bool openWindow()
    {
        const sim::As as(life);
        window = new Window(svc.get());
        window->noAnswer = noAnswer;
        QString error;
        if (window->open(folder(), &error))
            return true;
        lastWhy = QStringLiteral("the project did not open: ") + error;
        delete window;
        window = nullptr;
        return false;
    }
    bool closeWindow()
    {
        if (!window)
            return true;
        const sim::As as(life);
        QString error;
        const bool closed = window->close(&error);
        if (sim::isDead(life)) {
            lastWhy = QStringLiteral("killed while it closed"); // (World::bury does the rest)
            return false;
        }
        if (!closed) {
            lastWhy = QStringLiteral("the project could not be saved: ") + error;
            return false;
        }
        delete window;
        window = nullptr;
        return true;
    }
    // the writer ends the program; false when the project cannot be saved (it stays open then)
    bool end()
    {
        if (!closeWindow())
            return false;
        const sim::As as(life);
        svc->stop();
        if (sim::isDead(life)) {
            lastWhy = QStringLiteral("killed while it ended");
            return false;
        }
        dropProgram();
        return true;
    }
    // what is left of a program that ended or was killed goes from the memory
    void dropProgram()
    {
        delete window;
        window = nullptr;
        svc.reset();
        id.reset();
        life = -1;
    }

    // ---- writing
    // May the writer type into this document now? Yes (0.111.0: every device may always write); no only while the copy is not complete yet
    // or a copy from 0.110 has not met its host yet, and where another device that can be reached writes in it.
    bool mayType(const QString &doc, bool *needsLock) const
    {
        *needsLock = true;
        return client()->holds(QStringLiteral("doc:") + doc) || !client()->readOnly();
    }
    ServiceClient *client() const { return window ? window->client : nullptr; }

    // ---- what the writer finds besides the project
    QList<Service::DraftEntry> drafts() const { return svc ? svc->drafts(uuid) : QList<Service::DraftEntry>(); }
    // the questions the program shows: two devices changed the same thing apart from each other
    QList<Conflict> conflicts() const
    {
        QList<Conflict> out;
        if (!svc)
            return out;
        const QString folder = this->folder();
        for (const collab::Conflict &q : svc->questions(uuid)) {
            Conflict c;
            c.id = q.id;
            c.item = q.doc;
            c.what = q.path.isEmpty() ? q.names.join(QLatin1Char(' ')) : q.path;
            QByteArray other;
            readOther(folder, q, &other);
            c.versions << QString::fromUtf8(q.path.isEmpty() ? QByteArray() : vault::readOrEmpty(folder + QLatin1Char('/') + q.path)) << QString::fromUtf8(other);
            c.mayBoth = canKeepBoth(q);
            out << c;
        }
        return out;
    }
    // the writer decides (0: what stands, 1: the other version, 2: both); false when it was not taken. The version that was not chosen
    // must stay findable (rule A looks for its words after the decision too).
    bool solve(const Conflict &conflict, int answer)
    {
        QString err;
        if (!window->project->save(&err))
            return false;
        client()->sendCaptured();
        client()->flush(5000);
        const sim::As as(life);
        const AnswerTexts texts{QStringLiteral("The version that was not chosen"), QStringLiteral("The other version")};
        return svc->answerQuestion(uuid, conflict.id, answer == 0 ? Keep::Standing : answer == 1 ? Keep::Other : Keep::Both, texts, &lastWhy);
    }
};

// ---------------------------------------------------------------- looking for words in files

// The text of a file as far as words can be in it: as it is, and what JSON holds as base64 or compressed
static void unfold(const QJsonValue &v, QByteArray *out, int depth)
{
    if (v.isString()) {
        const QByteArray s = v.toString().toUtf8();
        *out += s;
        *out += '\n';
        if (depth < 3 && s.size() >= 16) {
            const auto r = QByteArray::fromBase64Encoding(s, QByteArray::Base64Encoding | QByteArray::AbortOnBase64DecodingErrors);
            if (r) {
                QByteArray d = r.decoded;
                const QJsonDocument in = QJsonDocument::fromJson(d);
                if (!in.isNull())
                    unfold(in.isArray() ? QJsonValue(in.array()) : QJsonValue(in.object()), out, depth + 1);
                *out += d;
                *out += '\n';
            }
        }
    } else if (v.isArray()) {
        for (const QJsonValue &x : v.toArray())
            unfold(x, out, depth);
    } else if (v.isObject()) {
        const QJsonObject o = v.toObject();
        for (auto it = o.begin(); it != o.end(); ++it) {
            *out += it.key().toUtf8() + '\n';
            unfold(it.value(), out, depth);
        }
    }
}
static QByteArray fileWords(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QByteArray();
    const QByteArray raw = f.readAll();
    QByteArray out = raw;
    const QByteArray head = raw.left(64).trimmed();
    if (head.startsWith('{') || head.startsWith('[')) {
        const QJsonDocument d = QJsonDocument::fromJson(raw);
        if (!d.isNull()) {
            unfold(d.isArray() ? QJsonValue(d.array()) : QJsonValue(d.object()), &out, 0);
        } else { // (one JSON object a line)
            for (const QByteArray &line : raw.split('\n')) {
                const QJsonDocument l = QJsonDocument::fromJson(line);
                if (l.isObject())
                    unfold(l.object(), &out, 0);
            }
        }
    }
    return out;
}

struct FileText {
    QString path; // relative to the folder that was read
    QByteArray text;
};
static QList<FileText> readTree(const QString &folder)
{
    QList<FileText> l;
    QStringList files;
    QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext())
        files << it.next();
    files.sort();
    for (const QString &f : files)
        if (!f.endsWith(QLatin1String(".zip")))
            l << FileText{f.mid(folder.size() + 1), fileWords(f)};
    return l;
}
static bool holds(const QList<FileText> &tree, const QByteArray &word)
{
    for (const FileText &f : tree)
        if (f.text.contains(word))
            return true;
    return false;
}

// Is this file (of a device's folder) one where a word counts as saved when the program is killed? The project's own files, snapshots and
// kept versions, drafts, and the changes that wait in the outbox (an entry and its bytes). What a killed save leaves behind besides
// (temporary files, staged ones, bytes without an entry) is no promise to the writer.
static bool counts(const FileText &f, const QString &project, const QList<FileText> &tree)
{
    if (project.isEmpty() || !f.path.startsWith(project + QLatin1Char('/')))
        return false;
    const QString rel = f.path.mid(project.size() + 1);
    if (rel.startsWith(QLatin1String("livesync-local/blobs/"))) {
        const QByteArray hash = QFileInfo(rel).completeBaseName().toLatin1();
        return std::any_of(tree.begin(), tree.end(), [&](const FileText &o) {
            return (o.path.contains(QLatin1String("/livesync-local/outbox/")) || o.path.contains(QLatin1String("/livesync-local/drafts/"))) && o.text.contains(hash);
        });
    }
    if (rel.startsWith(QLatin1String("livesync-local/")) || rel.startsWith(QLatin1String("settings/conflicts/")))
        return !rel.startsWith(QLatin1String("livesync-local/ledger")) && !rel.startsWith(QLatin1String("livesync-local/meeting")); // (what a meeting fetches)
    const PathInfo info = classify(rel);
    return info.replicated() && info.kind != PathKind::Derived;
}

static const QRegularExpression &markers()
{
    static const QRegularExpression re(QStringLiteral("mk(\\d{4})x"));
    return re;
}

// ---------------------------------------------------------------- the world

struct Fault {
    QChar rule;   // A to E; X: the test itself could not go on
    QString what;
};

class World {
public:
    World(const QString &folder, int devices, Mode mode) : m_folder(folder), m_mode(mode)
    {
        for (int i = 0; i < devices; ++i) {
            auto d = std::make_unique<Device>();
            d->index = i;
            d->name = QLatin1String(kNames[i]);
            d->root = folder + QLatin1Char('/') + d->name;
            d->mode = mode;
            if (mode == Mode::New)
                d->noAnswer = [this, name = d->name](const QString &doc) { fault('T', QStringLiteral("%1: who types into %2 gets no answer for 12 s").arg(name, doc)); };
            sim::setRoot(i, d->root);
            m_devices.push_back(std::move(d));
        }
    }
    QList<Fault> faults;
    QHash<QString, int> where;       // rule A: where the words were found, and how many
    int noCause = 0, withCause = 0;  // rule C: drafts and conflicts
    int notShown = 0;                // rule K
    int doneSteps = 0;
    QStringList notes;               // what is told in the result, no fault
    QByteArray at = "the start";     // for the watchdog
    bool announces = true;           // the network shows the paired devices to each other (false: only addresses they remember)

    void fault(QChar rule, const QString &what)
    {
        faults << Fault{rule, what};
        say(QStringLiteral("RULE %1: %2").arg(rule).arg(what));
    }

    // ---- once per number of devices: paired, a project shared and joined by all, everything ended
    bool prepare();
    bool begin(const QString &uuid);
    void wait(qint64 ms) { pass(ms); }
    void run(const QList<Step> &steps, const QString &plant);

private:
    QString m_folder;
    Mode m_mode;
    bool m_wasFull = false; // a disk was full
    bool m_putBack = false; // a folder was replaced by an old copy of it
    QHash<int, QList<qint64>> m_killedAt;  // when a device was killed
    QSet<QString> m_deletedOnce;           // the items that somebody deleted for good (one can come back with another device's change)
    QHash<QString, qint64> m_answeredAt;   // when the question about an item was answered last
    std::vector<std::unique_ptr<Device>> m_devices;
    QList<Word> m_words;
    struct Item {
        QString id;
        int device;
        qint64 awake;
        QString excused;
    };
    QList<Item> m_items;
    QHash<QString, int> m_deviceOf; // the device's id -> its number
    QHash<int, QString> m_projectAt; // the device's folder of the project, kept for the time when its program is gone
    int m_step = 0;

    Device &dev(int i) { return *m_devices[size_t(i)]; }
    int count() const { return int(m_devices.size()); }

    // ---- time
    bool pass(qint64 ms, const std::function<bool()> &until = {});
    void bury(Device &d);
    void afterWork(Device &d);

    // ---- words
    QString newWord(Device &d, Kind kind, const QString &item, const QString &before);
    QSet<int> knownIn(const QString &text) const;
    void excuseLost(Device &d, const QList<FileText> &old, const QString &why, bool youngOnly);

    // ---- steps
    void doStep(const Step &s);
    void write(Device &d, const Step &s, bool notes);
    BinderItem *pickItem(Device &d, quint32 r, bool textOnly);
    void deleteForGood(Device &d, const Step &s);
    void wake(Device &d);
    bool startAll(Device &d);
    void announce();

    // ---- the end
    bool settle();
    QString whyNotSettled();
    void checkWords();
    void checkSame();
    void checkConflicts();
    void checkProject();
    bool inDraft(const QString &id) const;
    void plantFault(const QString &kind);
    QString projectState() const;
};

// (contents-by-title.txt is a list for people, made anew from the project file with every save: no text is in it)
static Manifest manifestOf(const QString &folder)
{
    Manifest m;
    Manifest::scan(folder, QString(), {}, &m);
    m.entries.removeIf([](const ManifestEntry &e) { return e.path == QLatin1String("contents-by-title.txt"); });
    return m;
}
static QString treeHash(const QString &folder) { return manifestOf(folder).stateHash(); }
static QString treeDiff(const QString &a, const QString &b)
{
    const ManifestDiff d = compare(manifestOf(a), manifestOf(b));
    return QStringLiteral("different or only in the first: %1; only in the second: %2").arg(d.fetch.join(QStringLiteral(", ")), d.remove.join(QStringLiteral(", ")));
}

// lets time go by; the dead are buried as soon as nothing of them is on the stack
bool World::pass(qint64 ms, const std::function<bool()> &until)
{
    const qint64 end = sim::nowMs() + ms;
    for (;;) {
        bool reached = false;
        const auto somebody = [&] {
            for (const auto &d : m_devices)
                if ((d->life >= 0 && sim::isDead(d->life)) || (d->open() && d->window->wantsReopen))
                    return true;
            reached = until && until();
            return reached;
        };
        sim::run(qMax<qint64>(0, end - sim::nowMs()), somebody);
        bool again = false;
        for (const auto &d : m_devices) {
            if (d->life >= 0 && sim::isDead(d->life)) {
                bury(*d);
                again = true;
            } else if (d->open() && d->window->wantsReopen) {
                // the folder was made again from the host's files: the window closes the project and opens it anew
                say(QStringLiteral("%1 opens the project anew").arg(d->name));
                d->window->wantsReopen = false;
                if (d->closeWindow())
                    d->openWindow();
                again = true;
            }
        }
        if (reached)
            return true;
        if (sim::nowMs() >= end && !again)
            return false;
    }
}

// a killed device: its disk is what it was at that moment, its program is gone
void World::bury(Device &d)
{
    say(QStringLiteral("%1 was killed").arg(d.name));
    d.dying = false;
    m_killedAt[d.index] << sim::nowMs();
    {
        const sim::As as(d.life);
        d.dropProgram();
    }
    wake(d); // (killed in its sleep: the time of the sleep is no time in which it could save)
    const sim::Free f;
    const QString image = m_folder + QLatin1String("/image-") + d.name;
    sim::removeTree(d.root);
    QDir().rename(image, d.root);
    // the lock files of a program that is gone name a process that does not run any more (here it is this one, which does)
    QDirIterator it(d.root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        if (!path.endsWith(QLatin1String("lock")))
            continue;
        QFile lock(path);
        if (!lock.open(QIODevice::ReadWrite))
            continue;
        QByteArray all = lock.readAll();
        // (its first line only: a short number can stand in the name of the machine, too)
        const QByteArray own = QByteArray::number(QCoreApplication::applicationPid()) + '\n';
        if (all.startsWith(own)) {
            all.replace(0, own.size(), "999999999\n");
            lock.resize(0);
            lock.seek(0);
            lock.write(all);
        }
    }
    excuseLost(d, {}, QStringLiteral("typed just before the program was killed"), true);
}

// Words (and items) of a device that are nowhere any more, for a reason that is no fault of the program: typed a moment before the end, or
// only in the folder that was replaced by an old copy (`old`: what it was before)
void World::excuseLost(Device &d, const QList<FileText> &old, const QString &why, bool youngOnly)
{
    QList<FileText> now;
    for (const auto &x : m_devices) {
        if (x->dying && x->index != d.index) // (it may die before it knows what it has: no copy to count on)
            continue;
        QList<FileText> tree = readTree(x->root);
        // (a file that a program was about to put in its place when it was killed is no copy)
        tree.removeIf([](const FileText &f) { return f.path.endsWith(QLatin1String(".qbstage")); });
        const QString project = x->index == d.index ? m_projectAt.value(x->index) : x->folder();
        for (const FileText &f : tree)
            if (counts(f, project.startsWith(x->root) ? project.mid(x->root.size() + 1) : project, tree))
                now << f;
    }
    // what is typed into a window of another device or waits there is no word of this one
    for (Word &w : m_words) {
        if (w.device != d.index && youngOnly)
            continue;
        if (w.removed || !w.excused.isEmpty() || holds(now, w.text.toLatin1()))
            continue;
        const bool young = d.awakeMs() - w.awake < kSaveSoon || (d.diskTrouble >= 0 && d.awakeMs() - d.diskTrouble < kSaveSoon) || sim::diskFull(d.index);
        if (youngOnly ? young : holds(old, w.text.toLatin1())) {
            w.excused = why;
            say(QStringLiteral("(%1 may be lost: %2)").arg(w.text, why));
        }
    }
    // (a mind map is saved by itself: its file can be there before the item is, and alone it does not bring the item back)
    QList<FileText> named = now;
    named.removeIf([](const FileText &f) { return !f.path.endsWith(QLatin1String(".qbx")) && !f.text.contains("item.create"); });
    for (Item &i : m_items) {
        if ((i.device != d.index && youngOnly) || !i.excused.isEmpty() || holds(named, i.id.toLatin1()))
            continue;
        if (youngOnly ? d.awakeMs() - i.awake < kSaveSoon || sim::diskFull(d.index) || (d.diskTrouble >= 0 && d.awakeMs() - d.diskTrouble < kSaveSoon)
                      : holds(old, i.id.toLatin1()))
            i.excused = why;
    }
}

QSet<int> World::knownIn(const QString &text) const
{
    QSet<int> k;
    auto it = markers().globalMatch(text);
    while (it.hasNext()) {
        const int n = it.next().captured(1).toInt() - 1;
        if (n >= 0 && n < m_words.size()) {
            k.insert(n);
            k.unite(m_words[n].knew);
        }
    }
    return k;
}

QString World::newWord(Device &d, Kind kind, const QString &item, const QString &before)
{
    Word w;
    w.text = QStringLiteral("mk%1x").arg(m_words.size() + 1, 4, 10, QLatin1Char('0'));
    w.kind = kind;
    w.device = d.index;
    w.item = item;
    w.place = QString::number(int(kind)) + QLatin1Char(':') + item;
    w.step = m_step;
    w.at = sim::nowMs();
    w.awake = d.awakeMs();
    w.knew = knownIn(before);
    w.behind = d.svc->windowsBehind(d.uuid);
    m_words << w;
    say(QStringLiteral("%1 writes %2 (%3 %4)").arg(d.name, w.text, QLatin1String(nameOf(kind)), item));
    return w.text;
}

BinderItem *World::pickItem(Device &d, quint32 r, bool textOnly)
{
    QList<BinderItem *> l;
    for (BinderItem *i : d.project()->allItems())
        if (!i->isRootFolder() && (!textOnly || i->hasText()))
            l << i;
    return l.isEmpty() ? nullptr : l[int(r % quint32(l.size()))];
}

void World::write(Device &d, const Step &s, bool notes)
{
    BinderItem *item = pickItem(d, s.r1, true);
    bool needsLock = true;
    if (!item || !d.mayType(item->id, &needsLock))
        return;
    const QString doc = item->id;
    const int device = d.index;
    d.window->edit(doc, needsLock, [this, doc, device, notes, r2 = s.r2, r3 = s.r3] {
        Device &d = dev(device);
        if (!d.project() || !d.project()->item(doc))
            return;
        if (!notes && !d.project()->docs()->whyNotEditable(doc).isEmpty() && !d.client()->readOnly())
            return;
        QTextDocument *t = notes ? d.project()->docs()->notes(doc) : d.project()->docs()->text(doc);
        const Kind kind = notes ? Kind::Notes : Kind::Text;
        const QString before = t->toPlainText();
        const QString word = newWord(d, kind, doc, before);
        // now and then the writer takes out a sentence of this device
        if (r2 % 5 == 0) {
            QList<int> own;
            auto it = markers().globalMatch(before);
            while (it.hasNext()) {
                const int n = it.next().captured(1).toInt() - 1;
                if (n >= 0 && n < m_words.size() && m_words[n].device == device && m_words[n].place == m_words.last().place)
                    own << n;
            }
            if (!own.isEmpty()) {
                Word &old = m_words[own[int(r3 % quint32(own.size()))]];
                QTextCursor c = t->find(old.text);
                if (!c.isNull()) {
                    c.select(QTextCursor::BlockUnderCursor);
                    c.removeSelectedText();
                    if (!t->toPlainText().contains(old.text)) {
                        old.removed = true;
                        say(QStringLiteral("... and takes out %1").arg(old.text));
                    }
                }
            }
        }
        QTextCursor c(t);
        if (r2 % 3 == 0 && t->blockCount() > 1) { // in the middle
            c.setPosition(t->findBlockByNumber(int(r3 % quint32(t->blockCount()))).position());
            c.movePosition(QTextCursor::EndOfBlock);
        } else {
            c.movePosition(QTextCursor::End);
        }
        c.beginEditBlock();
        if (!t->isEmpty())
            c.insertBlock();
        c.insertText(QStringLiteral("%1 was written on %2.").arg(word, d.name));
        c.endEditBlock();
    });
}

void World::deleteForGood(Device &d, const Step &s)
{
    Project *p = d.project();
    BinderModel *m = p->model();
    if (p->trash()->children.isEmpty())
        return;
    QList<BinderItem *> gone;
    BinderItem *one = nullptr;
    if (s.r2 % 3 != 0) {
        one = p->trash()->children[int(s.r1 % quint32(p->trash()->children.size()))];
        one->forEach([&](BinderItem *b) { gone << b; });
    } else {
        for (BinderItem *c : p->trash()->children)
            c->forEach([&](BinderItem *b) { gone << b; });
    }
    // what the writer saw in them is deleted with a purpose
    for (BinderItem *b : gone) {
        QString seen = b->title + QLatin1Char('\n') + b->synopsis + QLatin1Char('\n') + p->docs()->text(b->id)->toPlainText() + QLatin1Char('\n') + p->docs()->notes(b->id)->toPlainText();
        if (d.window->boards.contains(b->id) || QFile::exists(p->contentDir(b->id) + QLatin1String("/mindmap.scap")))
            seen += QString::fromUtf8(fileWords(p->contentDir(b->id) + QLatin1String("/mindmap.scap")));
        if (const auto board = d.window->boards.value(b->id))
            for (const mindmap::Note &n : board->notes)
                seen += n.text;
        // (the version that an answered question did not take is a snapshot of the document, and goes with it)
        for (const QFileInfo &f : QDir(d.folder() + QLatin1String("/snapshots/") + b->id).entryInfoList(QDir::Files))
            seen += QString::fromUtf8(fileWords(f.filePath()));
        auto it = markers().globalMatch(seen);
        while (it.hasNext()) {
            const int n = it.next().captured(1).toInt() - 1;
            if (n >= 0 && n < m_words.size())
                m_words[n].excused = QStringLiteral("in an item that was deleted for good");
        }
        m_deletedOnce << b->id;
        // (the answer to a question changed the text elsewhere a moment ago, and this window does not show that yet)
        if (m_answeredAt.contains(b->id) && sim::nowMs() - m_answeredAt.value(b->id) < 3000)
            for (Word &w : m_words)
                if (w.item == b->id && w.excused.isEmpty())
                    w.excused = QStringLiteral("in an item that was deleted for good in the moment in which its question was answered");
        for (Word &w : m_words) // (a snapshot's title goes with the document)
            if (w.kind == Kind::Snapshot && w.item == b->id)
                w.excused = QStringLiteral("the snapshot of an item that was deleted for good");
        for (Item &i : m_items)
            if (i.id == b->id)
                i.excused = QStringLiteral("deleted for good");
        d.window->boards.remove(b->id);
        say(QStringLiteral("%1 deletes %2 for good").arg(d.name, b->id));
    }
    if (one)
        m->deletePermanently(one);
    else
        m->emptyTrash();
}

void World::wake(Device &d)
{
    if (d.asleepSince < 0)
        return;
    d.sleptMs += sim::nowMs() - d.asleepSince;
    d.asleepSince = -1;
    sim::setAsleep(d.index, false);
}

// What the search in the local network does in the program (there is no multicast here): paired devices learn each other's address.
void World::announce()
{
    if (!announces)
        return;
    for (const auto &d : m_devices) {
        if (!d->runs())
            continue;
        m_deviceOf.insert(d->id->deviceId(), d->index);
        const sim::As as(d->life);
        const QList<net::PeerRecord> peers = d->svc->peers()->peers();
        for (const net::PeerRecord &r : peers)
            if (const int i = m_deviceOf.value(r.deviceId(), -1); i >= 0)
                d->svc->setPeerAddress(r.deviceId(), sim::addressOf(i), kPort);
    }
}

bool World::startAll(Device &d)
{
    if (!d.start()) {
        notes << d.name + QStringLiteral(": ") + d.lastWhy;
        const sim::As as(d.life);
        d.dropProgram();
        return false;
    }
    announce();
    m_projectAt.insert(d.index, d.folder());
    if (!d.openWindow()) {
        say(d.name + QStringLiteral(": ") + d.lastWhy);
        return false;
    }
    return true;
}

// after something was done with a device: the capture's listener, the kill in the middle
void World::doStep(const Step &s)
{
    Device &d = dev(s.device), &other = dev(s.other);
    m_step = s.n;
    say(QStringLiteral("--") + lineOf(s));
    const sim::As as(d.life);
    Project *p = d.open() ? d.project() : nullptr;
    const bool reader = p && p->liveReadOnly();
    switch (s.what) {
    case Do::Write:
    case Do::WriteNotes:
        if (p)
            write(d, s, s.what == Do::WriteNotes);
        break;
    case Do::Rename: {
        BinderItem *item = p && !reader ? pickItem(d, s.r1, false) : nullptr;
        if (!item)
            break;
        auto it = markers().globalMatch(item->title);
        const QString before = item->title;
        const QString word = newWord(d, Kind::Title, item->id, before);
        while (it.hasNext()) {
            const int n = it.next().captured(1).toInt() - 1;
            if (n >= 0 && n < m_words.size())
                m_words[n].removed = true; // (replaced by somebody who saw it)
        }
        p->model()->setData(p->model()->indexFor(item), QStringLiteral("Chapter %1").arg(word), Qt::EditRole);
        break;
    }
    case Do::NewItem: {
        if (!p || reader)
            break;
        BinderItem *parent = p->draft();
        if (s.r1 % 3 == 0)
            if (BinderItem *i = pickItem(d, s.r2, false); i && !p->isInTrash(i))
                parent = i;
        const QString word = newWord(d, Kind::Title, QString(), QString());
        BinderItem *i = p->model()->createItem(parent, int(s.r3 % quint32(parent->children.size() + 1)), s.r2 % 4 == 0 ? ItemType::Folder : ItemType::Text,
                                               QStringLiteral("New %1").arg(word));
        if (!i) {
            m_words.removeLast();
            break;
        }
        m_words.last().item = i->id;
        m_words.last().place = QString::number(int(Kind::Title)) + QLatin1Char(':') + i->id;
        m_items << Item{i->id, d.index, d.awakeMs(), QString()};
        say(QStringLiteral("... the item is %1").arg(i->id));
        break;
    }
    case Do::Move: {
        BinderItem *item = p && !reader ? pickItem(d, s.r1, false) : nullptr;
        if (!item)
            break;
        BinderItem *to = s.r3 % 2 ? p->draft() : pickItem(d, s.r2, false);
        if (to && p->model()->canMoveInto(item, to) && !p->isInTrash(to))
            p->model()->moveItems({item}, to, int(s.r2 % quint32(to->children.size() + 1)));
        break;
    }
    case Do::Trash: {
        BinderItem *item = p && !reader ? pickItem(d, s.r1, false) : nullptr;
        if (item && !p->isInTrash(item))
            p->model()->moveToTrash({item});
        break;
    }
    case Do::Delete:
        if (p && !reader)
            deleteForGood(d, s);
        break;
    case Do::Setting: {
        if (!p || reader)
            break;
        QString before;
        int top = 0;
        for (const Label &l : p->labels) {
            before += l.name + QLatin1Char(' ');
            top = qMax(top, l.id);
        }
        Label l;
        l.id = top + 1;
        l.name = newWord(d, Kind::Label, QString(), before);
        l.color = QColor(int(s.r1 % 256), int(s.r2 % 256), int(s.r3 % 256));
        p->labels << l;
        p->notifySettingsChanged();
        break;
    }
    case Do::Board: {
        BinderItem *item = p && !reader ? pickItem(d, s.r1, true) : nullptr;
        if (!item)
            break;
        std::shared_ptr<mindmap::Board> &b = d.window->boards[item->id];
        const QString path = p->contentDir(item->id) + QLatin1String("/mindmap.scap");
        if (!b) {
            b = std::make_shared<mindmap::Board>();
            QString error;
            if (QFile::exists(path) && !b->load(path, &error)) {
                notes << QStringLiteral("%1 cannot read a mind map: %2").arg(d.name, error);
                d.window->boards.remove(item->id);
                break;
            }
        }
        QString before;
        for (const mindmap::Note &n : b->notes)
            before += n.text + QLatin1Char('\n');
        mindmap::Note n;
        n.id = b->nextId();
        n.pos = QPointF(int(s.r2 % 900), int(s.r3 % 700));
        n.text = newWord(d, Kind::Board, item->id, before);
        b->notes << n;
        QDir().mkpath(p->contentDir(item->id));
        QString error;
        if (!b->save(path, &error)) { // (the program shows the reason and tries again: here the note is taken back)
            b->notes.removeLast();
            m_words.last().excused = QStringLiteral("the mind map could not be saved, and the program said so");
            break;
        }
        p->markIndexDirty(); // (MindMapDoc::save)
        break;
    }
    case Do::Object: {
        if (!p || reader || !p->objects() || p->objects()->schema().categories.isEmpty())
            break;
        const auto &cats = p->objects()->schema().categories;
        const QString category = cats[int(s.r1 % quint32(cats.size()))].id;
        const QString word = newWord(d, Kind::Object, QString(), QString());
        const QString id = p->objects()->create(category, QString(), QStringLiteral("Object %1").arg(word));
        m_words.last().item = id;
        m_words.last().place = QString::number(int(Kind::Object)) + QLatin1Char(':') + id;
        break;
    }
    case Do::Snapshot: {
        BinderItem *item = p && !reader ? pickItem(d, s.r1, true) : nullptr;
        if (!item)
            break;
        const QString doc = item->id;
        const QString word = newWord(d, Kind::Snapshot, doc, QString());
        const int n = int(m_words.size()) - 1;
        QString error;
        QString why;
        if (!p->save(&why))
            say(QStringLiteral("... not saved: ") + why);
        if (!snapshots::take(p, doc, QStringLiteral("Snapshot %1").arg(word), &error)) {
            m_words[n].excused = QStringLiteral("the snapshot was refused, and the program said so");
            say(QStringLiteral("... refused: ") + error);
        }
        break;
    }
    case Do::Ask:
    case Do::TakeOver: {
        BinderItem *item = p ? pickItem(d, s.r1, true) : nullptr;
        if (!item)
            break;
        const QString r = QStringLiteral("doc:") + item->id;
        if (s.what == Do::Ask)
            d.client()->askToEdit(r);
        else
            d.client()->takeOver(r);
        break;
    }
    case Do::HandOver:
        if (d.awake()) {
            QString why;
            if (d.svc->isHosting(d.uuid) && !d.svc->transferHosting(d.uuid, other.id ? other.id->deviceId() : QString(), &why))
                say(QStringLiteral("... not handed over: ") + why);
        }
        break;
    case Do::Backup:
        if (p)
            d.client()->requestBackup();
        break;
    case Do::CutClosed: sim::setWay(d.index, other.index, sim::Way::Closed); break;
    case Do::CutSilent: sim::setWay(d.index, other.index, sim::Way::Silent); break;
    case Do::Join: sim::setWay(d.index, other.index, sim::Way::Open); break;
    case Do::Isolate:
        for (int i = 0; i < count(); ++i)
            sim::setWay(d.index, i, s.r1 % 2 ? sim::Way::Closed : sim::Way::Silent);
        break;
    case Do::JoinAll:
        for (int i = 0; i < count(); ++i)
            for (int k = 0; k < count(); ++k)
                sim::setWay(i, k, sim::Way::Open);
        break;
    case Do::Sleep:
        if (d.awake()) {
            d.asleepSince = sim::nowMs();
            sim::setAsleep(d.index, true);
        }
        break;
    case Do::Wake: wake(d); break;
    case Do::End:
        if (d.awake() && !d.end())
            say(QStringLiteral("... it stays open: ") + d.lastWhy);
        break;
    case Do::Start:
        if (!d.runs())
            startAll(d);
        else if (d.awake() && !d.window)
            d.openWindow();
        break;
    case Do::KillNow:
        if (d.runs())
            sim::dieNow(d.index, m_folder + QLatin1String("/image-") + d.name);
        break;
    case Do::KillSoon:
        if (d.runs())
            sim::dieAtChange(d.index, 1 + int(s.r1 % 60), m_folder + QLatin1String("/image-") + d.name), d.dying = true;
        break;
    case Do::Calendar: {
        static const qint64 hours[] = {0, -1, 1, -30, 30, -24 * 40, 24 * 40, 24 * 400};
        sim::setCalendarOffset(d.index, hours[s.r1 % 8] * 3600 * 1000);
        break;
    }
    case Do::TakeCopy: {
        const sim::Free f;
        // the project folder only, as a backup or a sync program does it. (A whole device set back to an old state, with the
        // program's own files, is not played: such a device cannot know that it has counted further before.)
        QString of = d.folder();
        for (QDirIterator it(d.root, {QStringLiteral("*.quillbinder")}, QDir::Dirs, QDirIterator::Subdirectories); of.isEmpty() && it.hasNext();)
            if (const QString path = it.next(); QFileInfo::exists(path + QLatin1String("/livesync")) || QFileInfo::exists(path + QLatin1String("/livesync-replica.json")))
                of = path;
        if (of.isEmpty())
            break;
        d.copy = m_folder + QLatin1String("/copy-") + d.name;
        d.copyOf = of;
        sim::removeTree(d.copy);
        sim::copyTree(of, d.copy);
        break;
    }
    case Do::PutBack: {
        if (d.copy.isEmpty() || (d.runs() && (!d.awake() || !d.end())))
            break;
        const sim::Free f;
        const QList<FileText> old = readTree(d.root);
        sim::removeTree(d.copyOf);
        sim::copyTree(d.copy, d.copyOf);
        QDirIterator it(d.copyOf, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) // (a copy of a running program's folder: its locks are of a program that is gone)
            if (const QString path = it.next(); path.endsWith(QLatin1String("lock")))
                QFile::remove(path);
        excuseLost(d, old, QStringLiteral("only in the folder that was replaced by an old copy"), false);
        m_putBack = true;
        break;
    }
    case Do::DiskFull:
        sim::setDiskFull(d.index, true);
        m_wasFull = true;
        break;
    case Do::DiskFine:
        if (sim::diskFull(d.index)) {
            sim::setDiskFull(d.index, false);
            d.diskTrouble = d.awakeMs(); // (a sleeping program saves nothing)
        }
        break;
    case Do::Wait: break;
    case Do::Solve:
        if (d.open()) {
            const QList<Conflict> l = d.conflicts();
            if (!l.isEmpty()) {
                const Conflict &c = l[int(s.r1 % quint32(l.size()))];
                const int answer = int(s.r2 % (c.mayBoth ? 3 : 2));
                const bool taken = d.solve(c, answer);
                if (taken)
                    m_answeredAt.insert(c.item, sim::nowMs());
                say(QStringLiteral("... the question about %1 of %2: %3, %4").arg(c.what, c.item, answer == 0 ? QStringLiteral("what stands") : answer == 1 ? QStringLiteral("the other one") : QStringLiteral("both"),
                                                                                 taken ? QStringLiteral("taken") : d.lastWhy));
            }
        }
        break;
    case Do::Count: break;
    }
}

// ---------------------------------------------------------------- the start

bool World::prepare()
{
    for (const auto &d : m_devices) {
        QDir().mkpath(d->root);
        if (!d->start()) {
            fault('X', d->lastWhy);
            return false;
        }
    }
    Device &h = dev(0);
    for (int i = 1; i < count(); ++i) {
        Device &g = dev(i);
        QString codeA, codeB, why;
        int finished = 0, ok = 0;
        QObject ctx;
        QObject::connect(h.svc.get(), &Service::pairingCodeReady, &ctx, [&](const QString &c, const QString &, bool) { codeA = c; });
        QObject::connect(g.svc.get(), &Service::pairingCodeReady, &ctx, [&](const QString &c, const QString &, bool) { codeB = c; });
        for (Service *s : {h.svc.get(), g.svc.get()})
            QObject::connect(s, &Service::pairingFinished, &ctx, [&](bool good, const QString &) {
                ++finished;
                ok += good;
            });
        {
            const sim::As as(h.life);
            if (!h.svc->openPairing(&why)) {
                fault('X', QStringLiteral("no pairing: ") + why);
                return false;
            }
        }
        {
            const sim::As as(g.life);
            g.svc->pairWith(sim::addressOf(0), kPort);
        }
        pass(20000, [&] { return !codeA.isEmpty() && !codeB.isEmpty(); });
        {
            const sim::As as(h.life);
            h.svc->confirmPairing(!codeA.isEmpty() && codeA == codeB);
        }
        {
            const sim::As as(g.life);
            g.svc->confirmPairing(!codeA.isEmpty() && codeA == codeB);
        }
        pass(20000, [&] { return finished >= 2; });
        if (ok != 2) {
            fault('X', QStringLiteral("%1 was not paired ('%2' and '%3')").arg(g.name, codeA, codeB));
            return false;
        }
        const sim::As as(h.life);
        h.svc->closePairing();
    }
    QString folder, error;
    {
        const sim::As as(h.life);
        QDir().mkpath(h.root + QLatin1String("/Writing"));
        auto p = Project::create(h.root + QLatin1String("/Writing"), QStringLiteral("Novel"), &error);
        if (!p) {
            fault('X', QStringLiteral("no project: ") + error);
            return false;
        }
        for (int i = 1; i <= 3; ++i) {
            BinderItem *c = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter %1").arg(i));
            p->docs()->text(c->id)->setPlainText(QStringLiteral("This is the beginning of chapter %1.").arg(i));
        }
        BinderItem *f = p->model()->createItem(p->draft(), -1, ItemType::Folder, QStringLiteral("Part"));
        p->model()->createItem(f, -1, ItemType::Text, QStringLiteral("Scene"));
        p->save(&error);
        folder = p->folderPath();
    }
    QString uuid;
    {
        const sim::As as(h.life);
        uuid = h.svc->shareProject(folder, &error);
    }
    if (uuid.isEmpty()) {
        fault('X', QStringLiteral("not shared: ") + error);
        return false;
    }
    const auto ready = [&](Device &d) {
        const ClientSession *c = d.svc->clientSession(uuid);
        return c && c->state() == ClientSession::State::Ready && c->replicaReady();
    };
    pass(20000, [&] { return ready(h); });
    for (int i = 1; i < count(); ++i) {
        {
            const sim::As as(h.life);
            h.svc->setAccess(uuid, dev(i).id->deviceId(), Role::Editor);
        }
        const sim::As as(dev(i).life);
        dev(i).svc->joinProject(h.id->deviceId(), uuid, QStringLiteral("Novel"), sim::addressOf(0), kPort, &error);
    }
    const bool all = pass(60000, [&] {
        for (int i = 0; i < count(); ++i)
            if (!ready(dev(i)))
                return false;
        return true;
    });
    if (!all) {
        fault('X', QStringLiteral("not every device got the project: ") + error);
        return false;
    }
    pass(15000); // (the direct links and the signed lists)
    for (int i = count() - 1; i >= 0; --i) {
        dev(i).uuid = uuid;
        if (!dev(i).end())
            fault('X', dev(i).lastWhy);
        pass(200);
    }
    QFile f(m_folder + QLatin1String("/world.json"));
    if (f.open(QIODevice::WriteOnly))
        f.write(QJsonDocument(QJsonObject{{"uuid", uuid}, {"street", sim::addressOf(0).section(QLatin1Char('.'), 0, 2)}}).toJson());
    return faults.isEmpty();
}

bool World::begin(const QString &uuid)
{
    for (const auto &d : m_devices) {
        d->uuid = uuid;
        if (!startAll(*d)) {
            fault('X', d->name + QStringLiteral(" does not start: ") + d->lastWhy);
            return false;
        }
    }
    const bool all = pass(60000, [&] {
        for (const auto &d : m_devices)
            if (!d->client() || d->client()->readOnly())
                return false;
        return true;
    });
    if (!all)
        fault('X', QStringLiteral("the devices do not meet at the start: ") + whyNotSettled());
    for (BinderItem *i : dev(0).project()->allItems())
        m_items << Item{i->id, 0, -kSaveSoon, QString()};
    return all;
}

void World::run(const QList<Step> &steps, const QString &plant)
{
    for (const Step &s : steps) {
        at = lineOf(s).toUtf8();
        doStep(s);
        ++doneSteps;
        pass(s.pace);
    }
    // the end: everything runs, everybody is connected
    at = "the end, all devices connected";
    say(QStringLiteral("== the end: all devices run and are connected"));
    for (int i = 0; i < count(); ++i) {
        sim::setDiskFull(i, false);
        for (int k = 0; k < count(); ++k)
            sim::setWay(i, k, sim::Way::Open);
        sim::dieAtChange(i, 0, QString());
        wake(dev(i));
    }
    pass(1);
    for (const auto &d : m_devices) {
        if (!d->runs())
            startAll(*d);
        if (d->runs() && !d->window && !d->openWindow())
            say(d->name + QStringLiteral(": ") + d->lastWhy);
    }
    const bool calm = settle();
    if (calm && !plant.isEmpty())
        plantFault(plant);
    at = "looking at the result";
    if (!calm) {
        const QString why = whyNotSettled();
        fault('E', QStringLiteral("no rest within %1 minutes: %2").arg(kRestLimit / 60000).arg(why.isEmpty() ? QStringLiteral("the files go on changing") : why));
    }
    checkConflicts();
    // the program ends everywhere: what counts is what is on the disks then
    QHash<int, QString> folders;
    for (const auto &d : m_devices)
        folders.insert(d->index, d->folder());
    checkWords();
    checkSame();
    checkProject();
}

// ---------------------------------------------------------------- the end

QString World::projectState() const
{
    QStringList l;
    for (const auto &d : m_devices) {
        const QString f = d->folder();
        l << (f.isEmpty() ? QStringLiteral("-") : treeHash(f));
    }
    return l.join(QLatin1Char(' '));
}

QString World::whyNotSettled()
{
    QStringList l;
    int hosts = 0;
    for (const auto &d : m_devices) {
        QStringList s;
        if (!d->runs()) {
            s << QStringLiteral("does not run (%1)").arg(d->lastWhy);
        } else {
            hosts += d->svc->isHosting(d->uuid);
            const ClientSession *c = d->svc->clientSession(d->uuid);
            if (d->svc->stateJson(d->uuid).value(QStringLiteral("alone")).toBool())
                s << QStringLiteral("still works by itself");
            if (!c)
                s << QStringLiteral("has no session");
            else if (c->state() != ClientSession::State::Ready)
                s << QStringLiteral("is not connected (state %1%2)").arg(int(c->state())).arg(c->failure().isEmpty() ? QString() : QStringLiteral(", ") + c->failure());
            if (!d->window)
                s << QStringLiteral("has no window (%1)").arg(d->lastWhy);
            else {
                if (d->client()->pendingCount())
                    s << QStringLiteral("has %1 change(s) waiting").arg(d->client()->pendingCount());
                if (d->client()->busy())
                    s << QStringLiteral("has changes on their way");
                if (d->project() && d->project()->hasUnsavedChanges())
                    s << QStringLiteral("has unsaved changes");
                if (d->client()->readOnly())
                    s << QStringLiteral("is read-only: ") + d->client()->readOnlyReason();
            }
        }
        if (!s.isEmpty())
            l << d->name + QLatin1Char(' ') + s.join(QStringLiteral(", "));
    }
    if (hosts != 1)
        l << QStringLiteral("%1 devices host the project").arg(hosts);
    return l.join(QStringLiteral("; "));
}

// true when all devices are connected and nothing changed for a while (whether they hold the same is rule B's question)
bool World::settle()
{
    const qint64 end = sim::nowMs() + kRestLimit;
    QString last;
    qint64 since = 0, opened = sim::nowMs();
    while (sim::nowMs() < end) {
        pass(2000);
        if (sim::nowMs() - opened >= 20000) { // (the writer tries again to open a project that did not open)
            opened = sim::nowMs();
            for (const auto &d : m_devices)
                if (d->runs() && !d->window)
                    d->openWindow();
        }
        if (!whyNotSettled().isEmpty()) {
            last.clear();
            continue;
        }
        const QString state = projectState();
        if (state != last) {
            last = state;
            since = sim::nowMs();
        } else if (sim::nowMs() - since >= kRestFor) {
            say(QStringLiteral("== at rest"));
            return true;
        }
    }
    return false;
}

void World::checkWords()
{
    struct Place {
        QString name;
        enum { Shown, Listed, Hidden } how; // the writer finds it; the program lists it, but does not show what is in it; neither
        QByteArray text;
    };
    QList<Place> places;
    for (const auto &d : m_devices) {
        // (what is only in the memory of a window that has nothing to save is gone when it closes)
        QStringList folders;
        if (d->svc) {
            folders << d->folder();
            const sim::As as(d->life);
            for (const Service::DraftEntry &e : d->drafts()) {
                const Service::DraftContent c = d->svc->draftContent(e.id);
                QByteArray all = QJsonDocument(c.ops).toJson(QJsonDocument::Compact);
                for (const auto &f : c.files)
                    all += '\n' + f.second;
                if (c.ok)
                    places << Place{QStringLiteral("a recovery draft"), Place::Shown, all};
            }
            for (const Conflict &c : d->conflicts())
                places << Place{QStringLiteral("a conflict's versions"), Place::Shown, c.versions.join(QLatin1Char('\n')).toUtf8()};
        }
        const QString project = folders.value(0);
        const QList<FileText> tree = readTree(d->root);
        QByteArray draftFiles; // the drafts' own files: they name the blobs that belong to them
        for (const FileText &f : tree)
            if (f.path.contains(QLatin1String("/livesync-local/drafts/")))
                draftFiles += f.text;
        for (const FileText &f : tree) {
            const QString full = d->root + QLatin1Char('/') + f.path;
            if (!project.isEmpty() && full.startsWith(project + QLatin1Char('/'))) {
                const QString rel = full.mid(project.size() + 1), part = rel.section(QLatin1Char('/'), 1, 1);
                const PathInfo info = classify(rel);
                if (info.kind == PathKind::Snapshot)
                    places << Place{QStringLiteral("a snapshot"), Place::Shown, f.text};
                else if (info.replicated() && info.kind != PathKind::Derived)
                    places << Place{QStringLiteral("the project"), Place::Shown, f.text};
                else if (rel.startsWith(QLatin1String("settings/conflicts/")))
                    places << Place{QStringLiteral("a kept version (settings/conflicts)"), Place::Shown, f.text};
                else if (rel.startsWith(QLatin1String("livesync-local/")) &&
                         (part == QLatin1String("recovery") || part == QLatin1String("drafts") ||
                          (part == QLatin1String("blobs") && draftFiles.contains(QFileInfo(rel).completeBaseName().toLatin1()))))
                    places << Place{QStringLiteral("a recovery draft whose content is not shown"), Place::Listed, f.text};
                else
                    places << Place{QStringLiteral("files the writer does not see (%1)").arg(rel.section(QLatin1Char('/'), 0, 1)), Place::Hidden, f.text};
            } else {
                places << Place{QStringLiteral("files the writer does not see (%1)").arg(f.path.section(QLatin1Char('/'), 0, 1)), Place::Hidden, f.text};
            }
        }
        if (Project *p = d->project())
            for (BinderItem *i : p->allItems())
                places << Place{QStringLiteral("only the memory of an open window"), Place::Hidden,
                                (p->docs()->text(i->id)->toPlainText() + QLatin1Char(' ') + p->docs()->notes(i->id)->toPlainText() + i->title).toUtf8()};
    }
    const QStringList order = {QStringLiteral("the project"), QStringLiteral("a snapshot"), QStringLiteral("a kept version (settings/conflicts)"),
                               QStringLiteral("a conflict's versions"), QStringLiteral("a recovery draft"), QStringLiteral("a recovery draft whose content is not shown")};
    for (const Word &w : m_words) {
        if (w.removed || !w.excused.isEmpty()) {
            ++where[w.removed ? QStringLiteral("(taken out by the writer)") : QStringLiteral("(may be gone: %1)").arg(w.excused)];
            continue;
        }
        QString shown, hidden;
        bool listed = false;
        int best = 99;
        const QByteArray needle = w.text.toLatin1();
        for (const Place &p : places) {
            if (!p.text.contains(needle))
                continue;
            if (p.how != Place::Hidden) {
                const int rank = int(order.indexOf(p.name));
                if (rank < best) {
                    best = rank;
                    shown = p.name;
                    listed = p.how == Place::Listed;
                }
            } else if (hidden.isEmpty()) {
                hidden = p.name;
            }
        }
        const QString who = QStringLiteral("%1 (%2 %3, written on %4 in step %5 at %6 s)")
                                .arg(w.text, QLatin1String(nameOf(w.kind)), w.item, QLatin1String(kNames[w.device])).arg(w.step).arg(double(w.at) / 1000.0, 0, 'f', 1);
        if (listed) {
            ++where[shown];
            ++notShown;
            const QString what = QStringLiteral("a word is kept, but the program does not show it: %1 is in %2").arg(who, shown);
            say(QStringLiteral("rule K: ") + what);
            fault('K', what);
        } else if (!shown.isEmpty()) {
            ++where[shown];
        } else if (!hidden.isEmpty()) {
            ++where[hidden];
            fault('A', QStringLiteral("a word the writer cannot find: %1 is only in %2").arg(who, hidden));
        } else {
            ++where[QStringLiteral("nowhere")];
            fault('A', QStringLiteral("a word is lost: %1").arg(who));
        }
    }
}

void World::checkSame()
{
    const QString first = dev(0).folder();
    for (int i = 1; i < count(); ++i) {
        const QString f = dev(i).folder();
        if (f.isEmpty() || first.isEmpty())
            fault('B', QStringLiteral("%1 has no project any more").arg(dev(f.isEmpty() ? i : 0).name));
        else if (treeHash(f) != treeHash(first))
            fault('B', QStringLiteral("%1 and %2 hold different projects: %3").arg(dev(0).name, dev(i).name, treeDiff(first, f)));
    }
}

void World::checkConflicts()
{
    // a document has a cause for a conflict when two devices wrote into it and neither knew the other's words
    // (A device that was killed while it took the other's words over has them in the document, but does not know yet that it has. It learns
    // that from the host at its next start; when it writes in that document before that, the writer is asked once more than needed.)
    const auto killedOverIt = [&](int a, int b) {
        const QList<qint64> killed = m_killedAt.value(m_words[a].device);
        return std::any_of(killed.begin(), killed.end(), [&](qint64 t) { return t >= m_words[b].at && t <= m_words[a].at && t - m_words[b].at < 20000; });
    };
    const auto unknown = [&](int a, int b) { return !m_words[a].knew.contains(b) || m_words[a].behind || killedOverIt(a, b); };
    // (the text and the notes of a document have one lock. Who has it open is waited for a minute, then the writer is asked, whichever of the two
    // it is about: with two devices that each wait for a document of the other one, nobody gives way before)
    const auto oneLock = [](const Word &w) {
        const int kind = w.place.section(QLatin1Char(':'), 0, 0).toInt();
        return kind == int(Kind::Text) || kind == int(Kind::Notes);
    };
    const auto cause = [&](const QString &item) {
        // (a folder set back to an old copy is met by asking when the versions cannot be told apart any more; that is so when the other device
        // did not get to note what it has either: its disk was full, or it was killed)
        if (m_putBack && (m_wasFull || !m_killedAt.isEmpty()))
            return true;
        // (deleted for good on one device, changed on a second: it comes back as something new; what a third one had written into it
        // meanwhile meets that as a change of the text)
        if (m_deletedOnce.contains(item) && std::any_of(m_words.begin(), m_words.end(), [&](const Word &w) { return w.item == item; }))
            return true;
        for (int a = 0; a < m_words.size(); ++a)
            for (int b = a + 1; b < m_words.size(); ++b)
                if (m_words[a].item == item && (m_words[a].place == m_words[b].place || (oneLock(m_words[a]) && oneLock(m_words[b])))
                    && (m_words[a].device != m_words[b].device ? unknown(a, b) && unknown(b, a)
                                                               // (one device, started again before a full disk, there or here, took what it had sent)
                                                               : m_wasFull))
                    return true;
        return false;
    };
    for (const auto &d : m_devices) {
        QList<QPair<QString, QString>> found; // item, what
        for (const Service::DraftEntry &e : d->drafts())
            found << qMakePair(e.docId, QStringLiteral("a recovery draft (%1)").arg(e.reason));
        for (const Conflict &c : d->conflicts())
            found << qMakePair(c.item, QStringLiteral("a conflict"));
        for (const auto &f : found) {
            const bool gone = !f.first.isEmpty() && d->project() && !d->project()->item(f.first);
            // (a device that cannot trust what its folder says of itself any more keeps what it had: only after a folder was put back)
            if (cause(f.first) || gone || (m_putBack && f.second.endsWith(QLatin1String("(older)")))) {
                ++withCause;
                continue;
            }
            ++noCause;
            const QString what = QStringLiteral("%1 has %2 for %3 without a cause").arg(d->name, f.second, f.first.isEmpty() ? QStringLiteral("no document") : f.first);
            say(QStringLiteral("rule C: ") + what);
            if (m_mode == Mode::New)
                fault('C', what);
        }
    }
}

// the item is in a recovery draft of some device
bool World::inDraft(const QString &id) const
{
    for (const auto &d : m_devices)
        for (const char *part : {"/livesync-local/drafts", "/livesync-local/recovery"})
            if (const QString folder = d->folder(); !folder.isEmpty() && holds(readTree(folder + QLatin1String(part)), id.toLatin1()))
                return true;
    return false;
}

void World::checkProject()
{
    const sim::Free f;
    for (const auto &d : m_devices) {
        const QString folder = d->folder();
        if (folder.isEmpty())
            continue;
        const QString look = m_folder + QLatin1String("/look");
        sim::removeTree(look);
        QDir().mkpath(look);
        sim::copyTree(folder, look + QLatin1String("/p"));
        QString error;
        auto p = Project::open(look + QLatin1String("/p"), &error);
        if (!p) {
            fault('D', QStringLiteral("the project of %1 does not open: %2").arg(d->name, error));
            continue;
        }
        QSet<QString> ids;
        for (const BinderItem *i : p->allItems()) {
            if (ids.contains(i->id))
                fault('D', QStringLiteral("%1: the item %2 is there twice").arg(d->name, i->id));
            ids.insert(i->id);
        }
        for (const Item &i : m_items)
            if (i.excused.isEmpty() && !ids.contains(i.id) && !(m_mode == Mode::Today && inDraft(i.id))) // (rule K counts its title)
                fault('D', QStringLiteral("%1: the item %2 of %3 is gone").arg(d->name, i.id, QLatin1String(kNames[i.device])));
        const auto mayBeGone = [&](const QString &id) { return std::any_of(m_items.cbegin(), m_items.cend(), [&](const Item &i) { return i.id == id && !i.excused.isEmpty(); }); };
        for (const QString &c : QDir(look + QLatin1String("/p/content")).entryList(QDir::Dirs | QDir::NoDotAndDotDot))
            if (!ids.contains(c) && !mayBeGone(c) && !QDir(look + QLatin1String("/p/content/") + c).entryList(QDir::Files | QDir::NoDotAndDotDot).isEmpty())
                fault('D', QStringLiteral("%1: the folder content/%2 belongs to no item").arg(d->name, c));
        const QStringList missing = p->docs()->textsNotArrived();
        if (!missing.isEmpty())
            fault('D', QStringLiteral("%1: texts are missing: %2").arg(d->name, missing.join(QStringLiteral(", "))));
    }
}

// (the suite) a fault made on purpose in the folders of a calm world: the rules must see it
void World::plantFault(const QString &kind)
{
    const sim::Free f;
    const auto change = [](const QString &path, const std::function<void(QByteArray &)> &how) {
        QFile file(path);
        if (!file.open(QIODevice::ReadWrite))
            return;
        QByteArray all = file.readAll();
        const QByteArray before = all;
        how(all);
        if (all != before) {
            file.resize(0);
            file.seek(0);
            file.write(all);
        }
    };
    for (const auto &d : m_devices) {
        QDirIterator it(d->root, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            if (kind == QLatin1String("word"))
                for (const Word &w : m_words)
                    if (!w.removed && w.excused.isEmpty()) {
                        change(path, [&](QByteArray &b) { b.replace(w.text.toLatin1(), "missing"); });
                        break;
                    }
            if (kind == QLatin1String("differs") && d->index == 1 && path.endsWith(QLatin1String("/text.md")) && path.startsWith(d->folder()))
                change(path, [&](QByteArray &b) { b += "\nmore"; });
            if (kind == QLatin1String("twice") && path.endsWith(QLatin1String(".qbx")))
                change(path, [&](QByteArray &b) {
                    const QByteArray id = m_items.last().id.toLatin1();
                    if (b.contains("id=\"" + id + '"')) // (an item gets another one's id)
                        b.replace("id=\"" + id + '"', "id=\"" + m_items[m_items.size() - 2].id.toLatin1() + '"');
                });
        }
    }
}

} // namespace probe

// ---------------------------------------------------------------- the runs

namespace {

using namespace probe;

int failures = 0, total = 0;
void check(bool ok, const QString &what, const QString &detail = QString())
{
    ++total;
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(4000)));
    }
    std::fflush(stdout);
}

struct Case {
    quint64 seed = 1;
    int steps = 60;
    int devices = 3;
    QString mode = QStringLiteral("new");
    QList<int> only;   // empty: all
    QString without;   // kinds of steps left out
    QString plant;
    bool announces = true;
    int late = 0;      // the steps begin so many ms later (the program's own timers stand elsewhere then)
    int replay = 0;    // a device that missed more changes than this compares the files instead (0: as in the program, 500)
};

struct Result {
    QStringList faults;  // "A a word is lost: ..."
    QStringList notes;
    QHash<QString, int> where;
    int noCause = 0, withCause = 0, notShown = 0, ms = 0;
    QString state;       // of the result, to compare two runs
    QString rules() const
    {
        QString r;
        for (const QString &f : faults)
            if (!r.contains(f.at(0)))
                r += f.at(0);
        return r;
    }
};

// What kind of fault a line tells: the rule; for a word what it was (a title, a text ...) and where it still is; for a device that does
// not come to rest its state. The shortening keeps to one kind (it must not end at another fault), and a long run counts them.
QString kindOf(const QString &fault)
{
    static const QRegularExpression word(QStringLiteral("mk\\d+x \\(([a-z ]+?) [0-9A-Fa-f-]*,")), place(QStringLiteral("does not see \\(([a-z-]+/[a-z-]+)")),
        state(QStringLiteral("\\(state (\\d(?:, [A-Z_]+)?)")), window(QStringLiteral("has no window \\(([^:)]*)"));
    switch (fault.at(0).toLatin1()) {
    case 'A': {
        const QString where = place.match(fault).captured(1);
        return QStringLiteral("A %1: %2").arg(word.match(fault).captured(1), !where.isEmpty() ? QStringLiteral("only in ") + where : fault.contains(QLatin1String("memory of an open"))
                                                                  ? QStringLiteral("only in a window's memory") : QStringLiteral("nowhere"));
    }
    case 'D': return fault.contains(QLatin1String("is gone")) ? QStringLiteral("D an item is gone") : fault.contains(QLatin1String("no item"))
                                                                  ? QStringLiteral("D a folder without an item") : fault.contains(QLatin1String("twice"))
                                                                  ? QStringLiteral("D an item twice") : QStringLiteral("D");
    case 'E':
        if (const auto m = window.match(fault); m.hasMatch())
            return QStringLiteral("E no window: ") + m.captured(1);
        if (const auto m = state.match(fault); m.hasMatch())
            return QStringLiteral("E state ") + m.captured(1);
        return fault.contains(QLatin1String("devices host")) ? QStringLiteral("E hosts") : QStringLiteral("E");
    default: return fault.left(1);
    }
}

QString onlyText(const QList<int> &only)
{
    QStringList l;
    for (int n : only)
        l << QString::number(n);
    return l.join(QLatin1Char(','));
}
// Few steps make few changes, so half of the random runs let a device compare the files after 1 to 3 missed changes.
int replayOf(quint64 seed) { return seed % 2 ? 1 + int(seed / 2 % 3) : 0; }
QString commandOf(const Case &c)
{
    QString t = QStringLiteral("--seed %1 --steps %2 --devices %3 --mode %4").arg(c.seed).arg(c.steps).arg(c.devices).arg(c.mode);
    if (!c.without.isEmpty())
        t += QStringLiteral(" --without \"%1\"").arg(c.without);
    if (!c.announces)
        t += QStringLiteral(" --no-announce");
    if (c.late)
        t += QStringLiteral(" --late %1").arg(c.late);
    if (c.replay)
        t += QStringLiteral(" --replay %1").arg(c.replay);
    if (!c.only.isEmpty())
        t += QStringLiteral(" --only ") + onlyText(c.only);
    return t;
}

// Runs are processes of their own: they begin alike, and one that hangs or crashes takes nothing with it.
class Runner {
public:
    Runner(const QString &tmp, int jobs) : m_tmp(tmp), m_jobs(qMax(1, jobs))
    {
        // a street of loopback addresses for every run at a time (another suite of this kind may run on the same machine)
        // (and one, the last, for making the devices)
        for (int street = 1; street < 250 && int(m_streets.size()) < m_jobs + 1; ++street) {
            auto s = std::make_unique<QTcpServer>();
            if (s->listen(QHostAddress(QStringLiteral("127.0.%1.9").arg(street)), kPort))
                m_streets.push_back({street, std::move(s), false});
        }
    }
    int jobs() const { return m_jobs; }
    bool verbose = false;
    QString keep;
    QString wanted; // the kind of fault to shorten to ("" = the first one of the run)

    // the devices of a run, paired and with a shared project; "" when that failed
    QString world(int devices)
    {
        QString &w = m_worlds[devices];
        if (!w.isEmpty())
            return w;
        const QString folder = m_tmp + QStringLiteral("/world%1").arg(devices);
        QProcess p;
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(QCoreApplication::applicationFilePath(), {QStringLiteral("--prepare"), folder, QStringLiteral("--devices"), QString::number(devices), QStringLiteral("--street"),
                                                          QString::number(m_streets.back().number)});
        p.waitForFinished(120000);
        const QByteArray out = p.readAll();
        if (p.exitStatus() != QProcess::NormalExit || p.exitCode() != 0) {
            std::printf("%s\n", out.constData());
            return QString();
        }
        return w = folder;
    }

    // does the cases, `done` gets each result (the order is the order in which they end); it may add more with add()
    void add(const Case &c) { m_cases << c; }
    void all(const std::function<void(const Case &, const Result &)> &done, const std::function<bool()> &more = {})
    {
        struct Running {
            std::unique_ptr<QProcess> p;
            Case c;
            int street;
            QString folder;
            QElapsedTimer since;
        };
        std::vector<Running> l;
        for (;;) {
            while (int(l.size()) < m_jobs && (!m_cases.isEmpty() || (more && more())) && !m_cases.isEmpty()) {
                Running r;
                r.c = m_cases.takeFirst();
                const QString w = world(r.c.devices);
                if (w.isEmpty()) {
                    Result bad;
                    bad.faults << QStringLiteral("X the devices could not be made");
                    done(r.c, bad);
                    continue;
                }
                size_t s = 0;
                while (m_streets[s].busy)
                    ++s;
                m_streets[s].busy = true;
                r.street = int(s);
                r.folder = m_tmp + QStringLiteral("/run%1").arg(++m_runs);
                r.p = std::make_unique<QProcess>();
                r.p->setProcessChannelMode(QProcess::MergedChannels);
                QStringList args = {QStringLiteral("--one"), r.folder, QStringLiteral("--world"), w, QStringLiteral("--street"), QString::number(m_streets[s].number),
                                    QStringLiteral("--seed"), QString::number(r.c.seed), QStringLiteral("--steps"), QString::number(r.c.steps), QStringLiteral("--devices"),
                                    QString::number(r.c.devices), QStringLiteral("--mode"), r.c.mode};
                if (!r.c.only.isEmpty())
                    args << QStringLiteral("--only") << onlyText(r.c.only);
                if (!r.c.without.isEmpty())
                    args << QStringLiteral("--without") << r.c.without;
                if (!r.c.plant.isEmpty())
                    args << QStringLiteral("--plant") << r.c.plant;
                if (!r.c.announces)
                    args << QStringLiteral("--no-announce");
                if (r.c.late)
                    args << QStringLiteral("--late") << QString::number(r.c.late);
                if (r.c.replay)
                    args << QStringLiteral("--replay") << QString::number(r.c.replay);
                if (verbose)
                    args << QStringLiteral("--verbose");
                r.since.start();
                r.p->start(QCoreApplication::applicationFilePath(), args);
                l.push_back(std::move(r));
            }
            if (l.empty())
                return;
            bool any = false;
            for (size_t i = 0; i < l.size(); ++i) {
                Running &r = l[i];
                if (!r.p->waitForFinished(any ? 0 : 20) && r.p->state() != QProcess::NotRunning) {
                    if (r.since.elapsed() < 180000)
                        continue;
                    r.p->kill();
                    r.p->waitForFinished(5000);
                }
                any = true;
                Result res = read(r.p->readAll(), *r.p);
                res.ms = int(r.since.elapsed());
                m_streets[size_t(r.street)].busy = false;
                if (!keep.isEmpty()) {
                    QDir().mkpath(keep);
                    QProcess::execute(QStringLiteral("cp"), {QStringLiteral("-a"), r.folder, keep + QStringLiteral("/seed%1").arg(r.c.seed)});
                }
                sim::removeTree(r.folder);
                const Case c = r.c;
                l.erase(l.begin() + std::ptrdiff_t(i));
                done(c, res);
                break;
            }
        }
    }
    Result one(const Case &c)
    {
        Result r;
        add(c);
        all([&](const Case &, const Result &x) { r = x; });
        return r;
    }
    // leaves steps out as long as the same kind of fault is still there
    Case shorten(const Case &c, const Result &r, int seconds)
    {
        QElapsedTimer t;
        t.start();
        Case best = c;
        if (best.only.isEmpty())
            for (const Step &s : chosen(stepsOf(c.seed, c.steps, c.devices), c.without, {}))
                best.only << s.n;
        best.without.clear();
        const auto has = [](const Result &x, const QString &k) {
            return std::any_of(x.faults.begin(), x.faults.end(), [&](const QString &f) { return kindOf(f) == k; });
        };
        const QString kind = !wanted.isEmpty() && has(r, wanted) ? wanted : kindOf(r.faults.first());
        for (qsizetype piece = qMax<qsizetype>(1, best.only.size() / 2);;) {
            bool shorter = false;
            for (qsizetype from = 0; from < best.only.size() && t.elapsed() < seconds * 1000;) {
                // (as many as fit at a time; the first that still fails counts)
                QList<Case> tries;
                for (int k = 0; k < m_jobs && from + k * piece < best.only.size(); ++k) {
                    Case n = best;
                    n.only.remove(from + k * piece, qMin(piece, n.only.size() - (from + k * piece)));
                    if (!n.only.isEmpty())
                        tries << n;
                }
                int good = -1;
                for (const Case &n : tries)
                    add(n);
                all([&](const Case &n, const Result &x) {
                    if (!has(x, kind))
                        return;
                    for (int k = 0; k < tries.size(); ++k)
                        if (tries[k].only == n.only && (good < 0 || k < good))
                            good = k;
                });
                if (good >= 0) {
                    from += good * piece;
                    best = tries[good];
                    shorter = true;
                } else {
                    from += piece * qMax<qsizetype>(1, tries.size());
                }
            }
            if (t.elapsed() >= seconds * 1000 || (piece == 1 && !shorter))
                return best;
            if (piece > 1)
                piece = qMax<qsizetype>(1, piece / 2);
        }
    }

private:
    Result read(const QByteArray &out, const QProcess &p) const
    {
        Result r;
        const qsizetype at = out.lastIndexOf("\nRESULT ");
        const QByteArray log = at < 0 ? out : out.left(at);
        if (!log.trimmed().isEmpty() && (verbose || at < 0))
            std::printf("%s\n", log.constData());
        if (at < 0) {
            r.faults << (p.exitStatus() != QProcess::NormalExit ? QStringLiteral("X the program crashed (%1)").arg(p.exitCode())
                                                                : QStringLiteral("E the program ended itself (%1): %2").arg(p.exitCode()).arg(QString::fromUtf8(out.right(500))));
            return r;
        }
        const QJsonObject o = QJsonDocument::fromJson(out.mid(at + 8)).object();
        for (const QJsonValue &v : o.value(QStringLiteral("faults")).toArray())
            r.faults << v.toString();
        for (const QJsonValue &v : o.value(QStringLiteral("notes")).toArray())
            r.notes << v.toString();
        const QJsonObject w = o.value(QStringLiteral("where")).toObject();
        for (auto it = w.begin(); it != w.end(); ++it)
            r.where.insert(it.key(), it.value().toInt());
        r.noCause = o.value(QStringLiteral("noCause")).toInt();
        r.withCause = o.value(QStringLiteral("withCause")).toInt();
        r.notShown = o.value(QStringLiteral("notShown")).toInt();
        r.state = o.value(QStringLiteral("state")).toString();
        return r;
    }

    QString m_tmp;
    int m_jobs;
    int m_runs = 0;
    struct Street {
        int number;
        std::unique_ptr<QTcpServer> hold;
        bool busy;
    };
    std::vector<Street> m_streets;
    QHash<int, QString> m_worlds;
    QList<Case> m_cases;
};

void printWhere(const QHash<QString, int> &where)
{
    QStringList k = where.keys();
    k.sort();
    for (const QString &w : k)
        std::printf("      %5d  %s\n", where.value(w), qPrintable(w));
}

void printSteps(const Case &c)
{
    for (const Step &s : chosen(stepsOf(c.seed, c.steps, c.devices), c.without, c.only))
        std::printf("      %s\n", qPrintable(lineOf(s)));
}

void report(Runner &r, const Case &c, const Result &x, bool shorten, int seconds)
{
    std::printf("FAILED: %s\n", qPrintable(commandOf(c)));
    for (const QString &f : x.faults)
        std::printf("    rule %s\n", qPrintable(f.left(1500)));
    if (shorten && x.faults.first().at(0) != QLatin1Char('X')) {
        const Case s = r.shorten(c, x, seconds);
        std::printf("  shortened: %s\n", qPrintable(commandOf(s)));
        printSteps(s);
        const Result again = r.one(s);
        for (const QString &f : again.faults)
            std::printf("    rule %s\n", qPrintable(f.left(1500)));
    } else {
        printSteps(c);
    }
    std::fflush(stdout);
}

// ---- the faults this test found in the program as it was in 0.110 (2026-12-26), each with a short run that shows it. All are repaired:
// the suite does every one of these runs, and none may break a rule (docs/dev-notes/test-suites.md). `--known` does them one after the
// other and tells which are there. A fault that is found and not repaired yet does not belong into this list.
struct Known {
    const char *what;
    int seed, devices;
    const char *only;
    const char *kind; // as kindOf() names it ("" = any)
    bool announces = true;
    int steps = 60;
};
const Known kKnown[] = {
    {"a window's save undoes what another device just changed: a new item is deleted again", 5039, 5, "19,25,26", "D an item is gone"},
    {"... and a title goes back to the old one after the devices met again", 48, 2, "3,4,6,7,17", "A title: only in livesync-local/ledger"},
    {"... and a text typed just before two devices meet replaces the other device's text", 172, 2, "8,11,12,13,15,16,17,18,24,27", "A text: only in livesync/incoming"},
    {"a text typed into while another device's text is still arriving replaces it", 253, 3, "31,33,34,37", "A text: only in livesync/incoming"},
    {"two devices save at the same time: a device stays \"being brought up to date\"", 5201, 3, "54,56", "E state 3"},
    {"full disk: a text counts as saved and is gone when the program ends", 56, 2, "1,3,6", "A text: nowhere"},
    {"full disk: a title counts as saved and is gone when the program ends", 1, 3, "1,9,30", "A title: nowhere"},
    {"full disk: Live Sync of the device stays stopped when there is room again", 240, 2, "1,7,11,12", "E state 6, NO_SPACE"},
    {"full disk at the start: the project is not hosted when there is room again", 108, 2, "10,36,39", "E no window: the project did not open"},
    {"the host's folder is put back from an old copy: the newer text goes on all devices", 350, 4, "31,57,58", "A text: nowhere"},
    {"deleted for good: the files stay on the other devices", 65, 3, "34,55,56", "D a folder without an item"},
    {"a mind map's change is not handed over before the project closes", 69, 3, "28", "A mind map: nowhere"},
    {"objects that are not saved yet go when another device's objects arrive", 17, 3, "4,5,6", "A object: nowhere"},
    {"a label that is not saved yet goes when another device's settings arrive", 73, 3, "25,27,28,29,30", "A label: nowhere"},
    {"two hosts meet again: the mind maps of one are gone without a draft", 176, 2, "2,4,5,6,12,14", "A mind map: only in livesync/incoming"},
    {"two hosts meet again: the snapshots of one are gone without a draft", 60, 2, "3,5,7,22,28,29", "A snapshot title: nowhere"},
    {"the date is set back: the device takes no connection any more", 639, 5, "15,18,24,25,41", "E state 5"},
    {"devices that are paired with the old host only do not find the new one", 462, 4, "2,3,21,22,23,29,30,33,34,45,46,47,59,60", "E state 0"},
    {"no announcements in the network: two hosts do not find each other after a new start", 264, 2, "2,3,14,15,23", "E hosts", false},
    {"deleted for good while another device renames the item or puts it elsewhere", 30175, 5, "4,10,11,12,16,17,18,19,20,21,22,23,25,27,28,29,30,31,32,33,34,57,58,59,60", ""},
    {"... or makes a new item in the folder", 50012, 2, "2,6,7,19,23,32,36,39,51,53", ""},
    {"... or draws in the mind map of the document", 72269, 3, "20,27,28,29,30,31,36,38,42,57", ""},
    {"... or goes on writing, and the deletion was not saved yet", 70098, 4, "2,3,4,5,9,10,12,15,17,22,23,24,25,26,31,32,35,36,37,50,60", ""},
    {"a document is moved out of a folder that is deleted for good next", 62043, 5, "3,9,13,14,15,19,24,25,27", ""},
    {"the host ends in the middle of a commit", 30068, 2, "11,12,13,24,25,28", ""},
    {"... and another device goes on as the host", 30172, 2, "31,33,37,38,39,44", ""},
    {"... and more devices meet again", 30035, 5, "1,15,17,28", ""},
    {"the host ends in the middle of a snapshot", 30148, 2, "", ""},
    {"a commit that came with a whole copy was in no list of what this device wrote", 30159, 5, "1,3,4,6,11,12,13,22,24,26,27,28", ""},
    {"a key that waits for its lock when the project closes", 40042, 4, "4,5,6,7,9,46,48,49", ""},
    {"what is left of a refused request was sent after newer ones", 50287, 5, "15,21,24,32,35,45,46,47,48,49", ""},
    {"a mind map that is drawn in while the change from before the start is still on its way", 60278, 4, "4,6,18,19,46", ""},
    {"the host's folder is put back and the host counts on", 50136, 2, "32,34,35,39,43,44,45,46,48,50", ""},
    {"... and the folder is that of a device that became the host later", 70165, 3, "11,13,14,17,18,31,33,35", ""},
    {"... and a device waits with a change to an item that is not there any more", 91033, 3, "5,7,30,34", ""},
    {"... and a device comes back that was cut off in an earlier epoch", 90192, 2, "", ""},
    {"... and the folder is from an earlier epoch than this device knows", 97144, 2, "2,3,4,5,9,11,12,13,14,15,31,34,35,44", ""},
    {"a full drive while the device catches up: it stays behind for good", 71158, 4, "2,3,4,8,9,10,30", ""},
    {"a full drive when two hosts meet: both go on hosting", 71200, 2, "2,47,48,54,56,58,59,60", ""},
    {"a full drive at the end of a handover: both host", 80166, 4, "1,2,3,4,5", ""},
    {"two changes of the host while a device was away: a text is gone without a draft", 72035, 5, "1,3,7,13,14,26,27,29", ""},
    {"a device ends while it catches up and becomes the host: texts are missing", 72176, 2, "1,2,3,10,17,18,19,43,52,53,54,59", ""},
    {"two hosts counted the same number for the same document", 73088, 2, "4,19,21,26,30,41,42,44,47,50,53,54,56,57", ""},
    {"a snapshot while the hosting is handed over: the handover never ends", 91078, 4, "1,2,3,4,10,11,14,17,18,21,22,23,29,30,50", ""},
    {"the hosting changes while a snapshot waits for the host: the program crashed", 95100, 2, "", ""},
    {"a refused request goes on without its refused part: a new title is taken back", 111189, 3, "8,9,11,12,16,17,18,19,23,24,27,40,41,42,43,44,47,49,50,51,52,53,54,55,57", ""},
    {"a device takes over while its connection to the other host is being made: both go on hosting", 110168, 2, "1,2,3,5,6,8,14,19,21,22,24,25,26,27,31,33,34,36,37,41,42,46,49,51,56", ""},
    {"another device takes over before it has the snapshot that the host made for it", 120156, 2, "2,3,4,5,7,9,11,12,13,14,22,24,25,26,27,28,30", ""},
    {"a document deleted for good comes back with another device's text, and is deleted once more", 170012, 3, "3,4,5,7,10,12,16,17,23,25,26,43", ""},
    {"the host's project starts a new day: nobody is told of the new project file", 110144, 2, "4,14,15,16,17,22,23,24,25,26,28,29,30,31,37,38,39,41,51,52,54,56", ""},
    {"typed keys get no answer: the connection fell silent and nobody noticed", 200100, 3, "", ""},
    {"... or the host's disk is full, and a change to a new document is still on its way", 210101, 3, "7,11,13,27,28,29,31", ""},
    {"... or a change to it that another device's writing held up", 14, 4, "3,4,5,8,9,10,28,40,41,42,43,44,46", ""},
    {"... or another document that was asked for in the same request is being written elsewhere", 240027, 3, "7,9,10,12,13", ""},
    {"a full host: this device goes on by itself, also after a new start", 200009, 3, "22,23,24,33,34,40,41,44", ""},
    {"the host ends in the middle of a snapshot: the text does not count as changed", 220291, 3, "8,15,19,39", ""},
    {"the host ends while it hands the hosting over: somebody hosts again", 230325, 3, "2,3,8,9,10,12,13,15,22,24,26,28,38,39,40,42,43,49", ""},
    {"a device whose own disk is full: what it sent is not given up", 240068, 3, "", ""},
    {"a question answered while the host is silent, and the document written in at once: the version that was chosen stays", 280513, 2,
     "54,57,75,77,78,80,84,86,88,90,91,92,93,94,97,98,99,100", "", true, 100},
    {"a device killed when it had just been given the hosting, its lock file still empty: it hosts all the same", 280103, 2, "", "", true, 100},
    {"a device that went on by itself, and ended before it changed anything, takes the hosting that was signed for it", 9029, 5,
     "39,42,44,46,47,48,49,50,52,54,55,60,61,68,71,72,73,75,78,79,89,90,91,92,93,94,95,96,97,98,99,100", "", true, 100},
    {"a device whose whole drive was put back asks each question once", 10057, 5, "2,3,10,25,28,29,35,57", "", true, 100},
    {"two devices meet again, each with a document open that the other one renamed: they do not wait for each other without end", 11042, 5,
     "8,9,11,12,44,46,47,54,56,60,88,90", "", true, 100},
    {"a question is answered and the network falls silent at once: who types into that document gets an answer", 11043, 5,
     "9,11,12,13,15,16,18,19,20,21,22,24,25,26,27,29,30,31,32,36,37,40,41,42,55,58,60,65,69,70,73,75", "", true, 100},
    {"a text whose change waits for a document that another device writes in: who types there gets an answer", 10198, 5,
     "4,5,18,21,22,23,24,26,30,36,41,42,52,53,54,64,65,66,67,68,69,70,71,72,79,80,81,82,83,84,85,86,87", "", true, 100},
    {"two devices take a snapshot of the same text in the same second, each with a title: both titles stay", 700044, 2,
     "21,22,30,32,34,35,38,40", ""},
};

Case caseOf(const Known &k)
{
    Case c;
    c.seed = quint64(k.seed);
    c.devices = k.devices;
    c.announces = k.announces;
    c.steps = k.steps;
    for (const QString &n : QString::fromLatin1(k.only).split(QLatin1Char(','), Qt::SkipEmptyParts))
        c.only << n.toInt();
    return c;
}

void knownFaults(Runner &runner)
{
    int there = 0;
    for (const Known &k : kKnown) {
        const Case c = caseOf(k);
        const Result r = runner.one(c);
        const bool still = std::any_of(r.faults.begin(), r.faults.end(), [&](const QString &f) { return !*k.kind || kindOf(f) == QLatin1String(k.kind); });
        there += still;
        std::printf("%-6s %s\n         %s\n", still ? "THERE" : r.faults.isEmpty() ? "gone" : "OTHER", k.what, qPrintable(commandOf(c)));
        if (!still)
            for (const QString &f : r.faults)
                std::printf("         rule %s\n", qPrintable(f.left(300)));
        std::fflush(stdout);
    }
    std::printf("%d of %d known faults are still there\n", there, int(std::size(kKnown)));
}

// ---- the suite: runs that must hold every rule. Any seed must do; these are the first ones.
constexpr int kSuiteSteps = 40, kSuiteRuns = 60, kSuiteFirst = 1;

void suite(Runner &runner, const QString &mode)
{
    std::printf("== fixed seeds: %d runs of %d steps, 2 to 5 devices\n", kSuiteRuns, kSuiteSteps);
    QHash<QString, int> where;
    for (int seed = kSuiteFirst; seed < kSuiteFirst + kSuiteRuns; ++seed) {
        Case c;
        c.seed = quint64(seed);
        c.replay = replayOf(c.seed);
        c.steps = kSuiteSteps;
        c.devices = 2 + seed % 4;
        c.mode = mode;
        runner.add(c);
    }
    int words = 0, noCause = 0, withCause = 0;
    Result first;
    runner.all([&](const Case &c, const Result &r) {
        if (c.seed == quint64(kSuiteFirst))
            first = r;
        for (auto it = r.where.constBegin(); it != r.where.constEnd(); ++it) {
            where[it.key()] += it.value();
            words += it.value();
        }
        noCause += r.noCause;
        withCause += r.withCause;
        check(r.faults.isEmpty(), QStringLiteral("seed %1, %2 devices: no word lost, one project, nothing hangs").arg(c.seed).arg(c.devices),
              r.faults.isEmpty() ? QString() : commandOf(c) + QStringLiteral("\n      rule ") + r.faults.join(QStringLiteral("\n      rule ")));
        if (!r.faults.isEmpty())
            printSteps(c);
    });
    std::printf("== the faults that were found: %d short runs\n", int(std::size(kKnown)));
    QHash<QString, QString> whats;
    for (const Known &k : kKnown) {
        Case c = caseOf(k);
        c.mode = mode;
        whats.insert(commandOf(c), QString::fromUtf8(k.what));
        runner.add(c);
    }
    runner.all([&](const Case &c, const Result &r) {
        check(r.faults.isEmpty(), whats.value(commandOf(c)), r.faults.isEmpty() ? QString() : commandOf(c) + QStringLiteral("\n      rule ") + r.faults.join(QStringLiteral("\n      rule ")));
    });
    printWhere(where);
    std::printf("      drafts and conflicts: %d with a cause, %d without\n", withCause, noCause);
    check(words > 200, QStringLiteral("the devices wrote something (%1 words)").arg(words));

    std::printf("== the test itself\n");
    Case c;
    c.seed = quint64(kSuiteFirst);
    c.steps = kSuiteSteps;
    c.devices = 2 + kSuiteFirst % 4;
    c.mode = mode;
    const Result again = runner.one(c);
    check(!first.state.isEmpty() && again.state == first.state, QStringLiteral("the same seed makes the same run"), first.state + QStringLiteral(" and ") + again.state);
    const struct {
        const char *plant, *rule, *what;
    } plants[] = {{"word", "A", "a word that is gone from all files is seen (rule A)"},
                  {"differs", "B", "a text that is another one on one device is seen (rule B)"},
                  {"twice", "D", "an item that is in the binder twice is seen (rule D)"}};
    for (const auto &p : plants) {
        Case k = c;
        k.plant = QString::fromLatin1(p.plant);
        const Result r = runner.one(k);
        check(r.rules().contains(QLatin1String(p.rule)), QString::fromLatin1(p.what), r.faults.join(QStringLiteral("; ")));
    }
    Case k = c;
    k.plant = QStringLiteral("word");
    const Result r = runner.one(k);
    const Case s = r.faults.isEmpty() ? k : runner.shorten(k, r, 30);
    check(!s.only.isEmpty() && s.only.size() <= 4, QStringLiteral("a failing run is shortened (%1 of %2 steps left)").arg(s.only.size()).arg(kSuiteSteps), commandOf(s));
}

// ---- a child process: one run

int childMain(QGuiApplication &app, const QHash<QString, QString> &opt)
{
    Q_UNUSED(app);
    const bool prepare = opt.contains(QStringLiteral("prepare"));
    const QString folder = QDir::cleanPath(prepare ? opt.value(QStringLiteral("prepare")) : opt.value(QStringLiteral("one")));
    const int devices = qBound(2, opt.value(QStringLiteral("devices"), QStringLiteral("3")).toInt(), 5);
    const Mode mode = opt.value(QStringLiteral("mode")) == QLatin1String("today") ? Mode::Today : Mode::New;
    g_verbose = opt.contains(QStringLiteral("verbose"));
    if (!net::DeviceIdentity::available() || !net::TlsLink::available()) {
        std::printf("\nRESULT {\"notes\":[\"this build has no Botan TLS\"]}\n");
        return 0;
    }
    QDir().mkpath(folder);
    QString uuid;
    if (!prepare) {
        const QString from = opt.value(QStringLiteral("world"));
        sim::copyTree(from, folder);
        // the world was made at another place: its files name the folders ...
        // ... and the addresses
        QByteArray street;
        QFile f(folder + QLatin1String("/world.json"));
        if (f.open(QIODevice::ReadOnly)) {
            const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
            uuid = o.value(QStringLiteral("uuid")).toString();
            street = o.value(QStringLiteral("street")).toString().toLatin1() + '.';
        }
        const QByteArray ours = sim::addressOf(0).section(QLatin1Char('.'), 0, 2).toLatin1() + '.';
        QDirIterator it(folder, {QStringLiteral("*.json")}, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            QFile j(it.next());
            if (!j.open(QIODevice::ReadWrite))
                continue;
            const QByteArray before = j.readAll();
            QByteArray all = before;
            all.replace(from.toUtf8(), folder.toUtf8());
            all.replace(street, ours);
            if (all == before)
                continue;
            j.resize(0);
            j.seek(0);
            j.write(all);
        }
    }
    World world(folder, devices, mode);
    world.announces = !opt.contains(QStringLiteral("no-announce"));
    sim::watch(60, [&world] { return world.at; });
    if (prepare) {
        const bool ok = world.prepare();
        for (const Fault &f : world.faults)
            std::printf("%s\n", qPrintable(f.what));
        return ok ? 0 : 1;
    }
    QList<int> only;
    for (const QString &n : opt.value(QStringLiteral("only")).split(QLatin1Char(','), Qt::SkipEmptyParts))
        only << n.toInt();
    const QList<Step> steps = chosen(stepsOf(opt.value(QStringLiteral("seed")).toULongLong(), opt.value(QStringLiteral("steps")).toInt(), devices),
                                     opt.value(QStringLiteral("without")), only);
    g_replayMost = opt.value(QStringLiteral("replay")).toInt();
    if (world.begin(uuid)) {
        world.wait(opt.value(QStringLiteral("late")).toInt());
        world.run(steps, opt.value(QStringLiteral("plant")));
    }
    QJsonArray faults, notes;
    for (const Fault &f : world.faults)
        faults << QString(f.rule + QLatin1Char(' ') + f.what);
    for (const QString &n : world.notes)
        notes << n;
    QJsonObject where;
    for (auto it = world.where.constBegin(); it != world.where.constEnd(); ++it)
        where.insert(it.key(), it.value());
    std::printf("\nRESULT %s\n", QJsonDocument(QJsonObject{{"faults", faults},
                                                           {"notes", notes},
                                                           {"where", where},
                                                           {"noCause", world.noCause},
                                                           {"withCause", world.withCause},
                                                           {"notShown", world.notShown},
                                                           {"state", QStringLiteral("%1 ms, trail %2").arg(sim::nowMs()).arg(sim::trail(), 0, 16)}})
                                      .toJson(QJsonDocument::Compact)
                                      .constData());
    std::fflush(stdout);
    ::_Exit(0); // (the devices still run: they end with the process)
}

} // namespace

int main(int argc, char **argv)
{
    sim::prepareProcess(argc, argv);
    QHash<QString, QString> opt;
    for (int i = 1; i < argc; ++i) {
        const QString a = QString::fromLocal8Bit(argv[i]);
        if (!a.startsWith(QLatin1String("--")))
            continue; // (the suite's folder for pictures: there are none)
        const QString name = a.mid(2);
        if (i + 1 < argc && !QString::fromLocal8Bit(argv[i + 1]).startsWith(QLatin1String("--")))
            opt.insert(name, QString::fromLocal8Bit(argv[++i]));
        else
            opt.insert(name, QStringLiteral("1"));
    }
    const bool child = opt.contains(QStringLiteral("one")) || opt.contains(QStringLiteral("prepare"));
    qputenv("QB_NO_UPDATE_CHECK", "1");
    qputenv("QB_LS_STRICT", "0");
    qputenv("QB_LS_SWITCH_ON", "1");
    qputenv("QB_TEST_KEYSTORE", "memory");
    if (child) {
        const QString folder = QDir::cleanPath(opt.contains(QStringLiteral("one")) ? opt.value(QStringLiteral("one")) : opt.value(QStringLiteral("prepare")));
        const QString home = folder + QLatin1String("/home");
        QDir().mkpath(home + QLatin1String("/run"));
        QFile::setPermissions(home + QLatin1String("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        qputenv("HOME", home.toUtf8());
        qputenv("XDG_DATA_HOME", (home + QLatin1String("/data")).toUtf8());
        qputenv("XDG_CONFIG_HOME", (home + QLatin1String("/config")).toUtf8());
        qputenv("XDG_RUNTIME_DIR", (home + QLatin1String("/run")).toUtf8());
        sim::setStreet(opt.value(QStringLiteral("street"), QStringLiteral("1")).toInt());
        sim::begin(opt.value(QStringLiteral("seed"), QStringLiteral("1")).toULongLong());
        sim::App app(argc, argv);
        return childMain(app, opt);
    }

    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    const int cores = qMax(1, QThread::idealThreadCount());
    Runner runner(tmp.path(), opt.value(QStringLiteral("jobs"), QString::number(qMin(4, cores))).toInt());
    runner.verbose = opt.contains(QStringLiteral("verbose"));
    runner.keep = opt.value(QStringLiteral("keep"));
    runner.wanted = opt.value(QStringLiteral("kind"));
    Case c;
    c.mode = opt.value(QStringLiteral("mode"), QStringLiteral("new"));
    c.steps = opt.value(QStringLiteral("steps"), QStringLiteral("60")).toInt();
    c.devices = qBound(2, opt.value(QStringLiteral("devices"), QStringLiteral("3")).toInt(), 5);
    c.plant = opt.value(QStringLiteral("plant"));
    c.without = opt.value(QStringLiteral("without"));
    c.announces = !opt.contains(QStringLiteral("no-announce"));
    c.late = opt.value(QStringLiteral("late")).toInt();
    c.replay = opt.value(QStringLiteral("replay")).toInt();
    for (const QString &n : opt.value(QStringLiteral("only")).split(QLatin1Char(','), Qt::SkipEmptyParts))
        c.only << n.toInt();
    const bool shorten = !opt.contains(QStringLiteral("no-shorten"));

    if (opt.contains(QStringLiteral("seed"))) {
        c.seed = opt.value(QStringLiteral("seed")).toULongLong();
        const Result r = runner.one(c);
        printWhere(r.where);
        std::printf("      %d draft(s) or conflict(s) with a cause, %d without; %d ms\n", r.withCause, r.noCause, r.ms);
        for (const QString &n : r.notes)
            std::printf("      note: %s\n", qPrintable(n));
        if (!r.faults.isEmpty())
            report(runner, c, r, shorten, 300);
        std::printf("%d failure(s)\n", int(r.faults.size()));
        return r.faults.isEmpty() ? 0 : 1;
    }
    if (opt.contains(QStringLiteral("seconds")) || opt.contains(QStringLiteral("count"))) {
        QElapsedTimer t;
        t.start();
        const qint64 limit = opt.value(QStringLiteral("seconds"), QStringLiteral("864000")).toLongLong() * 1000;
        const int count = opt.value(QStringLiteral("count"), QStringLiteral("100000000")).toInt();
        quint64 next = opt.value(QStringLiteral("from"), QStringLiteral("1")).toULongLong();
        int started = 0, bad = 0, noCause = 0, withCause = 0;
        QHash<QString, int> where;
        QList<QPair<Case, Result>> failed;
        QMap<QString, QStringList> kinds; // of faults -> the seeds
        const bool fixedDevices = opt.contains(QStringLiteral("devices"));
        runner.all(
            [&](const Case &k, const Result &r) {
                for (auto it = r.where.constBegin(); it != r.where.constEnd(); ++it)
                    where[it.key()] += it.value();
                noCause += r.noCause;
                withCause += r.withCause;
                if (r.faults.isEmpty())
                    return;
                ++bad;
                failed << qMakePair(k, r);
                QSet<QString> all;
                for (const QString &f : r.faults)
                    all.insert(kindOf(f));
                for (const QString &f : all)
                    kinds[f] << QStringLiteral("%1/%2").arg(k.seed).arg(k.devices);
                std::printf("FAILED rule %-3s %s   %s\n", qPrintable(r.rules()), qPrintable(commandOf(k)), qPrintable(r.faults.first().left(300)));
                std::fflush(stdout);
            },
            [&] {
                if (t.elapsed() >= limit || started >= count)
                    return false;
                Case k = c;
                k.seed = next++;
                if (!k.replay)
                    k.replay = replayOf(k.seed);
                if (!fixedDevices)
                    k.devices = 2 + int(k.seed % 4);
                runner.add(k);
                ++started;
                return true;
            });
        std::printf("%d run(s) in %lld s, %d failed\nwhere the words were found:\n", started, t.elapsed() / 1000, bad);
        printWhere(where);
        std::printf("      drafts and conflicts: %d with a cause, %d without\n", withCause, noCause);
        if (!kinds.isEmpty())
            std::printf("kinds of faults (runs with it; the first ones as seed/devices):\n");
        for (auto it = kinds.constBegin(); it != kinds.constEnd(); ++it)
            std::printf("      %5d  %-50s %s\n", int(it->size()), qPrintable(it.key()), qPrintable(it->mid(0, 10).join(QLatin1Char(' '))));
        if (shorten)
            for (int i = 0; i < failed.size() && i < opt.value(QStringLiteral("shorten"), QStringLiteral("5")).toInt(); ++i)
                report(runner, failed[i].first, failed[i].second, true, 120);
        std::printf("%d failure(s)\n", bad);
        return bad ? 1 : 0;
    }

    if (opt.contains(QStringLiteral("known"))) {
        knownFaults(runner);
        return 0;
    }

    std::printf("== the random test of Live Sync\n");
    if (!net::DeviceIdentity::available() || !net::TlsLink::available())
        std::printf("SKIP  this build has no Botan TLS\n");
    else
        suite(runner, c.mode);
    std::printf("\n%d check(s)\n%d failure(s)\n", total, failures);
    return failures;
}
