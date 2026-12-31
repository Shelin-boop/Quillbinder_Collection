// The system test, 0.99.0: Live Sync as a writer meets it (the family S-F). Every device is a real `quillbinder` program with a data
// folder, a settings folder and a key store of its own, on this machine's own address (127.0.0.1), each on a port of its own and
// without discovery (the test switches QB_LS_PORT, QB_LS_NO_DISCOVERY, QB_LS_PEERS, which the program's own service honors in test
// builds as the service process does). The case clicks in the programs through the system test's driver (driver.cpp, loaded with
// LD_PRELOAD: buttons, menu commands, lists, question boxes, the binder's tips, the editor's text, pictures of the windows); text
// is typed as keys, through the X server (the outside sender) or as key events into the editor, never set. What reached a device
// is read from its folder on disk.
//
//   S-F01  pairing through both windows, sharing, joining, both write in different documents; every change arrives, the binder's
//          marks and the bars say who edits what; both programs closed and started again: the same text everywhere
//   S-F02  Ask to Edit, Decline (the waiting time starts again), Take Over after it: the protective snapshot, and what the holder had
//          typed stands beside the new text, as a question on both devices (0.111.0; before: a recovery draft)
//   S-F03  the host killed while the other device's commits stream in (several points): every file old or new, the project opens,
//          nothing confirmed is lost, what was not confirmed arrives after the restart
//   S-F04  failover with three devices (four in the full profile), the old host's return: what it wrote while it was apart is in the
//          project; the chapter that was written on both sides is asked about; the handback after a minute in step
//   S-F05  Remove a device (AU-11) and Stop Sharing (AU-17): the others keep their copies as projects of their own; a removed
//          device can no longer join
//   S-F06  Live Sync off: a shared project opens read-only, nothing listens (ss, or /proc/net where ss is missing), no service
//   S-F07  an encrypted project shared and hosted again after a restart (AU-13): its files stay encrypted on disk
//   S-F08  one chapter written on two devices (a takeover): the question on both, compared, and Keep Both through the window
//   A-L01  (Android 0.111.0) a shared project on a tablet that Android puts away: ended there, the screen off, the connection gone
//          meanwhile, the host put away
//   A-L02  (Android 0.112.0) a Quillbinder server asks a tablet to open the locks of its encrypted projects: at home the tablet does it by
//          itself, an Emergency Opening is asked for when the program is in front again, never while it is put away
//   S-F16  (0.111.0) a device away from home: it writes alone, is closed and opened again there, and meets the other one again
// Windows 0.106.0 (item 302): on Windows too. The driver is qbdriver.dll there, which a test build of the program loads when
// QB_TEST_PRELOAD names it (core/TestPreload.h); a device's folders are its data folder (QB_DATA_DIR: settings in its folder
// "settings", Live Sync in "livesync"); processes are read through plat::processes, a port by connecting to it (takesConnections).
#include "cs.h"
#include "wl_fake_input.h"

#include "core/Addons.h"
#include "core/Snapshots.h"
#include "core/collab/ServerLocks.h"
#include "core/collab/Service.h"
#include "core/collab/LocalLink.h"
#include "core/collab/Registry.h"
#include "core/collab/net/DeviceIdentity.h"
#include "core/collab/net/Discovery.h"
#include "core/collab/net/PeerStore.h"
#include "core/crypto/KeyFolder.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/Vault.h"
#include "core/crypto/Wallet.h"
#include "text/TextUtil.h"

#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QProcess>
#include <QTemporaryDir>
#include <QRegularExpression>
#include <QSettings>
#include <QSslCertificate>
#include <QStandardPaths>
#include <QSslKey>
#include <QNetworkInterface>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTextDocument>

#include <algorithm>
#include <memory>
#include <random>

namespace cs {

namespace col = qb::collab;
namespace qc = qb::crypto;
namespace kf = qb::crypto::keyfolder;

namespace {

const QByteArray kRunPass = "correct horse battery staple again";   // the run's keys (cs_enc099.cpp)

// ---------------------------------------------------------------- a device: a real program with its own folders

struct Dev {
    QString name;                 // the device's name, as the others see it
    QString root, home, data, config, lsdir, keys, log, own;
    quint16 port = 0;
    QString id, instance;
    QByteArray spki;
    QProcess *proc = nullptr;
    QLocalSocket *sock = nullptr;
    qint64 pid = 0;
    QByteArray passphrase;        // typed when the program asks for a key's passphrase (S-F07)
    bool switches = true;         // the suites' Live Sync switches (S-F06 starts without them)
    bool putAway = false;         // (Android 0.111.0) Android puts this program away as it does the app itself (A-L01): ChildActivity5
    // rc8 (items 272 to 274): a device on another computer, reached through the system test's agent there (remoteAgent())
    QTcpSocket *agent = nullptr;
    // rc8 (S-F15): the driver's socket when the program is not the process the case started (a released AppImage)
    QString drvName;
};

// (Windows 0.106.0) the device's settings file: <settings folder>/Quillbinder/Quillbinder.conf on Linux, .ini on Windows (the
// program's IniFormat in data\settings)
QString confFile(const Dev &d)
{
    return d.config + QStringLiteral("/Quillbinder/Quillbinder") + QLatin1String(plat::isWindows ? ".ini" : ".conf");
}

// (Windows 0.106.0) which processes belong to a device: Linux HOME=<home>, Windows QB_DATA_DIR=<data folder>, as env() sets them
QString homeEntry(const Dev &d)
{
    return plat::homeVariable() + QLatin1Char('=') + (plat::isWindows ? QDir::toNativeSeparators(d.data + QStringLiteral("/Quillbinder")) : d.home);
}

// a question to the agent of another computer: one JSON line each way
QJsonObject agentLine(QTcpSocket *s, const QJsonObject &q, int ms)
{
    if (!s || s->state() != QAbstractSocket::ConnectedState)
        return {{"ok", false}, {"error", "no agent"}};
    s->readAll(); // (an answer that came too late for its question)
    s->write(QJsonDocument(q).toJson(QJsonDocument::Compact) + '\n');
    s->flush();
    if (!waitFor([&] { return s->canReadLine() || s->state() != QAbstractSocket::ConnectedState; }, ms) || !s->canReadLine())
        return {{"ok", false}, {"error", "no answer from the agent"}};
    return QJsonDocument::fromJson(s->readLine()).object();
}

bool ok(const QJsonObject &o) { return o.value(QStringLiteral("ok")).toBool(); }

// (Android 0.109.0) the agent can hold several devices: a question names the one it is about
QJsonObject agentCall(Dev &d, QJsonObject q, int ms = 30000)
{
    if (!q.contains(QStringLiteral("dev")))
        q.insert(QStringLiteral("dev"), d.name);
    return agentLine(d.agent, q, ms);
}

// (Android 0.109.0) the run's second tablet for the Live Sync cases of two programs (S-F01, S-F02, S-F03, S-F08, S-F09): two
// programs on one tablet never reached each other (the run of 2026-12-20 on 7dae8d4: the right keys, ports and addresses, nothing
// reachable), so the case's second program runs on the second tablet, through its agent, as two writers' computers do. A folder
// there is written with "partner:" before its path; the helpers that read folders ask the agent for it.
QTcpSocket *g_partner = nullptr; // the case's connection to the agent (its Fleet holds it)
const QString kThere = QStringLiteral("partner:");
bool isThere(const QString &path) { return path.startsWith(kThere); }
QString herePart(const QString &path) { return isThere(path) ? path.mid(kThere.size()) : path; }
QJsonObject partnerCall(const QJsonObject &q, int ms = 60000) { return agentLine(g_partner, q, ms); }

struct Made {
    QString folder, file, ch1, ch2, ch3;
};

quint16 freePort()
{
    QTcpServer s;
    s.listen(QHostAddress::LocalHost, 0);
    return s.serverPort();
}

// a project with three chapters, saved and closed
Made makeProject(const QString &parent, const QString &title)
{
    Made m;
    QDir().mkpath(parent);
    QString err;
    auto p = Project::create(parent, title, &err);
    if (!p) {
        check(false, QStringLiteral("(the project \"%1\" is made)").arg(title), err);
        return m;
    }
    BinderModel *model = p->model();
    BinderItem *a = model->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter One"));
    BinderItem *b = model->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter Two"));
    BinderItem *c = model->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter Three"));
    m.ch1 = a->id;
    m.ch2 = b->id;
    m.ch3 = c->id;
    p->docs()->text(a->id)->setPlainText(QStringLiteral("The first chapter begins here."));
    p->docs()->text(b->id)->setPlainText(QStringLiteral("The second chapter begins here."));
    p->docs()->text(c->id)->setPlainText(QStringLiteral("The third chapter begins here."));
    p->save(&err);
    m.folder = p->folderPath();
    p.reset();
    m.file = Project::resolveProjectFile(m.folder);
    return m;
}

// words a writer types: letters, spaces, commas and full stops, paragraphs (nothing a Markdown file writes differently)
QString wordsText(quint32 seed, int chars)
{
    QString out;
    quint32 s = seed;
    while (out.size() < chars) {
        for (const QString &p : atParagraphs(s++, 120)) {
            QString clean;
            for (QChar c : p)
                if (c.isLetter() && c.unicode() < 128)
                    clean += c;
                else if (c == QLatin1Char(' ') || c == QLatin1Char(',') || c == QLatin1Char('.'))
                    clean += c;
            clean = clean.simplified();
            if (clean.isEmpty())
                continue;
            out += clean + QLatin1Char('\n');
            if (out.size() >= chars)
                break;
        }
    }
    out = out.left(chars);
    while (out.endsWith(QLatin1Char(' ')) || out.endsWith(QLatin1Char('\n')))
        out.chop(1);
    return QLatin1Char('\n') + out; // (a paragraph of its own after the text that is there)
}

// whitespace of any kind as one space (a Markdown file wraps and separates paragraphs by blank lines)
QString norm(const QString &s)
{
    QString t = s;
    t.replace(QChar(QChar::ParagraphSeparator), QLatin1Char(' '));
    t.replace(QChar(QChar::LineSeparator), QLatin1Char(' '));
    return t.simplified();
}

// a file's bytes, read through the vault (an encrypted project's files are read decrypted with the run's keys)
QByteArray fileBytes(const QString &path)
{
    if (isThere(path))
        return QByteArray::fromBase64(partnerCall({{"op", "file"}, {"path", herePart(path)}}).value(QStringLiteral("bytes")).toString().toLatin1());
    QByteArray b;
    if (qb::vault::readFile(path, &b))
        return b;
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

// the text of a document as the file on disk holds it (normalized)
QString rawDoc(const QString &folder, const QString &docId)
{
    if (isThere(folder))
        return partnerCall({{"op", "doc"}, {"folder", herePart(folder)}, {"docId", docId}}).value(QStringLiteral("text")).toString();
    return norm(QString::fromUtf8(fileBytes(folder + QStringLiteral("/content/") + docId + QStringLiteral("/text.md"))));
}

// the plain text of a document as the next start reads it: a copy of the folder, opened
QString textOnDisk(const QString &folder, const QString &docId, QString *error = nullptr)
{
    if (isThere(folder)) {
        const QJsonObject o = partnerCall({{"op", "text"}, {"folder", herePart(folder)}, {"docId", docId}}, 120000);
        if (error && !o.value(QStringLiteral("error")).toString().isEmpty())
            *error = o.value(QStringLiteral("error")).toString();
        return o.value(QStringLiteral("text")).toString();
    }
    static int n = 0;
    const QString copy = ctx().work + QStringLiteral("/read-%1/%2").arg(++n).arg(QFileInfo(folder).fileName());
    copyTree(folder, copy);
    QString err;
    auto p = Project::open(Project::resolveProjectFile(copy), &err);
    QString t;
    if (p && p->item(docId))
        t = p->docs()->text(docId)->toPlainText();
    else if (error)
        *error = err.isEmpty() ? QStringLiteral("no document %1").arg(docId) : err;
    p.reset();
    QDir(QFileInfo(copy).absolutePath()).removeRecursively();
    return t;
}

// every file below a folder, as text (normalized), for "is it anywhere there?"
QString allFilesText(const QString &folder)
{
    if (isThere(folder))
        return partnerCall({{"op", "all"}, {"folder", herePart(folder)}}, 120000).value(QStringLiteral("text")).toString();
    QString all;
    QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next();
        if (QFileInfo(f).size() > 8 * 1024 * 1024)
            continue;
        all += QString::fromUtf8(fileBytes(f)) + QLatin1Char(' ');
    }
    return norm(all);
}

// the snapshot titles of a document (a plain look at a copy of the folder)
QStringList snapshotTitlesOf(const QString &folder, const QString &docId)
{
    if (isThere(folder)) {
        QStringList l;
        for (const QJsonValue &v : partnerCall({{"op", "snaps"}, {"folder", herePart(folder)}, {"docId", docId}}, 120000).value(QStringLiteral("titles")).toArray())
            l << v.toString();
        return l;
    }
    static int n = 0;
    const QString copy = ctx().work + QStringLiteral("/snaps-%1/%2").arg(++n).arg(QFileInfo(folder).fileName());
    copyTree(folder, copy);
    QStringList l;
    QString err;
    if (auto p = Project::open(Project::resolveProjectFile(copy), &err))
        for (const Snapshot &s : snapshots::list(p.get(), docId))
            l << s.title;
    QDir(QFileInfo(copy).absolutePath()).removeRecursively();
    return l;
}

col::RegistryEntry entryOf(const Dev &d, const QString &uuid)
{
    col::RegistryEntry e;
    if (d.agent) { // (another computer: its agent reads the entry there)
        const QJsonObject o = agentCall(const_cast<Dev &>(d), {{"op", "entry"}, {"uuid", uuid}});
        e.folder = o.value(QStringLiteral("folder")).toString();
        e.access = o.value(QStringLiteral("access")).toObject();
        e.host = o.value(QStringLiteral("host")).toBool();
        e.epoch = o.value(QStringLiteral("epoch")).toInteger();
        e.hostDeviceId = o.value(QStringLiteral("hostDeviceId")).toString();
        return e;
    }
    col::Registry r(d.lsdir);
    r.find(uuid, &e);
    return e;
}

// ---------------------------------------------------------------- the fleet: the devices of one case

class Fleet
{
public:
    ~Fleet()
    {
        for (auto &d : devs)
            if (d->proc) {
                if (d->proc->state() != QProcess::NotRunning) {
                    plat::killHard(d->proc->processId());
                    d->proc->waitForFinished(5000);
                }
                delete d->proc;
                d->proc = nullptr;
            }
        for (auto &d : devs)
            delete d->sock;
        if (partner) { // (the agent closes its devices and waits for the next case)
            agentLine(partner.get(), {{"op", "reset"}}, 90000);
            partner->disconnectFromHost();
            if (g_partner == partner.get())
                g_partner = nullptr;
        }
    }

    // (Android 0.109.0) where a device's program runs: here, or on the run's second tablet when there is one (QB_CS_PARTNER, the
    // Android script gives it to the cases that ask for it); without the second tablet it runs here, as before
    enum Place { Here, OnPartner };

    // a device's folder (its home, its data, its own project)
    static QString rootOf(const QString &name) { return ctx().work + QLatin1Char('/') + ctx().id.toLower() + QLatin1Char('-') + name.toLower(); }

    Dev &add(const QString &name, Place place = Here)
    {
        if (place == OnPartner && !qEnvironmentVariableIsEmpty("QB_CS_PARTNER") && connectPartner()) {
            auto d = std::make_unique<Dev>();
            d->name = name;
            d->agent = partner.get();
            d->switches = false;   // Live Sync as installed there: its own port, its discovery
            d->port = col::kDefaultPort;
            const bool added = ok(agentCall(*d, {{"op", "add"}, {"name", name}, {"switches", false}, {"liveSync", true}}));
            check(added, QStringLiteral("%1 runs on the second tablet").arg(name));
            // the devices here as installed too: two computers in one network find each other so
            for (auto &o : devs)
                if (!o->agent) {
                    o->switches = false;
                    o->port = col::kDefaultPort;
                }
            split = true;
            devs.push_back(std::move(d));
            return *devs.back();
        }
        auto d = std::make_unique<Dev>();
        d->name = name;
        d->root = rootOf(name);
        d->home = d->root + QStringLiteral("/home");
        d->data = d->home + QStringLiteral("/.local/share");
        // (Windows 0.106.0) the settings folder: XDG_CONFIG_HOME on Linux; on Windows "settings" in the data folder (QB_DATA_DIR)
        d->config = plat::isWindows ? d->data + QStringLiteral("/Quillbinder/settings") : d->home + QStringLiteral("/.config");
        d->lsdir = d->data + QStringLiteral("/Quillbinder/livesync");
        d->keys = d->root + QStringLiteral("/keys.json");
        d->log = ctx().dir + QLatin1Char('/') + name.toLower() + QStringLiteral(".log");
        d->port = freePort();
        QDir().mkpath(d->lsdir);
        QDir().mkpath(d->config + QStringLiteral("/Quillbinder"));
        // the settings of the case (no corrections while typing, the light theme ...), then Live Sync on with the device's name
        const QString mine = QSettings().fileName();
        copyTree(QFileInfo(mine).absolutePath(), d->config + QStringLiteral("/Quillbinder"));
        setLiveSync(*d, true);
        d->own = makeProject(d->root + QStringLiteral("/own"), name + QStringLiteral(" Notes")).file;
        if (split) {
            d->switches = false;
            d->port = col::kDefaultPort;
        }
        devs.push_back(std::move(d));
        return *devs.back();
    }

    // the address at which `to`'s program is reached from `from`'s: the second tablet's address in the shared Wi-Fi, this tablet's
    // there (QB_CS_SELF), or this computer itself
    QString addressOf(const Dev &to, const Dev &from) const
    {
        if (to.agent && !from.agent)
            return partnerHost + QLatin1Char(':') + QString::number(to.port);
        if (!to.agent && from.agent)
            return qEnvironmentVariable("QB_CS_SELF") + QLatin1Char(':') + QString::number(to.port);
        return QStringLiteral("127.0.0.1:%1").arg(to.port);
    }

    // whether `holder` keeps `other` as paired (its peer store, there through the agent)
    bool keepsPaired(Dev &holder, const Dev &other)
    {
        const QByteArray pin = col::net::DeviceIdentity::pinOfPublicKey(other.spki);
        if (holder.agent)
            return ok(agentCall(holder, {{"op", "paired"}, {"pin", QString::fromLatin1(pin.toBase64())}}));
        return col::net::PeerStore(holder.lsdir).contains(pin);
    }

    // Live Sync on or off in a device's settings (as File > Options > Live Sync leaves them)
    static void setLiveSync(Dev &d, bool on)
    {
        QSettings s(confFile(d), QSettings::IniFormat);
        s.setValue(QStringLiteral("livesync/enabled"), on);
        s.setValue(QStringLiteral("livesync/deviceName"), d.name);
        s.sync();
    }

    QMap<QString, QString> env(const Dev &d, bool program) const
    {
        QMap<QString, QString> e;
        e.insert(QStringLiteral("HOME"), d.home);
        e.insert(QStringLiteral("XDG_DATA_HOME"), d.data);
        e.insert(QStringLiteral("XDG_CONFIG_HOME"), d.config);
        // (Android 0.109.0) on the tablet too, named here: a data folder the case process carries would go to every device
        // (S-F14: the voice put into the device's folder was "not there")
        if (plat::isAndroid)
            e.insert(QStringLiteral("QB_DATA_DIR"), d.data + QStringLiteral("/Quillbinder"));
        if (plat::isWindows) { // (Windows 0.106.0) the program keeps its settings, Live Sync and keys in its data folder there
            e.insert(QStringLiteral("QB_DATA_DIR"), QDir::toNativeSeparators(d.data + QStringLiteral("/Quillbinder")));
            // (a program without a console sends Qt's messages to the debugger there: into the device's log, as on Linux)
            e.insert(QStringLiteral("QT_FORCE_STDERR_LOGGING"), QStringLiteral("1"));
        }
        e.insert(QStringLiteral("QB_TEST_KEYSTORE"), QStringLiteral("file:") + d.keys);
        e.insert(QStringLiteral("QB_DEVICE_NAME"), d.name);
        e.insert(QStringLiteral("QB_NO_UPDATE_CHECK"), QStringLiteral("1"));
        e.insert(QStringLiteral("QB_LS_STRICT"), QStringLiteral("0"));
        if (d.switches) {
            e.insert(QStringLiteral("QB_LS_PORT"), QString::number(d.port));
            e.insert(QStringLiteral("QB_LS_NO_DISCOVERY"), QStringLiteral("1"));
            e.insert(QStringLiteral("QB_LS_BLOCK"), QStringLiteral("1"));
            QStringList peers;
            for (const auto &o : devs)
                if (o.get() != &d && !o->id.isEmpty())
                    peers << QStringLiteral("%1=127.0.0.1:%2").arg(o->id).arg(o->port);
            e.insert(QStringLiteral("QB_LS_PEERS"), peers.join(QLatin1Char(';')));
        }
        if (program) {
            e.insert(QStringLiteral("QB_NO_DIALOGS"), QStringLiteral("1"));
            e.insert(QStringLiteral("QB_SKIP_FIRST_START"), QStringLiteral("1"));
            e.insert(QStringLiteral("QB_NO_WELCOME"), QStringLiteral("1"));
            e.insert(QStringLiteral("QB_CS_DRIVER"), QStringLiteral("1"));
            const QMap<QString, QString> pre = plat::preloadEnv(plat::preloadLibrary(ctx().buildDir, QStringLiteral("qbdriver")));
            for (auto i = pre.begin(); i != pre.end(); ++i)
                e.insert(i.key(), i.value());
        }
        return e;
    }

    // every device gets its key and its id: a service process of the device, started once (it ends at once when idle)
    bool identities()
    {
        bool all = true;
        QStringList why;   // (Android 0.106.0, the Android phase: S-F03 failed here on the tablet without a word) each device's state
        for (auto &dp : devs) {
            Dev &d = *dp;
            if (d.agent) { // (on the second tablet: its agent makes the key there)
                const QJsonObject o = agentCall(d, {{"op", "identity"}}, 60000);
                d.id = o.value(QStringLiteral("id")).toString();
                d.instance = o.value(QStringLiteral("instance")).toString();
                d.spki = QByteArray::fromBase64(o.value(QStringLiteral("spki")).toString().toLatin1());
                all = all && !d.id.isEmpty();
                if (d.id.isEmpty())
                    why << QStringLiteral("%1 (on the second tablet): %2").arg(d.name, QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)).left(300));
                continue;
            }
            QProcess p;
            QProcessEnvironment pe = QProcessEnvironment::systemEnvironment();
            const QMap<QString, QString> e = env(d, false);
            for (auto i = e.begin(); i != e.end(); ++i)
                pe.insert(i.key(), i.value());
            pe.insert(QStringLiteral("QB_LS_SWITCH_ON"), QStringLiteral("1"));
            pe.insert(QStringLiteral("QB_LS_IDLE_MS"), QStringLiteral("300"));
            pe.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("offscreen"));
            pe.remove(QStringLiteral("APPIMAGE"));
            p.setProcessEnvironment(pe);
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.setStandardOutputFile(d.log, QIODevice::Append);
            p.start(plat::programPath(ctx().buildDir), {QStringLiteral("--live-sync-service")});
            waitFor([&] { return p.state() == QProcess::NotRunning; }, 30000);
            const bool ended = p.state() == QProcess::NotRunning;
            if (!ended) {
                outsideSteps({QStringLiteral("stacks")}, 90000);
                p.kill();
                p.waitForFinished(3000);
            }
            const QJsonObject o = QJsonDocument::fromJson(fileBytes(d.lsdir + QStringLiteral("/device.json"))).object();
            const QByteArray cert = QByteArray::fromBase64(o.value(QStringLiteral("cert")).toString().toLatin1());
            d.instance = o.value(QStringLiteral("instance")).toString();
            d.spki = QSslCertificate(cert, QSsl::Der).publicKey().toDer();
            if (!d.spki.isEmpty())
                d.id = col::net::DeviceIdentity::deviceIdOfPin(col::net::DeviceIdentity::pinOfPublicKey(d.spki));
            all = all && !d.id.isEmpty();
            if (d.id.isEmpty())
                why << QStringLiteral("%1: %2, %3 (%4); its log: %5").arg(d.name, ended ? QStringLiteral("the service ended") : QStringLiteral("the service did not end in 30 s"),
                                                                      o.isEmpty() ? QStringLiteral("no device.json") : QStringLiteral("device.json without a key"),
                                                                      d.lsdir, readText(d.log).right(300).simplified());
        }
        check(all, QStringLiteral("every device has its key and its id (a data folder of its own each)"), why.join(QLatin1String(" | ")));
        return all;
    }

    // the devices were paired before (every one with every other), as Pair a Device leaves it
    void pairAll()
    {
        for (size_t i = 0; i < devs.size(); ++i) {
            auto &a = devs[i];
            for (size_t j = 0; j < devs.size(); ++j) {
                auto &b = devs[j];
                if (a == b)
                    continue;
                col::net::PeerRecord r;
                r.pin = col::net::DeviceIdentity::pinOfPublicKey(b->spki);
                r.publicKey = b->spki;
                r.name = b->name;
                r.instanceId = b->instance;
                r.pairedAt = QDateTime::currentSecsSinceEpoch();
                // the two keys of this pairing (0.100.0: one made by each side; the same on both sides by the order of the pair)
                const auto key = [](size_t from, size_t to) {
                    return QCryptographicHash::hash(QByteArray("cs-key-") + QByteArray::number(qulonglong(from)) + '>' + QByteArray::number(qulonglong(to)), QCryptographicHash::Sha256).left(16);
                };
                r.myKey = key(i, j);
                r.discoveryKey = key(j, i);
                if (a->agent) // (the second tablet's device: its agent writes the record there)
                    check(ok(agentCall(*a, {{"op", "pair"}, {"pin", QString::fromLatin1(r.pin.toBase64())}, {"spki", QString::fromLatin1(r.publicKey.toBase64())},
                                            {"name", r.name}, {"instance", r.instanceId}, {"myKey", QString::fromLatin1(r.myKey.toBase64())},
                                            {"discoveryKey", QString::fromLatin1(r.discoveryKey.toBase64())}})),
                          QStringLiteral("%1 on the second tablet keeps %2 as paired").arg(a->name, b->name));
                else
                    col::net::PeerStore(a->lsdir).add(r);
            }
        }
    }

    std::vector<std::unique_ptr<Dev>> devs;
    bool split = false;        // a device runs on the second tablet: Live Sync as installed on all
    QString partnerHost;       // the second tablet's address

private:
    std::unique_ptr<QTcpSocket> partner;

    bool connectPartner()
    {
        if (partner && partner->state() == QAbstractSocket::ConnectedState)
            return true;
        const QString where = qEnvironmentVariable("QB_CS_PARTNER");
        const int colon = where.lastIndexOf(QLatin1Char(':'));
        partnerHost = where.left(colon);
        const quint16 port = quint16(where.mid(colon + 1).toUInt());
        partner = std::make_unique<QTcpSocket>();
        const bool reached = waitFor([&] {
            if (partner->state() == QAbstractSocket::ConnectedState)
                return true;
            partner->abort();
            partner->connectToHost(partnerHost, port);
            partner->waitForConnected(2000);
            return partner->state() == QAbstractSocket::ConnectedState;
        }, 120000);
        check(reached, QStringLiteral("the second tablet's agent answers (%1)").arg(where), partner->errorString());
        if (!reached) {
            partner.reset();
            return false;
        }
        g_partner = partner.get();
        return true;
    }
};

// ---------------------------------------------------------------- talking to a program's driver

QJsonObject call(Dev &d, const QJsonObject &q, int ms = 15000)
{
    if (d.agent)
        return agentCall(d, {{"op", "drv"}, {"q", q}, {"ms", ms}}, ms + 5000);
    if (!d.sock || d.sock->state() != QLocalSocket::ConnectedState)
        return {{"ok", false}, {"error", "no driver"}};
    d.sock->readAll(); // (an answer that came too late for its question)
    d.sock->write(QJsonDocument(q).toJson(QJsonDocument::Compact) + '\n');
    d.sock->flush();
    if (!waitFor([&] { return d.sock->canReadLine() || d.sock->state() != QLocalSocket::ConnectedState; }, ms) || !d.sock->canReadLine())
        return {{"ok", false}, {"error", "no answer"}};
    return QJsonDocument::fromJson(d.sock->readLine()).object();
}

// (Android 0.109.0) the short form of a device's key as the case read it, as the program shows its own (Service::fingerprint)
QString keyPrint(const Dev &d)
{
    if (d.spki.isEmpty())
        return QStringLiteral("no key read");
    const QByteArray h = col::net::DeviceIdentity::pinOfPublicKey(d.spki).left(8).toHex().toUpper();
    QStringList parts;
    for (int i = 0; i + 4 <= h.size(); i += 4)
        parts << QString::fromLatin1(h.mid(i, 4));
    return parts.join(QLatin1Char(' '));
}

QJsonObject op(Dev &d, const char *name, QJsonObject args = {})
{
    args.insert(QStringLiteral("op"), QLatin1String(name));
    return call(d, args);
}

bool click(Dev &d, const QString &name, const QString &in = QString()) { return ok(op(d, "click", {{"name", name}, {"in", in}})); }
bool trigger(Dev &d, const QString &action) { return ok(op(d, "trigger", {{"name", action}})); }

bool hasWindow(Dev &d, const QString &name)
{
    for (const QJsonValue &v : op(d, "windows").value(QStringLiteral("windows")).toArray()) {
        const QJsonObject w = v.toObject();
        if (w.value(QStringLiteral("name")).toString() == name || w.value(QStringLiteral("class")).toString() == name || w.value(QStringLiteral("title")).toString() == name)
            return true;
    }
    return false;
}

bool waitWindow(Dev &d, const QString &name, int ms = 10000) { return waitFor([&] { return hasWindow(d, name); }, ms); }

QString propOf(Dev &d, const QString &name, const char *prop)
{
    return op(d, "prop", {{"name", name}, {"prop", QLatin1String(prop)}}).value(QStringLiteral("value")).toString();
}

QString buttonText(Dev &d) { return propOf(d, QStringLiteral("liveSyncButton"), "text"); }
// (0.111.0: "Everything sent" while another device has everything)
bool upToDate(const QString &text) { return text == QLatin1String("Up to date") || text == QLatin1String("Everything sent"); }
QString buttonTip(Dev &d) { return propOf(d, QStringLiteral("liveSyncButton"), "toolTip"); }

// the bars over the editor: name -> text ("barReadOnly", "barAsked", "barWaiting" ...)
QMap<QString, QString> barsOf(Dev &d)
{
    QMap<QString, QString> m;
    for (const QJsonValue &v : op(d, "texts", {{"name", "bar*"}}).value(QStringLiteral("texts")).toArray()) {
        const QJsonObject o = v.toObject();
        const QString n = o.value(QStringLiteral("name")).toString();
        if (n.endsWith(QLatin1String("Text")) && o.value(QStringLiteral("class")).toString() == QLatin1String("QLabel"))
            m.insert(n.chopped(4), o.value(QStringLiteral("text")).toString());
    }
    return m;
}

bool barButton(Dev &d, const QString &name) { return ok(op(d, "find", {{"name", name}})); }

// the binder's rows: title -> the tips a writer sees on the row
QMap<QString, QStringList> marksOf(Dev &d)
{
    QMap<QString, QStringList> m;
    for (const QJsonValue &v : op(d, "binder").value(QStringLiteral("rows")).toArray()) {
        const QJsonObject o = v.toObject();
        QStringList tips;
        for (const QJsonValue &t : o.value(QStringLiteral("tips")).toArray())
            tips << t.toString();
        m.insert(o.value(QStringLiteral("title")).toString(), tips);
    }
    return m;
}

bool tipHas(const QMap<QString, QStringList> &m, const QString &title, const QString &part)
{
    for (const QString &t : m.value(title))
        if (t.contains(part))
            return true;
    return false;
}

bool showOn(Dev &d, const QString &title)
{
    const QJsonObject a = op(d, "show", {{"title", title}});
    const bool shown = ok(a);
    if (!shown)   // (Android 0.109.0) why, in the case's log
        std::printf("      (%s could not show \"%s\": %s)\n", qPrintable(d.name), qPrintable(title),
                    qPrintable(a.value(QStringLiteral("why")).toString() + QLatin1Char(' ') + a.value(QStringLiteral("error")).toString()));
    settle(500);
    return shown;
}

QString editorText(Dev &d, bool *readOnly = nullptr)
{
    const QJsonObject o = op(d, "editor");
    if (readOnly)
        *readOnly = o.value(QStringLiteral("readOnly")).toBool();
    return o.value(QStringLiteral("text")).toString();
}

bool typeOn(Dev &d, const QString &text, int ms = 110, int pauseEvery = 0, int pauseMs = 0)
{
    return ok(op(d, "type", {{"text", text}, {"ms", ms}, {"pauseEvery", pauseEvery}, {"pauseMs", pauseMs}}));
}

int typedOn(Dev &d, QString *typed = nullptr, bool stop = false)
{
    const QJsonObject o = op(d, "typing", {{"stop", stop}});
    if (typed)
        *typed = o.value(QStringLiteral("text")).toString();
    return o.value(QStringLiteral("typed")).toInt();
}

bool waitTyped(Dev &d, int ms) { return waitFor([&] { return !op(d, "typing").value(QStringLiteral("running")).toBool(); }, ms); }

void grabOn(Dev &d, const QString &label, const QString &in = QString())
{
    op(d, "grab", {{"file", ctx().dir + QLatin1Char('/') + ctx().id.toLower() + QLatin1Char('-') + label + QStringLiteral(".png")}, {"in", in}});
}

// answers a passphrase question of the program (an encrypted project), when one is open
bool answerUnlock(Dev &d)
{
    if (d.passphrase.isEmpty() || !hasWindow(d, QStringLiteral("unlockDialog")))
        return false;
    return ok(op(d, "lineEdit", {{"name", "unlockPassphrase"}, {"text", QString::fromUtf8(d.passphrase)}, {"enter", true}, {"in", "unlockDialog"}}));
}

bool connectDriver(Dev &d, int ms)
{
    delete d.sock;
    d.sock = new QLocalSocket;
    QString name = d.drvName.isEmpty() ? QStringLiteral("qbdrv-%1").arg(d.pid) : d.drvName;
    QElapsedTimer t;
    t.start();
    while (t.elapsed() < ms) {
        if (!d.proc || d.proc->state() == QProcess::NotRunning)
            return false;
        // (Android 0.106.0) the second process behind the launcher, asked again: its number is known only once it runs (cs_plat.cpp)
        if (d.drvName.isEmpty()) {
            d.pid = plat::pidOf(d.proc);
            name = QStringLiteral("qbdrv-%1").arg(d.pid);
        }
        d.sock->connectToServer(name);
        if (waitFor([&] { return d.sock->state() == QLocalSocket::ConnectedState || d.sock->state() == QLocalSocket::UnconnectedState; }, 1000)
            && d.sock->state() == QLocalSocket::ConnectedState)
            return true;
        d.sock->abort();
        settle(300);
    }
    return false;
}

// the program of a device starts (with a project, or with the device's own); true once its driver can be reached (rc8: S-Q01
// answers the windows of the start itself)
bool spawn(Fleet &f, Dev &d, const QString &open)
{
    if (d.proc) {
        delete d.proc;
        d.proc = nullptr;
    }
    auto *p = new QProcess;
    QProcessEnvironment pe = QProcessEnvironment::systemEnvironment();
    const QMap<QString, QString> e = f.env(d, true);
    for (auto i = e.begin(); i != e.end(); ++i)
        pe.insert(i.key(), i.value());
    pe.remove(QStringLiteral("APPIMAGE"));
    if (d.putAway)
        pe.insert(QStringLiteral("QB_CHILD_PAUSES"), QStringLiteral("1")); // (tests/android/childlauncher.cpp)
    if (!d.switches)
        for (const char *k : {"QB_LS_PORT", "QB_LS_NO_DISCOVERY", "QB_LS_PEERS", "QB_LS_BLOCK", "QB_LS_SWITCH_ON"})
            pe.remove(QLatin1String(k));
    // (Windows 0.106.0, item 302) both sides on one computer (Windows' run of S-F11 and S-F13): the agent's device on its own
    // port, which remoteAgent() was given, also when it runs as installed
    if (!qEnvironmentVariableIsEmpty("QB_CS_AGENT_LSPORT"))
        pe.insert(QStringLiteral("QB_LS_PORT"), qEnvironmentVariable("QB_CS_AGENT_LSPORT"));
    p->setProcessEnvironment(pe);
    plat::prepareChild(p);
    p->setProcessChannelMode(QProcess::MergedChannels);
    p->setStandardOutputFile(d.log, QIODevice::Append);
    p->start(plat::programPath(ctx().buildDir), {open.isEmpty() ? d.own : open});
    p->waitForStarted(10000);
    d.proc = p;
    d.pid = plat::pidOf(p);   // (Android 0.106.0: the second process behind the launcher)
    if (!connectDriver(d, 60000)) {
        check(false, QStringLiteral("%1: the program starts and its window can be reached").arg(d.name), readText(d.log).right(400));
        return false;
    }
    return true;
}

// the program of a device starts (with a project, or with the device's own); true once its main window shows the project
bool start(Fleet &f, Dev &d, const QString &open, const QString &title = QString())
{
    if (d.agent) { // (Android 0.109.0: on the second tablet, through its agent, which starts it there as below)
        const QJsonObject o = agentCall(d, {{"op", "start"}, {"open", open.isEmpty() ? QStringLiteral("own") : herePart(open)}, {"title", title}}, 150000);
        check(ok(o), QStringLiteral("%1 starts on the second tablet").arg(d.name), QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)).left(300));
        return ok(o);
    }
    if (!spawn(f, d, open))
        return false;
    const QString want = title.isEmpty() ? QFileInfo(open.isEmpty() ? d.own : open).completeBaseName() : title;
    const bool up = waitFor([&] {
        answerUnlock(d);
        const QJsonObject o = op(d, "ping");
        return o.value(QStringLiteral("main")).toBool() && o.value(QStringLiteral("title")).toString().contains(want);
    }, 60000);
    if (!up) {
        QStringList shown;
        for (const QJsonValue &v : op(d, "windows").value(QStringLiteral("windows")).toArray())
            shown << v.toObject().value(QStringLiteral("class")).toString() + QLatin1Char('/') + v.toObject().value(QStringLiteral("name")).toString() + QLatin1Char('/')
                         + v.toObject().value(QStringLiteral("title")).toString();
        const QJsonObject box = op(d, "msgbox");
        if (ok(box))
            shown << QStringLiteral("the box says: ") + box.value(QStringLiteral("text")).toString().left(300);
        // (Windows 0.106.0) whether the program still runs and answers, else how it ended, and the end of its log
        const QJsonObject last = op(d, "ping");
        if (!d.agent && d.proc && d.proc->state() == QProcess::NotRunning)
            shown << QStringLiteral("the program ended (exit code 0x%1)").arg(quint32(d.proc->exitCode()), 8, 16, QLatin1Char('0'));
        else if (!ok(last) && !last.contains(QStringLiteral("title")))
            shown << QStringLiteral("the driver: %1").arg(last.value(QStringLiteral("error")).toString());
        else
            shown << QStringLiteral("it shows: %1").arg(last.value(QStringLiteral("title")).toString());
        if (!d.agent)
            shown << QStringLiteral("log: ") + readText(d.log).right(600);
        check(false, QStringLiteral("%1: the program shows \"%2\"").arg(d.name, want), shown.join(QLatin1String(" | ")));
        grabOn(d, d.name.toLower() + QStringLiteral("-not-up"));
    }
    settle(1500);
    return up;
}

// the writer closes the program (File > Exit); a question about the hosting is answered with Close
bool quit(Dev &d)
{
    if (d.agent)
        return ok(agentCall(d, {{"op", "quit"}}, 70000));
    if (!d.proc || d.proc->state() == QProcess::NotRunning)
        return true;
    trigger(d, QStringLiteral("quit"));
    const bool ended = waitFor([&] {
        if (d.proc->state() == QProcess::NotRunning)
            return true;
        const QJsonObject b = op(d, "msgbox");
        if (ok(b)) {
            note(QStringLiteral("%1 shows at the close: %2").arg(d.name, b.value(QStringLiteral("text")).toString().left(160)));
            const QJsonArray buttons = b.value(QStringLiteral("buttons")).toArray();
            op(d, "msgbox", {{"button", buttons.contains(QStringLiteral("Close")) ? QStringLiteral("Close") : QStringLiteral("OK")}});
        }
        settle(300);
        return d.proc->state() == QProcess::NotRunning;
    }, 40000);
    if (!ended) {
        plat::terminate(d.proc->processId());
        if (!d.proc->waitForFinished(10000)) {
            d.proc->kill();
            d.proc->waitForFinished(5000);
        }
    }
    const bool clean = ended && d.proc->exitStatus() == QProcess::NormalExit;
    delete d.sock;
    d.sock = nullptr;
    return clean;
}

void killDev(Dev &d)
{
    if (d.agent) {
        agentCall(d, {{"op", "kill"}});
        return;
    }
    if (!d.proc || d.proc->state() == QProcess::NotRunning)
        return;
    plat::killHard(d.proc->processId());
    d.proc->waitForFinished(10000);
    delete d.sock;
    d.sock = nullptr;
}

QString uuidHostedBy(Dev &d, const QString &title)
{
    if (d.agent)
        return agentCall(d, {{"op", "hosted"}, {"title", title}}).value(QStringLiteral("uuid")).toString();
    col::Registry r(d.lsdir);
    for (const col::RegistryEntry &e : r.entries())
        if (e.host && !e.stopped && e.title == title)
            return e.uuid;
    return QString();
}

// the host shares the project its window shows (the Live Sync button's menu), gives each guest the role Editor in Hosted Projects
// (in the order given: the order in which they take over hosting), and each guest joins it through Join a Project
QString shareAndJoin(Dev &host, const QList<Dev *> &guests, const QString &title)
{
    step(QStringLiteral("%1 shares \"%2\"; %3 join").arg(host.name, title).arg(guests.size()));
    check(trigger(host, QStringLiteral("lsShareProject")), QStringLiteral("Share This Project... is offered on %1").arg(host.name));
    QString uuid;
    waitFor([&] { return !(uuid = uuidHostedBy(host, title)).isEmpty(); }, 20000);
    check(!uuid.isEmpty(), QStringLiteral("%1 hosts the project now").arg(host.name));
    {
        const bool waited = waitFor([&] { return upToDate(buttonText(host)); }, 20000);
        check(waited,
          QStringLiteral("%1's Live Sync button says \"Up to date\"").arg(host.name), buttonText(host));
    }
    if (uuid.isEmpty())
        return uuid;
    trigger(host, QStringLiteral("lsHostedProjects"));
    check(waitWindow(host, QStringLiteral("hostedDialog")), QStringLiteral("Hosted Projects... opens"));
    for (Dev *g : guests) {
        const bool set = waitFor([&] { return ok(op(host, "combo", {{"name", "accessCombo:" + g->id}, {"text", "Editor"}})); }, 10000);
        check(set && waitFor([&] { return entryOf(host, uuid).access.value(g->id).toString() == QLatin1String("editor"); }, 10000),
              QStringLiteral("%1 is given the role Editor").arg(g->name));
    }
    grabOn(host, QStringLiteral("hosted"), QStringLiteral("hostedDialog"));
    op(host, "close", {{"in", "hostedDialog"}});
    for (Dev *g : guests) {
        trigger(*g, QStringLiteral("lsJoinProject"));
        check(waitWindow(*g, QStringLiteral("joinDialog")), QStringLiteral("%1: Join a Project... opens").arg(g->name));
        const bool listed = waitFor([&] { return ok(op(*g, "pick", {{"name", "joinTree"}, {"text", title}, {"in", "joinDialog"}})); }, 30000);
        check(listed, QStringLiteral("%1: the project of %2 is listed").arg(g->name, host.name),
              QJsonDocument(op(*g, "items", {{"name", "joinTree"}}).value(QStringLiteral("items")).toArray()).toJson(QJsonDocument::Compact)
                  + QStringLiteral(" | %1: %2 | %3: %4").arg(g->name, QString::fromUtf8(QJsonDocument(op(*g, "liveSync")).toJson(QJsonDocument::Compact)),
                                                         host.name, QString::fromUtf8(QJsonDocument(op(host, "liveSync")).toJson(QJsonDocument::Compact)))
                  // (Android 0.109.0) and the ids the case gave the others by the keys it read (each program's "fingerprint" above must
                  // be the start of its key's; the full run of 2026-12-20: nothing reachable with the switches given)
                  + QStringLiteral(" | by the keys the case read: %1 %2 (%3), %4 %5 (%6)")
                        .arg(g->name, g->id, keyPrint(*g), host.name, host.id, keyPrint(host)));
        if (!listed)
            continue;
        settle(300);
        click(*g, QStringLiteral("joinButton"), QStringLiteral("joinDialog"));
        const bool joined = waitFor([&] {
            answerUnlock(*g);
            const col::RegistryEntry e = entryOf(*g, uuid);
            return !e.folder.isEmpty() && op(*g, "ping").value(QStringLiteral("title")).toString().contains(title)
                   && upToDate(buttonText(*g));
        }, 90000);
        check(joined, QStringLiteral("%1 joins: its copy is complete and open, \"Up to date\"").arg(g->name),
              buttonText(*g) + QStringLiteral(" | ") + op(*g, "ping").value(QStringLiteral("title")).toString());
    }
    return uuid;
}

QString replicaOf(Dev &d, const QString &uuid)
{
    const QString f = entryOf(d, uuid).folder;
    return d.agent && !f.isEmpty() && d.agent == g_partner ? kThere + f : f;
}

// a project's file in a folder (one on the second tablet as it is: its agent finds the file there)
QString projectFileOfCopy(const QString &folder) { return isThere(folder) ? folder : Project::resolveProjectFile(folder); }

// every device shows the same text of a document on disk (normalized), and it holds what is expected
bool sameEverywhere(const QList<QString> &folders, const QString &docId, const QString &want, QString *detail)
{
    QStringList got;
    bool same = true;
    for (const QString &f : folders) {
        const QString t = rawDoc(f, docId);
        got << t.right(60);
        same = same && t == norm(want);
    }
    if (detail)
        *detail = QStringLiteral("want ...%1 | got %2").arg(norm(want).right(60), got.join(QLatin1String(" | ")));
    return same;
}

// the outside sender (the X server's keys) into the focused program; returns the characters sent
QString realKeys(Dev &d, int seconds, quint32 seed)
{
    const QString base = ctx().dir + QStringLiteral("/%1-keys-%2").arg(ctx().id.toLower(), d.name.toLower());
    writeText(base + QStringLiteral(".txt"), wordsText(seed, seconds * 12 + 200).toUtf8());
    plat::focusMainWindow(d.pid);
    settle(400);
    // (Android 0.106.0, item 341) the tablet's sender: Android's own key events into the program in front (TestInput.java)
    if (plat::droid::startSender(base + QStringLiteral(".txt"), base + QStringLiteral(".log"), base + QStringLiteral(".stop"), QStringLiteral("fast"),
                                 seconds, seed, 0, 0.3))
        waitFor([] { return !plat::droid::senderRunning(); }, (seconds + 60) * 1000);
    plat::droid::stopSender();
    const QString text = readText(base + QStringLiteral(".txt"));
    QString sent;
    for (const QString &line : readText(base + QStringLiteral(".log")).split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const QStringList fl = line.split(QLatin1Char(' '));
        if (fl.size() == 3 && fl[0] == QLatin1String("k"))
            sent += text.at(fl[1].toInt());
    }
    return sent;
}

// ---------------------------------------------------------------- the sockets and processes of a device (S-F06)

// (Android 0.109.0) Android 10 and later let no app read the system's socket tables (/proc/net: the full run of 2026-12-19 read
// nothing there, so "Desk listens on its port" failed and "nothing listens" proved nothing): on the tablet a port listens when a
// connection to it is taken, on the loopback address or one of the tablet's own (UDP cannot be asked this way)
bool takesConnections(quint16 port)
{
    QList<QHostAddress> to{QHostAddress(QHostAddress::LocalHost)};
    for (const QHostAddress &a : QNetworkInterface::allAddresses())
        if (a.protocol() == QAbstractSocket::IPv4Protocol && !a.isLoopback())
            to << a;
    for (const QHostAddress &a : to) {
        QTcpSocket s;
        s.connectToHost(a, port);
        const bool taken = s.waitForConnected(1500);
        s.abort();
        if (taken)
            return true;
    }
    return false;
}

// a Live Sync service process of this device (by its command line and its home)
QList<qint64> serviceProcessesOf(const Dev &d)
{
    // (Windows 0.106.0: through plat::processes, which reads /proc on Linux as before)
    QList<qint64> l;
    for (const plat::ProcessInfo &p : plat::processes())
        if (p.commandLine.contains(QLatin1String("--live-sync-service")) && p.environment.contains(homeEntry(d), Qt::CaseInsensitive))
            l << p.pid;
    return l;
}

} // namespace

// ================================================================ S-F01 two devices: pair, share, write, close and open again
void caseSF01()
{
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    Dev &b = f.add(QStringLiteral("Laptop"), Fleet::OnPartner);   // (Android 0.109.0: on the second tablet when there is one)
    if (!f.identities())
        return;
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Shared Novel"));
    if (!start(f, a, m.file) || !start(f, b, QString()))
        return;

    step(QStringLiteral("pairing through both windows"));
    // the desk opens its pairing window (File > Options > Live Sync > Pair a Device...)
    trigger(a, QStringLiteral("options"));
    check(waitWindow(a, QStringLiteral("qb::OptionsDialog")), QStringLiteral("Desk: File > Options opens"));
    op(a, "pick", {{"name", "optionPages"}, {"text", "Live Sync"}});
    settle(400);
    check(click(a, QStringLiteral("liveSyncPair")), QStringLiteral("Desk: the Live Sync page has Pair a Device..."));
    check(waitWindow(a, QStringLiteral("pairingDialog")), QStringLiteral("Desk: the pairing window opens"));
    {
        // (0.102.0, item 179) the window makes the device findable by itself: no button to press
        const bool waited = waitFor([&] { return op(a, "find", {{"name", "pairState"}, {"in", "pairingDialog"}}).value(QStringLiteral("text")).toString().contains(QLatin1String("This device can be found now")); }, 10000);
        check(waited,
          QStringLiteral("Desk: it says that it can be found, without a button pressed"));
    }
    // the laptop pairs from Join a Project (a device not paired yet), by the desk's address
    trigger(b, QStringLiteral("lsJoinProject"));
    check(waitWindow(b, QStringLiteral("joinDialog")), QStringLiteral("Laptop: Join a Project... opens"));
    check(click(b, QStringLiteral("joinPairFirst"), QStringLiteral("joinDialog")) && waitWindow(b, QStringLiteral("pairingDialog")),
          QStringLiteral("Laptop: Pair a Device... from there"));
    click(b, QStringLiteral("pairByAddress"), QStringLiteral("pairingDialog"));
    {
        const bool waited = waitFor([&] { return ok(op(b, "input", {{"text", f.addressOf(a, b)}})); }, 10000);
        check(waited,
          QStringLiteral("Laptop: Connect by Address... takes the desk's address and port"));
    }
    QString codeA, codeB;
    const bool codes = waitFor([&] {
        codeA = op(a, "find", {{"name", "pairCode"}}).value(QStringLiteral("text")).toString();
        codeB = op(b, "find", {{"name", "pairCode"}}).value(QStringLiteral("text")).toString();
        return codeA.size() >= 6 && codeB.size() >= 6;
    }, 20000);
    check(codes && codeA == codeB, QStringLiteral("both windows show the same six digits"), codeA + QStringLiteral(" / ") + codeB);
    // the manual: both show the other's name, the name chosen in File > Options > Live Sync ("the name your other devices see")
    const QString otherA = op(a, "find", {{"name", "pairOther"}}).value(QStringLiteral("text")).toString();
    const QString otherB = op(b, "find", {{"name", "pairOther"}}).value(QStringLiteral("text")).toString();
    check(otherA.endsWith(QLatin1String("Laptop")) && otherB.endsWith(QLatin1String("Desk")),
          QStringLiteral("each pairing window names the other device by the name chosen in the options"), otherA + QStringLiteral(" / ") + otherB);
    grabOn(a, QStringLiteral("pair-code-desk"), QStringLiteral("pairingDialog"));
    grabOn(b, QStringLiteral("pair-code-laptop"), QStringLiteral("pairingDialog"));
    // the writers compare the digits; one presses Codes Match, the other a moment later
    click(a, QStringLiteral("pairMatch"), QStringLiteral("pairingDialog"));
    settle(1500);
    click(b, QStringLiteral("pairMatch"), QStringLiteral("pairingDialog"));
    auto paired = [&](Dev &d) { return op(d, "find", {{"name", "pairState"}, {"in", "pairingDialog"}}).value(QStringLiteral("text")).toString().startsWith(QLatin1String("Paired")); };
    {
        const bool waited = waitFor([&] { return paired(a) && paired(b); }, 20000);
        check(waited, QStringLiteral("Codes Match on both: both say \"Paired\""),
          op(a, "find", {{"name", "pairState"}}).value(QStringLiteral("text")).toString() + QStringLiteral(" / ") + op(b, "find", {{"name", "pairState"}}).value(QStringLiteral("text")).toString());
    }
    {
        check(f.keepsPaired(a, b) && f.keepsPaired(b, a), QStringLiteral("each device keeps the other as paired"));
    }
    op(a, "close", {{"in", "pairingDialog"}});
    op(b, "close", {{"in", "pairingDialog"}});
    op(a, "close", {{"in", "qb::OptionsDialog"}});
    op(b, "close", {{"in", "joinDialog"}});
    settle(800);

    const QString uuid = shareAndJoin(a, {&b}, QStringLiteral("Shared Novel"));
    if (uuid.isEmpty())
        return;
    const QString rb = replicaOf(b, uuid);

    step(QStringLiteral("both write in different documents at the same time"));
    check(showOn(a, QStringLiteral("Chapter One")) && showOn(b, QStringLiteral("Chapter Two")), QStringLiteral("Desk shows chapter one, Laptop chapter two"));
    const int secs = ctx().smoke ? 6 : ctx().quick ? 20 : 90;
    const QString forB = wordsText(ctx().seed + 2, secs * 8);
    op(b, "focusEditor");
    check(typeOn(b, forB, 110, 37, 900), QStringLiteral("Laptop types (key events into its editor)"));
    op(a, "focusEditor");
    const QString forA = wordsText(ctx().seed + 1, secs * 4);
    typeOn(a, forA, 120, 41, 800);
    // half way: who edits what, in both binders
    waitFor([&] { return typedOn(a) > forA.size() / 2; }, secs * 1000);
    // (on a slow machine the connection may be away for a moment, and the marks then say "Not reachable", as they should: run 51227316457.
    // It comes back by itself while both still type)
    QMap<QString, QStringList> ma, mb;
    waitFor([&] {
        ma = marksOf(a);
        mb = marksOf(b);
        return tipHas(ma, QStringLiteral("Chapter Two"), QStringLiteral("Being edited on Laptop")) && tipHas(mb, QStringLiteral("Chapter One"), QStringLiteral("Being edited on Desk"));
    }, 30000);
    check(tipHas(ma, QStringLiteral("Chapter Two"), QStringLiteral("Being edited on Laptop")) && tipHas(ma, QStringLiteral("Chapter One"), QStringLiteral("You are editing")),
          QStringLiteral("Desk's binder: a padlock on chapter two (\"Being edited on Laptop\"), the pen on chapter one"),
          ma.value(QStringLiteral("Chapter One")).join(QLatin1Char('/')) + QStringLiteral(" | ") + ma.value(QStringLiteral("Chapter Two")).join(QLatin1Char('/')));
    check(tipHas(mb, QStringLiteral("Chapter One"), QStringLiteral("Being edited on Desk")) && tipHas(mb, QStringLiteral("Chapter Two"), QStringLiteral("You are editing")),
          QStringLiteral("Laptop's binder: a padlock on chapter one (\"Being edited on Desk\"), the pen on chapter two"),
          mb.value(QStringLiteral("Chapter One")).join(QLatin1Char('/')) + QStringLiteral(" | ") + mb.value(QStringLiteral("Chapter Two")).join(QLatin1Char('/')));
    grabOn(a, QStringLiteral("writing-desk"));
    grabOn(b, QStringLiteral("writing-laptop"));
    waitTyped(a, secs * 2000 + 30000);
    // the desk's last part with the real keyboard (the X server's keys)
    const QString keys = realKeys(a, ctx().smoke ? 3 : 6, ctx().seed + 3);
    waitTyped(b, secs * 2000 + 60000);
    settle(1500);
    QString shownA = editorText(a), shownB = editorText(b);
    check(norm(shownA).startsWith(norm(QStringLiteral("The first chapter begins here.") + forA)),
          QStringLiteral("Desk's editor holds every key typed there"), norm(shownA).left(120));
    check(keys.size() < 20 || (norm(shownA).contains(norm(keys.left(20))) && norm(shownA).endsWith(norm(keys.right(12)))),
          QStringLiteral("... and the keys of the real keyboard (%1 sent)").arg(keys.size()), norm(shownA).right(100));
    check(norm(shownB) == norm(QStringLiteral("The second chapter begins here.") + forB), QStringLiteral("Laptop's editor holds every key typed there"),
          firstDifference(norm(QStringLiteral("The second chapter begins here.") + forB), norm(shownB)));
    // every change arrives: the host's folder and the copy hold what both editors show
    QString d1, d2;
    const bool arrived = waitFor([&] {
        return sameEverywhere({m.folder, rb}, m.ch1, shownA, &d1) && sameEverywhere({m.folder, rb}, m.ch2, shownB, &d2)
               && upToDate(buttonText(a)) && upToDate(buttonText(b));
    }, 60000);
    check(arrived, QStringLiteral("every change arrived: both folders hold both texts, both buttons \"Up to date\""), d1 + QStringLiteral(" || ") + d2);
    // the bar on a document held elsewhere
    showOn(a, QStringLiteral("Chapter Two"));
    const QMap<QString, QString> bars = barsOf(a);
    check(bars.value(QStringLiteral("barReadOnly")).contains(QLatin1String("being edited on Laptop")) && barButton(a, QStringLiteral("barReadOnly:Ask to Edit")),
          QStringLiteral("Desk on chapter two: the bar \"Read-only: being edited on Laptop\" with Ask to Edit"), bars.value(QStringLiteral("barReadOnly")));
    op(a, "focusEditor");
    typeOn(a, QStringLiteral("x"), 50);
    waitTyped(a, 5000);
    settle(2500);
    check(norm(editorText(a)) == norm(shownB), QStringLiteral("... and a key typed there changes nothing (the lock is held by Laptop)"), norm(editorText(a)).right(60));
    grabOn(a, QStringLiteral("bar-desk"));
    showOn(a, QStringLiteral("Chapter One"));

    step(QStringLiteral("both programs closed and started again"));
    check(quit(b), QStringLiteral("Laptop closes normally"));
    check(quit(a), QStringLiteral("Desk closes normally"));
    if (!start(f, a, m.file) || !start(f, b, projectFileOfCopy(rb), QStringLiteral("Shared Novel")))
        return;
    QString e1, e2;
    const bool again = waitFor([&] {
        return upToDate(buttonText(b)) && sameEverywhere({m.folder, rb}, m.ch1, shownA, &e1) && sameEverywhere({m.folder, rb}, m.ch2, shownB, &e2);
    }, 60000);
    check(again, QStringLiteral("after the restart: the same text in both folders, Laptop \"Up to date\" again"), e1 + QStringLiteral(" || ") + e2);
    // what the window says besides the button: no note of a lost connection once it is there again
    QString stale;
    for (const QJsonValue &v : op(b, "texts", {{"in", "qb::MainWindow"}}).value(QStringLiteral("texts")).toArray())
        if (v.toObject().value(QStringLiteral("text")).toString().contains(QLatin1String("Not connected")))
            stale = v.toObject().value(QStringLiteral("text")).toString();
    check(stale.isEmpty(), QStringLiteral("Laptop, connected again: no note in its window says it is not connected"), stale);
    showOn(a, QStringLiteral("Chapter Two"));
    showOn(b, QStringLiteral("Chapter One"));
    check(norm(editorText(a)) == norm(shownB) && norm(editorText(b)) == norm(shownA), QStringLiteral("each window shows the other's text after the restart"));
    QString err;
    check(norm(textOnDisk(m.folder, m.ch1, &err)) == norm(shownA) && norm(textOnDisk(rb, m.ch2, &err)) == norm(shownB),
          QStringLiteral("the project opens from either folder with both texts"), err);
    grabOn(a, QStringLiteral("again-desk"));
    grabOn(b, QStringLiteral("again-laptop"));
    fact(QStringLiteral("S-F01 typed"), QStringLiteral("Desk %1 keys (+ %2 real keys), Laptop %3 keys").arg(forA.size()).arg(keys.size()).arg(forB.size()));
    quit(b);
    quit(a);
}

// ================================================================ S-F02 Ask to Edit, Decline, Take Over
void caseSF02()
{
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    Dev &b = f.add(QStringLiteral("Laptop"), Fleet::OnPartner);   // (Android 0.109.0: on the second tablet when there is one)
    if (!f.identities())
        return;
    f.pairAll();
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Asked Novel"));
    if (!start(f, a, m.file) || !start(f, b, QString()))
        return;
    const QString uuid = shareAndJoin(a, {&b}, QStringLiteral("Asked Novel"));
    if (uuid.isEmpty())
        return;
    step(QStringLiteral("Desk writes in chapter one; Laptop asks to edit it"));
    showOn(a, QStringLiteral("Chapter One"));
    op(a, "focusEditor");
    const QString forA = wordsText(ctx().seed + 1, 4000);
    typeOn(a, forA, 140);
    showOn(b, QStringLiteral("Chapter One"));
    {
        const bool waited = waitFor([&] { return barButton(b, QStringLiteral("barReadOnly:Ask to Edit")); }, 20000);
        check(waited,
          QStringLiteral("Laptop on chapter one: read-only, with Ask to Edit"), barsOf(b).value(QStringLiteral("barReadOnly")));
    }
    click(b, QStringLiteral("barReadOnly:Ask to Edit"));
    QElapsedTimer asked;
    asked.start();
    {
        const bool waited = waitFor([&] { return barsOf(a).value(QStringLiteral("barAsked")).contains(QLatin1String("Laptop asks to edit")); }, 15000);
        check(waited,
          QStringLiteral("Desk is asked: \"Laptop asks to edit ...\" with Save and Hand Over and Decline"), barsOf(a).value(QStringLiteral("barAsked")));
    }
    grabOn(a, QStringLiteral("asked-desk"));
    grabOn(b, QStringLiteral("asking-laptop"));
    // Decline, ten seconds into the waiting time: the asker's 20 seconds start again
    waitFor([] { return false; }, qMax<qint64>(0, 10000 - asked.elapsed()));
    // (Android 0.109.0) up to 3 s: the bar is built anew while Desk types, and on the tablet the moment between the old bar and the
    // new one's showing was long enough to find no button (the full run of 2026-12-21 on e327802)
    check(waitFor([&] { return click(a, QStringLiteral("barAsked:Decline")); }, 3000), QStringLiteral("Desk declines"));
    QElapsedTimer declined;
    declined.start();
    {
        const bool waited = waitFor([&] { return barsOf(b).value(QStringLiteral("barWaiting")).contains(QLatin1String("is being worked on on Desk")); }, 10000);
        check(waited,
          QStringLiteral("Laptop is told: \"... is being worked on on Desk\""), barsOf(b).value(QStringLiteral("barWaiting")));
    }
    {
        const bool waited = waitFor([&] { return barsOf(a).value(QStringLiteral("barAsked")).contains(QLatin1String("asks to edit")); }, 3000);
        check(waited,
          QStringLiteral("a Decline leaves the request open: Desk's bar stays"));
    }
    bool early = false;
    waitFor([&] {
        early = early || barButton(b, QStringLiteral("barWaiting:Take Over"));
        return false;
    }, 14000);
    check(!early, QStringLiteral("no Take Over 14 s after the decline (24 s after the request: the waiting time started again)"));
    const bool offered = waitFor([&] { return barButton(b, QStringLiteral("barWaiting:Take Over")); }, 25000);
    const qint64 after = declined.elapsed();
    check(offered && after >= 18000, QStringLiteral("Take Over is offered about 20 s after the decline"), QString::number(after));
    grabOn(b, QStringLiteral("takeover-offered"));
    step(QStringLiteral("Laptop takes over while Desk is still typing"));
    QString typedA;
    const int k0 = typedOn(a, &typedA);
    click(b, QStringLiteral("barWaiting:Take Over"));
    QElapsedTimer taken;
    taken.start();
    // (0.110.0) Desk stands still for 1.5 s just when Laptop, which writes nothing yet, gives the document up after its 5 s: with the
    // keys typed on Desk after the takeover still waiting, Desk got the document back by itself, and Laptop's first keys were refused
    op(a, "standStill", {{"in", 4700}, {"ms", 1500}});
    settle(2500);
    typedOn(a, nullptr, true); // (Desk stops typing)
    {
        const bool waited = waitFor([&] { return !barsOf(b).contains(QStringLiteral("barWaiting")) && !barsOf(b).contains(QStringLiteral("barReadOnly")); }, 15000);
        check(waited,
          QStringLiteral("Laptop holds chapter one now: no bar over its editor"), barsOf(b).keys().join(QLatin1Char(',')));
    }
    // the protective snapshot on the host; what Desk had not saved is told of below, when Laptop wrote too
    QStringList titles;
    {
        const bool waited = waitFor([&] { return (titles = snapshotTitlesOf(m.folder, m.ch1)).join(QLatin1Char('|')).contains(QLatin1String("Before takeover by Laptop")); }, 15000);
        check(waited,
          QStringLiteral("a snapshot \"Before takeover by Laptop\" of the last saved text was made first"), titles.join(QStringLiteral(" | ")));
    }
    const QString wantA = norm(QStringLiteral("The first chapter begins here.") + typedA.left(k0));
    const QString tail = wantA.right(40);
    const bool kept = waitFor([&] { return allFilesText(m.folder).contains(tail); }, 15000); // (waiting to be sent, a snapshot, or the text)
    check(kept, QStringLiteral("every key Desk typed before the takeover is kept"), tail);
    settle(qMax(0, 8000 - int(taken.elapsed())));
    {
        const QStringList bars = barsOf(b).keys();
        check(!bars.contains(QStringLiteral("barReadOnly")),
              QStringLiteral("8 s after the takeover the document is still free for Laptop: Desk did not get it back by itself"),
              bars.join(QLatin1Char(',')));
        waitFor([&] { return !barsOf(b).contains(QStringLiteral("barReadOnly")); }, 15000);
    }
    // Laptop writes; it arrives on the host
    op(b, "focusEditor");
    const QString forB = wordsText(ctx().seed + 5, 300);
    typeOn(b, forB, 100);
    waitTyped(b, 60000);
    const QString shownB = editorText(b);
    // (0.110.0) the detail shows the place: where the typed text and the end of the editor's part, seen from the end
    const QString wantB = norm(forB), hasB = norm(shownB);
    int same = 0;
    while (same < wantB.size() && same < hasB.size() && wantB.at(wantB.size() - 1 - same) == hasB.at(hasB.size() - 1 - same))
        ++same;
    check(same == wantB.size(), QStringLiteral("Laptop's editor holds every key typed after the takeover"),
          QStringLiteral("%1 of %2 characters equal from the end; there: \"%3\", typed: \"%4\"")
              .arg(same).arg(wantB.size()).arg(hasB.left(hasB.size() - same).right(60) + hasB.right(same).left(20), wantB.left(wantB.size() - same).right(60) + wantB.right(same).left(20)));
    if (same < wantB.size())
        fact(QStringLiteral("S-F02 Laptop's Live Sync log"), op(b, "liveSync").value(QStringLiteral("log")).toArray());
    QString detail;
    {
        const bool waited = waitFor([&] { return sameEverywhere({m.folder, replicaOf(b, uuid)}, m.ch1, shownB, &detail); }, 30000);
        check(waited,
          QStringLiteral("Laptop's text arrives in the host's folder"), detail);
    }
    grabOn(b, QStringLiteral("after-laptop"));
    // 0.111.0: what Desk had typed last and not sent. Laptop, which writes nothing yet, gives the document up after 5 s: Desk's words go into
    // the text then, before Laptop's, and there is nothing to ask. If Laptop's came first, both versions are there, and the writer is asked.
    {
        auto asked = [&] { return barsOf(a).contains(QStringLiteral("barQuestion")) && barsOf(b).contains(QStringLiteral("barQuestion")); };
        auto within = [&] { return rawDoc(m.folder, m.ch1).contains(tail) && rawDoc(replicaOf(b, uuid), m.ch1).contains(tail); };
        const bool waited = waitFor([&] { return within() || asked(); }, 90000);
        check(waited, QStringLiteral("what Desk typed last is in the text on both devices, or both ask: \"... was changed on two devices.\""),
              barsOf(a).value(QStringLiteral("barQuestion")) + QStringLiteral(" | ") + barsOf(b).value(QStringLiteral("barQuestion")));
        const QString conflicts = allFilesText(m.folder + QStringLiteral("/conflicts"));
        check(within() ? conflicts.isEmpty() : conflicts.contains(tail), QStringLiteral("... and it is there once: in the text, or in the version kept for the question"), tail);
        check(rawDoc(m.folder, m.ch1) == norm(shownB), QStringLiteral("... and Laptop's text stays in the project"), rawDoc(m.folder, m.ch1).right(60));
        fact(QStringLiteral("S-F02 what Desk typed last"), within() ? QStringLiteral("in the text") : QStringLiteral("a question"));
    }
    grabOn(a, QStringLiteral("question-desk"));
    fact(QStringLiteral("S-F02 times"), QStringLiteral("decline at %1 s after the request, Take Over offered %2 s after the decline").arg(10).arg(after / 1000.0, 0, 'f', 1));
    quit(b);
    quit(a);
}

// ================================================================ S-F03 the host killed during a stream of commits
void caseSF03()
{
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    Dev &b = f.add(QStringLiteral("Laptop"), Fleet::OnPartner);   // (Android 0.109.0: on the second tablet when there is one)
    if (!f.identities())
        return;
    f.pairAll();
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Killed Novel"));
    if (!start(f, a, m.file) || !start(f, b, QString()))
        return;
    const QString uuid = shareAndJoin(a, {&b}, QStringLiteral("Killed Novel"));
    if (uuid.isEmpty())
        return;
    const QString rb = replicaOf(b, uuid);
    showOn(b, QStringLiteral("Chapter Two"));
    std::mt19937 r(ctx().seed);
    const int rounds = sized(ctx().quick ? 3 : 8, 1);
    QString original = QStringLiteral("The second chapter begins here.");
    int opened = 0, confirmedKept = 0, allThere = 0;
    for (int n = 1; n <= rounds; ++n) {
        step(QStringLiteral("round %1: Laptop's commits stream in, the host is killed").arg(n));
        const QString hostStart = rawDoc(m.folder, m.ch2);
        op(b, "focusEditor");
        const QString forB = wordsText(ctx().seed + 10 + n, 1200);
        typeOn(b, forB, 110, 23, 650); // (a pause now and then: the window saves and the host commits every few seconds)
        const int killAfter = 4000 + int(r() % 11000);
        waitFor([] { return false; }, killAfter);
        killDev(a);
        // what the copy holds now is what the host had confirmed (a copy changes only by the host's events)
        const QString confirmed = rawDoc(rb, m.ch2);
        waitFor([] { return false; }, 2000); // (Laptop types on while the host is gone: not confirmed)
        QString typed;
        typedOn(b, &typed, true);
        settle(500);
        const QString shown = editorText(b);
        // the files the kill left: every one complete (the text is the old one or a newer one; the lists parse)
        const QString frozen = ctx().work + QStringLiteral("/sf03-round%1").arg(n);
        copyTree(m.folder, frozen);
        const QString leftText = rawDoc(frozen, m.ch2);
        const QString full = norm(original + typed); // (Laptop's text grows by what it typed; each commit is a state of it)
        check(leftText == hostStart || (leftText.startsWith(norm(original)) && full.startsWith(leftText)),
              QStringLiteral("round %1 (killed after %2 s): the text file the kill left is an old or a new version, never half").arg(n).arg(killAfter / 1000.0, 0, 'f', 1),
              leftText.right(80));
        QStringList bad;
        QDirIterator it(frozen, {QStringLiteral("*.json")}, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString fn = it.next();
            QJsonParseError pe;
            QJsonDocument::fromJson(fileBytes(fn), &pe);
            if (pe.error != QJsonParseError::NoError && QFileInfo(fn).size() > 0)
                bad << QDir(frozen).relativeFilePath(fn);
        }
        check(bad.isEmpty(), QStringLiteral("round %1: every list the host keeps (JSON) is whole").arg(n), bad.join(QLatin1String(", ")));
        QString err;
        check(!textOnDisk(frozen, m.ch2, &err).isEmpty(), QStringLiteral("round %1: the project as the kill left it opens").arg(n), err);
        // the host's program starts again
        if (!start(f, a, m.file)) {
            check(false, QStringLiteral("round %1: the host's program starts again").arg(n));
            break;
        }
        ++opened;
        {
            const bool waited = waitFor([&] { return upToDate(buttonText(b)); }, 60000);
            check(waited, QStringLiteral("round %1: Laptop is connected again, \"Up to date\"").arg(n), buttonText(b));
        }
        const QString hostNow = rawDoc(m.folder, m.ch2);
        const bool keptConfirmed = hostNow.startsWith(confirmed) && hostNow.size() >= confirmed.size();
        check(keptConfirmed, QStringLiteral("round %1: nothing the host had confirmed is lost").arg(n), confirmed.right(60) + QStringLiteral(" | ") + hostNow.right(60));
        confirmedKept += keptConfirmed;
        // what was not confirmed: sent again and committed
        const bool there = waitFor([&] { return rawDoc(m.folder, m.ch2) == norm(shown); }, 30000);
        check(there, QStringLiteral("round %1: what Laptop typed that was not confirmed arrived after the restart").arg(n),
              norm(shown).right(60) + QStringLiteral(" | ") + rawDoc(m.folder, m.ch2).right(60));
        allThere += there;
        fact(QStringLiteral("S-F03 round %1").arg(n), QStringLiteral("killed after %1 s; confirmed %2 characters, typed %3; host after the restart %4 (%5)")
                                                         .arg(killAfter / 1000.0, 0, 'f', 1).arg(confirmed.size()).arg(norm(shown).size()).arg(rawDoc(m.folder, m.ch2).size())
                                                         .arg(rawDoc(m.folder, m.ch2) == norm(shown) ? QStringLiteral("all arrived") : QStringLiteral("not all")));
        original = editorText(b);
        QDir(frozen).removeRecursively();
    }
    fact(QStringLiteral("S-F03 rounds / host opened / confirmed kept / everything there"), QStringLiteral("%1 / %2 / %3 / %4").arg(rounds).arg(opened).arg(confirmedKept).arg(allThere));
    grabOn(a, QStringLiteral("end-desk"));
    grabOn(b, QStringLiteral("end-laptop"));
    quit(b);
    quit(a);
}

// ================================================================ S-F04 failover, the old host's return, the handback
void caseSF04()
{
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    Dev &b = f.add(QStringLiteral("Laptop"));
    Dev &c = f.add(QStringLiteral("Study"));
    Dev *d = ctx().quick ? nullptr : &f.add(QStringLiteral("Spare"));
    if (!f.identities())
        return;
    f.pairAll();
    QList<Dev *> guests = {&b, &c};
    if (d)
        guests << d;
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Failover Novel"));
    if (!start(f, a, m.file))
        return;
    for (Dev *g : guests)
        if (!start(f, *g, QString()))
            return;
    const QString uuid = shareAndJoin(a, guests, QStringLiteral("Failover Novel"));
    if (uuid.isEmpty())
        return;
    QStringList folders = {m.folder};
    for (Dev *g : guests)
        folders << replicaOf(*g, uuid);
    showOn(b, QStringLiteral("Chapter Two"));
    showOn(c, QStringLiteral("Chapter Three"));
    op(c, "focusEditor");
    typeOn(c, wordsText(ctx().seed + 1, 120), 90);
    waitTyped(c, 30000);
    waitFor([] { return false; }, 12000); // (the signed addresses pass round)

    step(QStringLiteral("the host is killed"));
    killDev(a);
    QElapsedTimer since;
    since.start();
    const bool bHosts = waitFor([&] {
        const col::RegistryEntry e = entryOf(b, uuid);
        return e.host && e.epoch >= 2;
    }, 120000);
    const qint64 failoverMs = since.elapsed();
    check(bHosts, QStringLiteral("the device next by priority (Laptop) hosts in a new epoch"),
          QStringLiteral("host=%1 epoch=%2").arg(entryOf(b, uuid).host).arg(entryOf(b, uuid).epoch));
    check(failoverMs >= 20000, QStringLiteral("... not before the host was out of contact for about half a minute"), QString::number(failoverMs));
    for (Dev *g : guests)
        if (g != &b)
            {
                const bool waited = waitFor([&] { return entryOf(*g, uuid).hostDeviceId == b.id && upToDate(buttonText(*g)); }, 60000);
                check(waited,
                  QStringLiteral("%1 follows the new host: \"Up to date\", host Laptop").arg(g->name), buttonText(*g) + QStringLiteral(" | ") + buttonTip(*g));
            }
    check(buttonTip(c).contains(QLatin1String("Host: Laptop")), QStringLiteral("Study's button names the new host"), buttonTip(c));
    grabOn(b, QStringLiteral("failover-laptop"));
    grabOn(c, QStringLiteral("failover-study"));
    // editing goes on
    op(c, "focusEditor");
    const QString more = wordsText(ctx().seed + 2, 160);
    typeOn(c, more, 90);
    waitTyped(c, 40000);
    const QString shownC = editorText(c);
    QString detail;
    {
        const bool waited = waitFor([&] { return sameEverywhere(folders.mid(1), m.ch3, shownC, &detail); }, 40000);
        check(waited,
          QStringLiteral("editing goes on: Study's text reaches the new host and every copy"), detail);
    }

    step(QStringLiteral("the old host comes back while it cannot reach the others, and writes"));
    auto block = [&](bool on) {
        for (auto &dp : f.devs) {
            QFile bf(dp->lsdir + QStringLiteral("/ls-block.txt"));
            if (!on) {
                bf.remove();
                continue;
            }
            QStringList ids;
            if (dp.get() == &a) {
                for (Dev *g : guests)
                    ids << g->id;
            } else
                ids << a.id;
            if (bf.open(QIODevice::WriteOnly | QIODevice::Truncate))
                bf.write((ids.join(QLatin1Char('\n')) + QLatin1Char('\n')).toUtf8());
        }
    };
    block(true);
    if (!start(f, a, m.file))
        return;
    showOn(a, QStringLiteral("Chapter One"));
    op(a, "focusEditor");
    const QString split = wordsText(ctx().seed + 3, 140);
    typeOn(a, split, 90);
    waitTyped(a, 40000);
    const QString splitTail = norm(split).right(40);
    {
        const bool waited = waitFor([&] { return rawDoc(m.folder, m.ch1).contains(splitTail); }, 20000);
        check(waited, QStringLiteral("the old host takes its own window's text while it is apart"));
    }
    // 0.111.0: and in chapter three, where Study writes on its side
    showOn(a, QStringLiteral("Chapter Three"));
    op(a, "focusEditor");
    const QString apartA = wordsText(ctx().seed + 6, 90), apartC = wordsText(ctx().seed + 7, 90);
    typeOn(a, apartA, 90);
    op(c, "focusEditor");
    typeOn(c, apartC, 90);
    waitTyped(a, 30000);
    waitTyped(c, 30000);
    const QString threeA = editorText(a), threeC = editorText(c);
    check(threeA.contains(apartA) && threeC.contains(apartC), QStringLiteral("Desk and Study both write in chapter three, each on its side of the split"),
          threeA.right(60) + QStringLiteral(" | ") + threeC.right(60));
    {
        const bool waited = waitFor([&] { return rawDoc(m.folder, m.ch3) == norm(threeA) && rawDoc(folders.at(1), m.ch3) == norm(threeC); }, 30000);
        check(waited, QStringLiteral("... and each side has its own version of it"));
    }
    grabOn(a, QStringLiteral("apart-desk"));

    step(QStringLiteral("the network is whole again: the reunion"));
    block(false);
    QElapsedTimer healed;
    healed.start();
    {
        const bool waited = waitFor([&] {
        const col::RegistryEntry e = entryOf(a, uuid);
        return !e.host && e.hostDeviceId == b.id;
    }, 120000);
        check(waited, QStringLiteral("the old host meets the newer hosting and follows Laptop"),
          QStringLiteral("host=%1 epoch=%2").arg(entryOf(a, uuid).host).arg(entryOf(a, uuid).epoch));
    }
    // 0.111.0: chapter one was written on Desk only, so it is in the project now, everywhere and without a question
    {
        const bool waited = waitFor([&] {
            for (const QString &fo : folders)
                if (!rawDoc(fo, m.ch1).contains(splitTail))
                    return false;
            return true;
        }, 60000);
        check(waited, QStringLiteral("what Desk wrote while it was apart is in the project on every device"), rawDoc(folders.at(1), m.ch1).right(60));
    }
    // chapter three was written on both sides: one version stands, the other is kept beside it, and both devices ask. Which one stands
    // depends on the moment: Desk's, where it is open and was just written in, unless Study still holds the chapter; then the host's, which
    // has Study's text (both seen on tablets; Desk's in run 51986926243)
    {
        const bool waited = waitFor([&] { return barsOf(a).contains(QStringLiteral("barQuestion")) && barsOf(c).contains(QStringLiteral("barQuestion")); }, 60000);
        check(waited, QStringLiteral("chapter three, written on both sides, is asked about on Desk and on Study"),
              barsOf(a).value(QStringLiteral("barQuestion")) + QStringLiteral(" | ") + barsOf(c).value(QStringLiteral("barQuestion")));
        const bool deskStands = rawDoc(folders.at(1), m.ch3) == norm(threeA);
        const QString stands = norm(deskStands ? threeA : threeC), kept = norm(deskStands ? apartC : apartA).right(40);
        note(QStringLiteral("in the project now: %1's version").arg(deskStands ? QStringLiteral("Desk") : QStringLiteral("Study")));
        for (const QString &fo : folders) {
            const bool both = waitFor([&] { return rawDoc(fo, m.ch3) == stands && allFilesText(fo + QStringLiteral("/conflicts")).contains(kept); }, 20000);
            check(both, QStringLiteral("... both versions of it are in %1").arg(fo.section(QLatin1Char('/'), -2)), rawDoc(fo, m.ch3).right(60));
        }
    }
    grabOn(a, QStringLiteral("reunion-question"));
    check(!barsOf(b).contains(QStringLiteral("barQuestion")), QStringLiteral("Laptop, in chapter two, sees no question over its text"));
    QString d3;
    {
        const bool waited = waitFor([&] {
        bool same = true;
        for (const QString &id : {m.ch1, m.ch2, m.ch3}) {
            const QString ref = rawDoc(folders.at(1), id);
            for (const QString &fo : folders)
                same = same && rawDoc(fo, id) == ref;
        }
        return same;
    }, 60000);
        check(waited, QStringLiteral("every folder holds the same texts again"));
    }
    // the answer on Desk: its own version; Study's becomes a snapshot
    check(click(a, QStringLiteral("barQuestion:My Version")), QStringLiteral("Desk chooses My Version in the bar"));
    {
        const bool waited = waitFor([&] {
            for (const QString &fo : folders)
                if (rawDoc(fo, m.ch3) != norm(threeA) || !allFilesText(fo + QStringLiteral("/conflicts")).isEmpty())
                    return false;
            return !barsOf(a).contains(QStringLiteral("barQuestion")) && !barsOf(c).contains(QStringLiteral("barQuestion"));
        }, 60000);
        check(waited, QStringLiteral("... it is chapter three's text on every device, and nobody asks any more"), rawDoc(folders.at(1), m.ch3).right(60));
        check(allFilesText(folders.at(1)).contains(norm(apartC).right(40)), QStringLiteral("... Study's version is kept as a snapshot"),
              snapshotTitlesOf(folders.at(1), m.ch3).join(QStringLiteral(" | ")));
    }

    step(QStringLiteral("the handback after a minute in step"));
    const bool back = waitFor([&] {
        const col::RegistryEntry e = entryOf(a, uuid);
        return e.host && e.epoch >= 3;
    }, 180000);
    const qint64 handbackMs = healed.elapsed();
    check(back, QStringLiteral("the first device by priority (Desk) hosts again"), QStringLiteral("host=%1 epoch=%2").arg(entryOf(a, uuid).host).arg(entryOf(a, uuid).epoch));
    check(handbackMs >= 50000, QStringLiteral("... not before it had been in step for about a minute"), QString::number(handbackMs));
    for (Dev *g : guests)
        {
            const bool waited = waitFor([&] { return entryOf(*g, uuid).hostDeviceId == a.id && upToDate(buttonText(*g)); }, 60000);
            check(waited,
              QStringLiteral("%1 follows Desk again").arg(g->name), buttonText(*g));
        }
    showOn(b, QStringLiteral("Chapter Two"));
    op(b, "focusEditor");
    const QString last = wordsText(ctx().seed + 4, 120);
    typeOn(b, last, 90);
    waitTyped(b, 30000);
    const QString shownB = editorText(b);
    {
        const bool waited = waitFor([&] { return sameEverywhere(folders, m.ch2, shownB, &d3); }, 40000);
        check(waited, QStringLiteral("editing goes on after the handback: Laptop's text is in every folder"), d3);
    }
    grabOn(a, QStringLiteral("handback-desk"));
    fact(QStringLiteral("S-F04 times"), QStringLiteral("devices %1, failover after %2 s, handback %3 s after the reunion").arg(guests.size() + 1).arg(failoverMs / 1000).arg(handbackMs / 1000));
    for (Dev *g : guests)
        quit(*g);
    quit(a);
}

// ================================================================ S-F05 Remove a device, Stop Sharing
void caseSF05()
{
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    Dev &b = f.add(QStringLiteral("Laptop"));
    Dev &c = f.add(QStringLiteral("Study"));
    if (!f.identities())
        return;
    f.pairAll();
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Parting Novel"));
    if (!start(f, a, m.file) || !start(f, b, QString()) || !start(f, c, QString()))
        return;
    const QString uuid = shareAndJoin(a, {&b, &c}, QStringLiteral("Parting Novel"));
    if (uuid.isEmpty())
        return;
    const QString rb = replicaOf(b, uuid), rc = replicaOf(c, uuid);

    step(QStringLiteral("Desk removes Study (File > Options > Live Sync, Remove)"));
    trigger(a, QStringLiteral("options"));
    waitWindow(a, QStringLiteral("qb::OptionsDialog"));
    op(a, "pick", {{"name", "optionPages"}, {"text", "Live Sync"}});
    settle(400);
    {
        const bool waited = waitFor([&] { return ok(op(a, "pick", {{"name", "liveSyncDevices"}, {"text", "Study*"}})); }, 10000);
        check(waited, QStringLiteral("Study is in Desk's list of paired devices"),
          QJsonDocument(op(a, "items", {{"name", "liveSyncDevices"}}).value(QStringLiteral("items")).toArray()).toJson(QJsonDocument::Compact));
    }
    settle(300);
    check(click(a, QStringLiteral("liveSyncRemove")), QStringLiteral("Remove is offered"));
    settle(800);
    const QJsonObject q = op(a, "msgbox");
    if (ok(q)) {
        note(QStringLiteral("Desk asks: %1").arg(q.value(QStringLiteral("text")).toString().left(160)));
        op(a, "msgbox", {{"button", "Remove"}});
    }
    grabOn(a, QStringLiteral("removed"), QStringLiteral("qb::OptionsDialog"));
    op(a, "close", {{"in", "qb::OptionsDialog"}});
    {
        col::net::PeerStore pa(a.lsdir);
        {
            const bool waited = waitFor([&] {
            pa.reload();
            return !pa.contains(col::net::DeviceIdentity::pinOfPublicKey(c.spki)) && !entryOf(a, uuid).access.contains(c.id);
        }, 10000);
            check(waited, QStringLiteral("Study is no longer paired with Desk and has no access to the project"));
        }
    }
    {
        const bool waited = waitFor([&] { return !upToDate(buttonText(c)); }, 30000);
        check(waited, QStringLiteral("Study is disconnected"), buttonText(c));
    }
    {
        const bool waited = waitFor([&] { return upToDate(buttonText(b)); }, 10000);
        check(waited, QStringLiteral("Laptop stays connected"));
    }
    // a removed device can no longer join: if its Join a Project lists the project, joining it fails
    fact(QStringLiteral("S-F05 Study's copy after the removal"), entryOf(c, uuid).stopped ? QStringLiteral("a project of its own (sharing ended for it)") : QStringLiteral("still a copy of the shared project"));
    trigger(c, QStringLiteral("lsJoinProject"));
    waitWindow(c, QStringLiteral("joinDialog"));
    waitFor([] { return false; }, 8000);
    const QJsonArray offered = op(c, "items", {{"name", "joinTree"}, {"in", "joinDialog"}}).value(QStringLiteral("items")).toArray();
    fact(QStringLiteral("S-F05 Study's Join a Project after the removal"), QString::fromUtf8(QJsonDocument(offered).toJson(QJsonDocument::Compact)));
    grabOn(c, QStringLiteral("removed-join"), QStringLiteral("joinDialog"));
    if (ok(op(c, "pick", {{"name", "joinTree"}, {"text", "Parting Novel"}, {"in", "joinDialog"}}))) {
        click(c, QStringLiteral("joinButton"), QStringLiteral("joinDialog"));
        QString joinNote;
        waitFor([&] {
            joinNote = op(c, "find", {{"name", "joinNote"}, {"in", "joinDialog"}}).value(QStringLiteral("text")).toString();
            return joinNote.contains(QLatin1String("could not be joined")) || joinNote.contains(QLatin1String("The project is here"));
        }, 40000);
        const col::RegistryEntry e = entryOf(c, uuid);
        fact(QStringLiteral("S-F05 Study pressed Join"), joinNote);
        check(!joinNote.contains(QLatin1String("The project is here")) && !upToDate(buttonText(c)),
              QStringLiteral("Study's Join a Project still listed the project, but joining it gives Study no copy"), joinNote + QStringLiteral(" | ") + buttonText(c) + QStringLiteral(" | ") + e.folder);
    } else
        check(true, QStringLiteral("Study's Join a Project no longer lists the project"));
    op(c, "close", {{"in", "joinDialog"}});
    // Laptop's edit does not reach Study
    showOn(b, QStringLiteral("Chapter Two"));
    op(b, "focusEditor");
    const QString forB = wordsText(ctx().seed + 1, 120);
    typeOn(b, forB, 90);
    waitTyped(b, 30000);
    const QString tailB = norm(forB).right(30);
    {
        const bool waited = waitFor([&] { return rawDoc(m.folder, m.ch2).contains(tailB); }, 30000);
        check(waited, QStringLiteral("Laptop's edit reaches the host"));
    }
    settle(4000);
    check(!rawDoc(rc, m.ch2).contains(tailB), QStringLiteral("... and not the removed device"));

    step(QStringLiteral("Desk stops sharing"));
    check(trigger(a, QStringLiteral("lsStopSharing")), QStringLiteral("Stop Sharing is offered on the host"));
    const bool asked = waitFor([&] { return ok(op(a, "msgbox")); }, 10000);
    const QString text = op(a, "msgbox").value(QStringLiteral("text")).toString();
    check(asked && text.contains(QLatin1String("keep their copies")), QStringLiteral("it asks first and says that the others keep their copies"), text.left(200));
    op(a, "msgbox", {{"button", "Stop Sharing"}});
    {
        const bool waited = waitFor([&] { return uuidHostedBy(a, QStringLiteral("Parting Novel")).isEmpty() && buttonText(a) == QLatin1String("Not shared"); }, 20000);
        check(waited,
          QStringLiteral("Desk's project is no longer shared"), buttonText(a));
    }
    {
        const bool waited = waitFor([&] {
        const col::RegistryEntry e = entryOf(b, uuid);
        return (e.uuid.isEmpty() || e.stopped) && buttonText(b) == QLatin1String("Not shared");
    }, 30000);
        check(waited, QStringLiteral("Laptop is told: its copy is a project of its own now"), buttonText(b));
    }
    grabOn(b, QStringLiteral("stopped-laptop"));
    // the copies are projects of their own: right away, each window takes its writer's keys again
    showOn(b, QStringLiteral("Chapter Three"));
    op(b, "focusEditor");
    typeOn(b, wordsText(ctx().seed + 2, 60), 90);
    waitTyped(b, 30000);
    const QString nowB = norm(editorText(b));
    check(!nowB.endsWith(norm(QStringLiteral("The third chapter begins here."))), QStringLiteral("Laptop's window takes keys in its copy right after the sharing stopped"),
          QStringLiteral("%1 | window: %2").arg(nowB.right(50), op(b, "ping").value(QStringLiteral("title")).toString()));
    showOn(a, QStringLiteral("Chapter One"));
    op(a, "focusEditor");
    typeOn(a, wordsText(ctx().seed + 3, 60), 90);
    waitTyped(a, 30000);
    const QString nowA = norm(editorText(a));
    check(!nowA.endsWith(norm(QStringLiteral("The first chapter begins here."))), QStringLiteral("Desk's window takes keys in its project right after the sharing stopped"),
          nowA.right(50));
    grabOn(b, QStringLiteral("stopped-typed-laptop"));
    // the removed device: its copy ended with the removal, or it leaves now (a device not connected when the sharing stopped)
    if (!entryOf(c, uuid).stopped) {
        check(trigger(c, QStringLiteral("lsStopSharing")), QStringLiteral("Study can Leave"));
        if (waitFor([&] { return ok(op(c, "msgbox")); }, 10000))
            op(c, "msgbox", {{"button", "Leave"}});
    }
    {
        const bool waited = waitFor([&] {
        const col::RegistryEntry e = entryOf(c, uuid);
        return e.uuid.isEmpty() || e.stopped;
    }, 20000);
        check(waited, QStringLiteral("Study's copy stays as a project of its own"));
    }
    step(QStringLiteral("closed and opened again: each copy is a project of its own"));
    quit(b);
    quit(a);
    if (start(f, a, m.file) && start(f, b, Project::resolveProjectFile(rb), QStringLiteral("Parting Novel"))) {
        check(buttonText(a) == QLatin1String("Not shared") && buttonText(b) == QLatin1String("Not shared"), QStringLiteral("both open as projects that are not shared"),
              buttonText(a) + QStringLiteral(" / ") + buttonText(b));
        showOn(b, QStringLiteral("Chapter Three"));
        op(b, "focusEditor");
        const QString own = wordsText(ctx().seed + 4, 100);
        typeOn(b, own, 90);
        waitTyped(b, 30000);
        op(b, "key", {{"keys", "Ctrl+S"}});
        const QString tailOwn = norm(own).right(30);
        {
            const bool waited = waitFor([&] { return rawDoc(rb, m.ch3).contains(tailOwn); }, 20000);
            check(waited, QStringLiteral("Laptop's text is saved into its own copy"), norm(editorText(b)).right(60));
        }
        showOn(a, QStringLiteral("Chapter One"));
        op(a, "focusEditor");
        const QString forA = wordsText(ctx().seed + 5, 100);
        typeOn(a, forA, 90);
        waitTyped(a, 30000);
        op(a, "key", {{"keys", "Ctrl+S"}});
        {
            const bool waited = waitFor([&] { return rawDoc(m.folder, m.ch1).contains(norm(forA).right(30)); }, 20000);
            check(waited, QStringLiteral("Desk's text is saved into its project"));
        }
        settle(3000);
        check(!rawDoc(m.folder, m.ch3).contains(tailOwn), QStringLiteral("... and Laptop's text does not reach Desk"));
        grabOn(b, QStringLiteral("own-laptop"));
    }
    QString err;
    check(!textOnDisk(rb, m.ch2, &err).isEmpty() && !textOnDisk(rc, m.ch1, &err).isEmpty(), QStringLiteral("both copies open as projects"), err);
    grabOn(c, QStringLiteral("left-study"));
    quit(c);
    quit(b);
    quit(a);
}

// ================================================================ S-F06 Live Sync off: nothing starts, nothing listens
void caseSF06()
{
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    Dev &b = f.add(QStringLiteral("Laptop"));
    if (!f.identities())
        return;
    f.pairAll();
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Quiet Novel"));
    if (!start(f, a, m.file) || !start(f, b, QString()))
        return;
    const QString uuid = shareAndJoin(a, {&b}, QStringLiteral("Quiet Novel"));
    if (uuid.isEmpty())
        return;
    const QString rb = replicaOf(b, uuid);
    check(takesConnections(a.port), QStringLiteral("(with Live Sync on, Desk takes a connection on its port %1)").arg(a.port));
    check(quit(b) && quit(a), QStringLiteral("both programs close"));

    step(QStringLiteral("Live Sync is turned off on both (File > Options > Live Sync)"));
    for (Dev *d : {&a, &b}) {
        if (!start(f, *d, QString()))
            return;
        trigger(*d, QStringLiteral("options"));
        waitWindow(*d, QStringLiteral("qb::OptionsDialog"));
        op(*d, "pick", {{"name", "optionPages"}, {"text", "Live Sync"}});
        settle(400);
        const bool wasOn = op(*d, "find", {{"name", "liveSyncOn"}}).value(QStringLiteral("checked")).toBool();
        click(*d, QStringLiteral("liveSyncOn"));
        settle(800);
        check(wasOn && !op(*d, "find", {{"name", "liveSyncOn"}}).value(QStringLiteral("checked")).toBool(),
              QStringLiteral("%1: Turn on Live Sync is unticked").arg(d->name));
        op(*d, "close", {{"in", "qb::OptionsDialog"}});
        quit(*d);
        QSettings s(confFile(*d), QSettings::IniFormat);
        check(!s.value(QStringLiteral("livesync/enabled"), true).toBool(), QStringLiteral("%1: the choice is kept in the settings").arg(d->name));
        d->switches = false; // (from now on the program runs as it is installed: its own port, discovery as it would be)
    }

    // 0.103.1 (item 222): the device that hosts the project works on it as on any project (its changes are published when it hosts
    // again); the copy joined from it stays read-only, and its note names the host. (0.105.0, item 246: the case checked the design
    // before 222 and failed on Desk.)
    for (Dev *d : {&a, &b}) {
        const bool host = d == &a;
        const QString file = host ? m.file : Project::resolveProjectFile(rb);
        step(QStringLiteral("%1 opens the shared project with Live Sync off").arg(d->name));
        const QString textFile = QFileInfo(file).absolutePath() + QStringLiteral("/content/") + m.ch1 + QStringLiteral("/text.md");
        const QByteArray before = fileBytes(textFile);
        if (!start(f, *d, file, QStringLiteral("Quiet Novel")))
            return;
        waitFor([] { return false; }, 4000);
        showOn(*d, QStringLiteral("Chapter One"));
        bool ro = false;
        const QString shown = editorText(*d, &ro);
        const QString typed = host ? QStringLiteral("Written on the host.") : QStringLiteral("Not allowed here.");
        op(*d, "focusEditor");
        typeOn(*d, typed, 60);
        waitTyped(*d, 10000);
        op(*d, "key", {{"keys", "Ctrl+S"}});
        settle(2000);
        QString notes;
        for (const QJsonValue &v : op(*d, "texts", {{"in", "qb::MainWindow"}}).value(QStringLiteral("texts")).toArray()) {
            const QString t = v.toObject().value(QStringLiteral("text")).toString();
            if (t.contains(QLatin1String("read-only"), Qt::CaseInsensitive))
                notes += t + QLatin1Char(' ');
        }
        if (host) {
            check(!ro && norm(editorText(*d)).contains(norm(typed)), QStringLiteral("Desk (it hosts): the project opens as any project, the text can be typed"));
            check(fileBytes(textFile) != before && QString::fromUtf8(fileBytes(textFile)).contains(typed),
                  QStringLiteral("Desk (it hosts): the change is saved in its own project folder (published when it hosts again)"));
            check(notes.isEmpty(), QStringLiteral("Desk (it hosts): no note says the project is read-only"), notes.trimmed());
        } else {
            check(ro || norm(editorText(*d)) == norm(shown), QStringLiteral("Laptop: the joined copy is read-only"));
            check(fileBytes(textFile) == before, QStringLiteral("Laptop: nothing typed reaches the joined copy's folder"));
            check(!notes.isEmpty(), QStringLiteral("Laptop: a note says the copy is read-only and how to work on it"));
        }
        const bool takes = takesConnections(col::kDefaultPort) || (d->port && takesConnections(d->port));
        check(!takes, QStringLiteral("%1: nothing listens (no connection is taken on Live Sync's port %2 or %3)").arg(d->name).arg(col::kDefaultPort).arg(d->port));
        check(serviceProcessesOf(*d).isEmpty() && !col::LocalServer::isServed(col::LocalLink::serverName(d->lsdir), 300),
              QStringLiteral("%1: no Live Sync service process runs, its socket is not served").arg(d->name));
        check(propOf(*d, QStringLiteral("liveSyncButton"), "visible") != QLatin1String("true"), QStringLiteral("%1: no Live Sync button shows").arg(d->name));
        grabOn(*d, QStringLiteral("off-") + d->name.toLower());
        quit(*d);
        check(serviceProcessesOf(*d).isEmpty(), QStringLiteral("%1: closing the program leaves no service process behind").arg(d->name));
    }
}

// ================================================================ S-F07 an encrypted project shared, hosted again after a restart
void caseSF07()
{
    encryptionSetUp();
    if (!qc::available()) {
        std::printf("SKIP  [crypto] this build has no encryption\n");
        return;
    }
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    Dev &b = f.add(QStringLiteral("Laptop"));
    // the run's keys on each device (Import Keys), the passphrase typed when the program asks
    const QString keyFolder = [] {
        const QString base = ctx().fixtures.isEmpty() ? ctx().dir + QStringLiteral("/enc-fixture") : ctx().fixtures + QStringLiteral("/enc-keys");
        const QStringList l = QDir(base + QStringLiteral("/keys")).entryList({QStringLiteral("Quillbinder Keys*")}, QDir::Dirs);
        return l.isEmpty() ? QString() : base + QStringLiteral("/keys/") + l.first();
    }();
    QString mine, recovery;
    for (Dev *d : {&a, &b}) {
        qc::KeyRing ring;
        const kf::Imported r = kf::importFolder(ring, keyFolder, kRunPass);
        check(r.ok && ring.save(d->data + QStringLiteral("/Quillbinder/keyring")), QStringLiteral("%1 has the keys").arg(d->name), r.error);
        mine = r.mine;
        recovery = r.recovery;
        d->passphrase = kRunPass;
    }
    if (!f.identities())
        return;
    f.pairAll();
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Sealed Novel"));
    QString err;
    check(qc::encryptFolder(m.folder, qc::Recipients{mine, recovery}, {}, &err), QStringLiteral("the project is encrypted"), err);
    if (!start(f, a, m.file) || !start(f, b, QString()))
        return;
    const QString uuid = shareAndJoin(a, {&b}, QStringLiteral("Sealed Novel"));
    if (uuid.isEmpty())
        return;
    const QString rb = replicaOf(b, uuid);
    // (this process reads both folders decrypted with the run's keys, as a program that has them open does; it writes nothing there)
    qb::vault::add(m.folder, {mine, recovery});
    qb::vault::add(rb, {mine, recovery});
    auto plainFiles = [](const QString &folder) {
        QStringList out;
        QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString fn = it.next();
            const QString rel = QDir(folder).relativeFilePath(fn);
            if (qb::vault::isPlainName(rel) || rel.contains(QLatin1String("qbstage")) || QFileInfo(fn).size() == 0)
                continue;
            QFile file(fn);
            if (file.open(QIODevice::ReadOnly) && !qb::vault::isSealedData(file.read(64)))
                out << rel;
        }
        return out;
    };
    showOn(a, QStringLiteral("Chapter One"));
    showOn(b, QStringLiteral("Chapter Two"));
    op(a, "focusEditor");
    const QString forA = wordsText(ctx().seed + 1, 200);
    typeOn(a, forA, 90);
    op(b, "focusEditor");
    const QString forB = wordsText(ctx().seed + 2, 200);
    typeOn(b, forB, 90);
    waitTyped(a, 40000);
    waitTyped(b, 40000);
    const QString shownA = editorText(a), shownB = editorText(b);
    QString d1, d2;
    {
        const bool waited = waitFor([&] { return sameEverywhere({m.folder, rb}, m.ch1, shownA, &d1) && sameEverywhere({m.folder, rb}, m.ch2, shownB, &d2); }, 40000);
        check(waited,
          QStringLiteral("both texts arrive in both folders (read with the keys)"), d1 + QStringLiteral(" || ") + d2);
    }
    const QString secret = norm(forA).right(24);
    auto plainAnywhere = [&](const QString &folder) {
        QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (it.hasNext()) {
            QFile file(it.next());
            if (file.open(QIODevice::ReadOnly) && norm(QString::fromUtf8(file.readAll())).contains(secret))
                return true;
        }
        return false;
    };
    QStringList pa = plainFiles(m.folder), pb = plainFiles(rb);
    check(pa.isEmpty() && pb.isEmpty(), QStringLiteral("every file of both folders is encrypted on disk, Live Sync's own too"), (pa + pb).mid(0, 6).join(QLatin1String(", ")));
    check(!plainAnywhere(m.folder) && !plainAnywhere(rb), QStringLiteral("the typed words are in no file as readable text"));

    step(QStringLiteral("the host's program is closed and started again"));
    check(quit(a), QStringLiteral("Desk closes"));
    {
        const bool waited = waitFor([&] { return !upToDate(buttonText(b)); }, 30000);
        check(waited, QStringLiteral("Laptop is not connected while Desk is gone"), buttonText(b));
    }
    if (!start(f, a, m.file))
        return;
    {
        const bool waited = waitFor([&] { return !uuidHostedBy(a, QStringLiteral("Sealed Novel")).isEmpty() && upToDate(buttonText(a)); }, 30000);
        check(waited,
          QStringLiteral("Desk hosts the encrypted project again (its Live Sync files read through the keys)"), buttonText(a));
    }
    {
        const bool waited = waitFor([&] { return upToDate(buttonText(b)); }, 60000);
        check(waited, QStringLiteral("Laptop is connected again"), buttonText(b));
    }
    op(b, "focusEditor");
    const QString moreB = wordsText(ctx().seed + 3, 150);
    typeOn(b, moreB, 90);
    waitTyped(b, 30000);
    const QString againB = editorText(b);
    {
        const bool waited = waitFor([&] { return sameEverywhere({m.folder, rb}, m.ch2, againB, &d2); }, 40000);
        check(waited, QStringLiteral("editing goes on after the restart"), d2);
    }
    pa = plainFiles(m.folder);
    pb = plainFiles(rb);
    check(pa.isEmpty() && pb.isEmpty(), QStringLiteral("after the restart every file is still encrypted"), (pa + pb).mid(0, 6).join(QLatin1String(", ")));
    grabOn(a, QStringLiteral("sealed-desk"));
    grabOn(b, QStringLiteral("sealed-laptop"));
    quit(b);
    quit(a);
}

// ================================================================ S-F08 one chapter written on two devices: the question through the window
// (until 0.110.0: a recovery draft compared, kept as a copy and taken over; the Recovery Drafts window is tested by the suite ls7)
void caseSF08()
{
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    Dev &b = f.add(QStringLiteral("Laptop"), Fleet::OnPartner);   // (Android 0.109.0: on the second tablet when there is one)
    if (!f.identities())
        return;
    f.pairAll();
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Draft Novel"));
    if (!start(f, a, m.file) || !start(f, b, QString()))
        return;
    const QString uuid = shareAndJoin(a, {&b}, QStringLiteral("Draft Novel"));
    if (uuid.isEmpty())
        return;
    const QString rb = replicaOf(b, uuid);
    step(QStringLiteral("Laptop writes in chapter one; Desk takes it over after the waiting time"));
    showOn(b, QStringLiteral("Chapter One"));
    op(b, "focusEditor");
    const QString forB = wordsText(ctx().seed + 1, 3000);
    typeOn(b, forB, 130);
    showOn(a, QStringLiteral("Chapter One"));
    waitFor([&] { return barButton(a, QStringLiteral("barReadOnly:Ask to Edit")); }, 20000);
    click(a, QStringLiteral("barReadOnly:Ask to Edit"));
    {
        const bool waited = waitFor([&] { return barButton(a, QStringLiteral("barWaiting:Take Over")); }, 40000);
        check(waited, QStringLiteral("no answer: Desk is offered Take Over"));
    }
    QString typedB;
    const int k0 = typedOn(b, &typedB);
    // (Android 0.109.1) the case needs Laptop typing at this moment: whether it still was (run 50948386603: Laptop's last save came
    // long before the takeover and no draft was needed; the driver's log says when and why the typing ended)
    const bool stillTyping = op(b, "typing").value(QStringLiteral("running")).toBool();
    fact(QStringLiteral("S-F08 Laptop's typing when Desk takes over"), QStringLiteral("%1 keys typed, %2").arg(k0).arg(stillTyping ? QStringLiteral("still typing") : QStringLiteral("not typing")));
    click(a, QStringLiteral("barWaiting:Take Over"));
    settle(2500);
    typedOn(b, nullptr, true);
    const QString wantB = norm(QStringLiteral("The first chapter begins here.") + typedB.left(k0));
    const QString tailB = wantB.right(40);
    {
        const bool waited = waitFor([&] { return allFilesText(rb).contains(tailB); }, 20000);
        check(waited, QStringLiteral("Laptop's text that was not sent is kept there"));
        // (Android 0.109.1) the check above reads every file of Laptop's copy: what Laptop's Live Sync counts
        fact(QStringLiteral("S-F08 Laptop's Live Sync after the takeover"),
             QString::fromUtf8(QJsonDocument(op(b, "liveSync").value(QStringLiteral("shared")).toArray()).toJson(QJsonDocument::Compact)));
    }
    // Desk writes on and leaves the document
    op(a, "focusEditor");
    const QString forA = wordsText(ctx().seed + 2, 120);
    typeOn(a, forA, 90);
    waitTyped(a, 30000);
    const QString tailA = norm(forA).right(30);
    {
        const bool waited = waitFor([&] { return rawDoc(rb, m.ch1).contains(tailA); }, 30000);
        check(waited, QStringLiteral("Desk's text after the takeover reaches Laptop's copy"));
    }
    showOn(a, QStringLiteral("Chapter Three"));

    step(QStringLiteral("Laptop is asked: Compare, Changed on Two Devices, Keep Both"));
    {
        const bool waited = waitFor([&] { return barButton(b, QStringLiteral("barQuestion:Compare")); }, 90000);
        check(waited, QStringLiteral("the bar over chapter one on Laptop: changed on two devices"), barsOf(b).value(QStringLiteral("barQuestion")));
        // (Android) what Laptop's window was told up to here: the host's answers, locks; the driver's log, in passing runs too
        fact(QStringLiteral("S-F08 Laptop's Live Sync log"), op(b, "liveSync").value(QStringLiteral("log")).toArray());
        check(barButton(b, QStringLiteral("barQuestion:My Version")) && barButton(b, QStringLiteral("barQuestion:Other Version")) && barButton(b, QStringLiteral("barQuestion:Keep Both")),
              QStringLiteral("... with My Version, Other Version and Keep Both"));
        const bool told = waitFor([&] { return barsOf(a).contains(QStringLiteral("barQuestions")); }, 15000);
        check(told, QStringLiteral("Desk, in chapter three, is told that something waits for a decision"), barsOf(a).keys().join(QLatin1Char(',')));
    }
    grabOn(b, QStringLiteral("question"));
    check(op(b, "action", {{"name", "lsQuestionList"}}).value(QStringLiteral("enabled")).toBool(), QStringLiteral("the Live Sync menu offers Changed on Two Devices..."));
    click(b, QStringLiteral("barQuestion:Compare"));
    check(waitWindow(b, QStringLiteral("questionsDialog")), QStringLiteral("Compare opens the window Changed on Two Devices"));
    {
        const bool waited = waitFor([&] { return ok(op(b, "pick", {{"name", "questionsTree"}, {"text", "Chapter One"}, {"in", "questionsDialog"}})); }, 10000);
        check(waited, QStringLiteral("it lists chapter one"), QJsonDocument(op(b, "items", {{"name", "questionsTree"}}).value(QStringLiteral("items")).toArray()).toJson(QJsonDocument::Compact));
    }
    settle(800);
    grabOn(b, QStringLiteral("window"), QStringLiteral("questionsDialog"));
    click(b, QStringLiteral("questionMerge"), QStringLiteral("questionsDialog"));
    const bool compared = waitWindow(b, QStringLiteral("qb::CompareDialog"), 15000);
    check(compared, QStringLiteral("Take Over Single Changes... opens the compare window"));
    if (compared) {
        settle(800);
        grabOn(b, QStringLiteral("compare"), QStringLiteral("qb::CompareDialog"));
        op(b, "close", {{"in", "qb::CompareDialog"}});
        settle(800);
    }
    if (!hasWindow(b, QStringLiteral("questionsDialog"))) {
        trigger(b, QStringLiteral("lsQuestionList"));
        waitWindow(b, QStringLiteral("questionsDialog"));
        op(b, "pick", {{"name", "questionsTree"}, {"text", "Chapter One"}, {"in", "questionsDialog"}});
        settle(500);
    }
    check(click(b, QStringLiteral("questionBoth"), QStringLiteral("questionsDialog")), QStringLiteral("Keep Both"));
    const QString copy = QStringLiteral("Chapter One (version of");
    const auto copyIn = [&](Dev &d) {
        const QStringList all = marksOf(d).keys();
        return std::any_of(all.begin(), all.end(), [&](const QString &t) { return t.startsWith(copy); });
    };
    {
        const bool waited = waitFor([&] { return copyIn(a) && copyIn(b); }, 30000);
        check(waited, QStringLiteral("\"Chapter One (version of ...)\" is in the binder of both devices"), QStringList(marksOf(a).keys()).join(QLatin1Char('|')));
        const bool gone = waitFor([&] { return !barsOf(a).contains(QStringLiteral("barQuestions")) && !barsOf(b).contains(QStringLiteral("barQuestion")); }, 20000);
        check(gone, QStringLiteral("... and nobody asks any more"));
    }
    grabOn(b, QStringLiteral("answered"), QStringLiteral("questionsDialog"));
    op(b, "close", {{"in", "questionsDialog"}});
    for (const QString &fo : {m.folder, rb}) {
        const bool waited = waitFor([&] { return rawDoc(fo, m.ch1).contains(tailA) && allFilesText(fo + QStringLiteral("/content")).contains(tailB) && allFilesText(fo + QStringLiteral("/conflicts")).isEmpty(); }, 20000);
        check(waited, QStringLiteral("both versions are documents of the project in %1").arg(fo.section(QLatin1Char('/'), -2)), rawDoc(fo, m.ch1).right(60));
    }
    quit(b);
    quit(a);
}

// ================================================================ S-F16 a device away from home (0.111.0)
// What 0.111.0 is made for: one writer with several devices. Laptop goes away, writes alone, is closed and opened again there, and is
// brought together with Desk when both can reach each other again. Desk wrote in the meantime, too.
void caseSF16()
{
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    Dev &b = f.add(QStringLiteral("Laptop"));
    if (!f.identities())
        return;
    f.pairAll();
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Travel Novel"));
    if (!start(f, a, m.file) || !start(f, b, QString()))
        return;
    const QString uuid = shareAndJoin(a, {&b}, QStringLiteral("Travel Novel"));
    if (uuid.isEmpty())
        return;
    const QString rb = replicaOf(b, uuid);
    {
        const bool waited = waitFor([&] { return buttonText(b) == QLatin1String("Everything sent"); }, 30000);
        check(waited, QStringLiteral("before it leaves, Laptop says \"Everything sent\""), buttonText(b));
    }
    grabOn(b, QStringLiteral("before"));

    step(QStringLiteral("Laptop is away: neither can reach the other, and both write"));
    const auto away = [&](bool on) {
        for (Dev *d : {&a, &b}) {
            QFile bf(d->lsdir + QStringLiteral("/ls-block.txt"));
            if (!on)
                bf.remove();
            else if (bf.open(QIODevice::WriteOnly | QIODevice::Truncate))
                bf.write(((d == &a ? b.id : a.id) + QLatin1Char('\n')).toUtf8());
        }
    };
    away(true);
    {
        const bool waited = waitFor([&] { return barsOf(b).value(QStringLiteral("barOffline")).contains(QLatin1String("You can go on writing")); }, 60000);
        check(waited, QStringLiteral("Laptop says that it is not connected, and that writing goes on"), barsOf(b).value(QStringLiteral("barOffline")) + QStringLiteral(" | ") + buttonText(b));
        check(barsOf(b).value(QStringLiteral("barOffline")).contains(QLatin1String("Last active device: Desk")), QStringLiteral("... and which device was active last, and when"),
              barsOf(b).value(QStringLiteral("barOffline")));
    }
    grabOn(b, QStringLiteral("away"));
    showOn(b, QStringLiteral("Chapter Two"));
    op(b, "focusEditor");
    const QString two = wordsText(ctx().seed + 1, 120);
    typeOn(b, two, 90);
    waitTyped(b, 30000);
    {
        bool readOnly = false;
        const QString shown = editorText(b, &readOnly);
        check(norm(shown).contains(norm(two).right(40)), QStringLiteral("what is typed on the way is in Laptop's editor"),
              QStringLiteral("%1 | read-only %2 | %3").arg(shown.right(60)).arg(readOnly).arg(barsOf(b).values().join(QStringLiteral(" / "))));
        grabOn(b, QStringLiteral("typed-away"));
    }
    showOn(b, QStringLiteral("Chapter One"));
    op(b, "focusEditor");
    const QString oneB = wordsText(ctx().seed + 2, 90);
    typeOn(b, oneB, 90);
    waitTyped(b, 30000);
    const QString shownOneB = editorText(b);
    // Desk in the meantime: chapter three, and chapter one, too
    showOn(a, QStringLiteral("Chapter Three"));
    op(a, "focusEditor");
    const QString three = wordsText(ctx().seed + 3, 120);
    typeOn(a, three, 90);
    waitTyped(a, 30000);
    showOn(a, QStringLiteral("Chapter One"));
    op(a, "focusEditor");
    const QString oneA = wordsText(ctx().seed + 4, 90);
    typeOn(a, oneA, 90);
    waitTyped(a, 30000);
    check(!barsOf(a).contains(QStringLiteral("barReadOnly")) && !barsOf(b).contains(QStringLiteral("barReadOnly")), QStringLiteral("neither device was read-only"),
          barsOf(a).keys().join(QLatin1Char(',')) + QStringLiteral(" | ") + barsOf(b).keys().join(QLatin1Char(',')));
    {
        const bool waited = waitFor([&] { return rawDoc(rb, m.ch2).contains(norm(two).right(40)) && rawDoc(rb, m.ch1) == norm(shownOneB); }, 20000);
        check(waited, QStringLiteral("what was written on the way is in Laptop's own copy at once"), rawDoc(rb, m.ch2).right(60));
    }

    step(QStringLiteral("Laptop is closed and opened again, still away"));
    quit(b);
    if (!start(f, b, rb))
        return;
    showOn(b, QStringLiteral("Chapter Two"));
    {
        const bool waited = waitFor([&] { return norm(editorText(b)).contains(norm(two).right(40)); }, 20000);
        check(waited, QStringLiteral("the text is there"), editorText(b).right(60));
    }
    op(b, "focusEditor");
    const QString more = wordsText(ctx().seed + 5, 80);
    typeOn(b, more, 90);
    waitTyped(b, 30000);
    const QString shownTwo = editorText(b);
    check(norm(shownTwo).contains(norm(more).right(40)), QStringLiteral("... and writing goes on"), shownTwo.right(60));
    settle(3000);
    grabOn(b, QStringLiteral("away-again"));

    step(QStringLiteral("Laptop is home again"));
    away(false);
    QElapsedTimer home;
    home.start();
    QString detail;
    {
        const bool waited = waitFor([&] { return sameEverywhere({m.folder, rb}, m.ch2, shownTwo, &detail); }, 90000);
        check(waited, QStringLiteral("chapter two, written on Laptop only, is on both"), detail);
        const bool third = waitFor([&] { return rawDoc(rb, m.ch3).contains(norm(three).right(40)); }, 30000);
        check(third, QStringLiteral("chapter three, written on Desk only, is on both"), rawDoc(rb, m.ch3).right(60));
    }
    fact(QStringLiteral("S-F16 brought together after"), QStringLiteral("%1 s").arg(home.elapsed() / 1000.0, 0, 'f', 1));
    showOn(b, QStringLiteral("Chapter One"));
    {
        const bool waited = waitFor([&] { return barsOf(a).contains(QStringLiteral("barQuestion")) && barsOf(b).contains(QStringLiteral("barQuestion")); }, 60000);
        check(waited, QStringLiteral("chapter one, written on both, is asked about on both"), barsOf(b).value(QStringLiteral("barQuestion")));
        check(QDir(m.folder + QStringLiteral("/conflicts")).entryList({QStringLiteral("*.json")}, QDir::Files).size() == 1, QStringLiteral("... and nothing else is"),
              QDir(m.folder + QStringLiteral("/conflicts")).entryList(QDir::Files).join(QLatin1Char(',')));
    }
    grabOn(b, QStringLiteral("home"));
    check(click(b, QStringLiteral("barQuestion:My Version")), QStringLiteral("Laptop, the device in use, chooses My Version"));
    {
        const bool waited = waitFor([&] { return sameEverywhere({m.folder, rb}, m.ch1, shownOneB, &detail) && !barsOf(a).contains(QStringLiteral("barQuestion")) && !barsOf(b).contains(QStringLiteral("barQuestion")); }, 60000);
        check(waited, QStringLiteral("its version is chapter one's text on both, and nobody asks any more"), detail);
        check(allFilesText(m.folder).contains(norm(oneA).right(40)) && allFilesText(rb).contains(norm(oneA).right(40)), QStringLiteral("... Desk's version is kept as a snapshot on both"),
              snapshotTitlesOf(m.folder, m.ch1).join(QStringLiteral(" | ")));
    }
    {
        const bool waited = waitFor([&] { return upToDate(buttonText(a)) && buttonText(b) == QLatin1String("Everything sent"); }, 30000);
        check(waited, QStringLiteral("Laptop says \"Everything sent\" again"), buttonText(a) + QStringLiteral(" | ") + buttonText(b));
    }
    grabOn(b, QStringLiteral("answered"));
    quit(b);
    quit(a);
}

// ================================================================ A-L01 a shared project on a tablet that Android puts away (Android 0.111.0)
// The tablet of this case is the fifth second process (ChildActivity5): Android puts it away as it does the program itself; Qt stops its
// timers, its sockets and its event loop, and nothing it left undone goes on. The other device (Desk) keeps running.
//   1  typed, and the screen goes off in the same second; Android ends the program there: every word is on the drive and reaches Desk
//   2  the screen off for 45 s while Desk writes: soon after the return the tablet has Desk's text
//   3  another program in front, and the connection ends meanwhile: back in front, the first words go into the text at once, and the
//      tablet says that it is not connected; then the two are brought together
//   4  the tablet is the host and is put away: it closes nothing, but Desk notices it, goes on alone and loses nothing
namespace {
// whether the program really is put away: it answers nothing (its answer comes at the return; the next question drops it, see call())
bool standsStill(Dev &d) { return call(d, {{"op", "windows"}}, 3000).value(QStringLiteral("error")).toString() == QLatin1String("no answer"); }
} // namespace

void caseAL01()
{
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    Dev &b = f.add(QStringLiteral("Tablet"));
    b.putAway = true;
    if (!f.identities())
        return;
    f.pairAll();
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Travel Novel"));
    if (!start(f, a, m.file) || !start(f, b, QString()))
        return;
    const QString uuid = shareAndJoin(a, {&b}, QStringLiteral("Travel Novel"));
    if (uuid.isEmpty())
        return;
    const QString rb = replicaOf(b, uuid);
    QString detail;
    {
        const bool waited = waitFor([&] { return buttonText(b) == QLatin1String("Everything sent"); }, 30000);
        check(waited, QStringLiteral("the tablet says \"Everything sent\""), buttonText(b));
    }

    step(QStringLiteral("typed on the tablet, and the screen goes off at once; Android ends the program there"));
    showOn(b, QStringLiteral("Chapter Two"));
    op(b, "focusEditor");
    const QString two = wordsText(ctx().seed + 1, 160);
    typeOn(b, two, 20);
    waitTyped(b, 30000);
    const QString shownTwo = editorText(b);
    check(norm(shownTwo).contains(norm(two).right(40)), QStringLiteral("(the words are in the editor)"), shownTwo.right(60));
    check(outsideSteps({QStringLiteral("input keyevent 223"), QStringLiteral("sleep 5")}, 60000), QStringLiteral("(the script switched the screen off)"));
    check(standsStill(b), QStringLiteral("(the tablet's program is put away: it answers nothing)"));
    // (the case reads the tablet's files itself: its program does not answer now. The last words are in the document's file when the host's
    // answer was there before Android stopped the program; else they wait in the same folder to be sent, livesync-local/)
    const bool inFile = rawDoc(rb, m.ch2) == norm(shownTwo);
    check(inFile || allFilesText(rb).contains(norm(shownTwo)), QStringLiteral("every word is on the tablet's drive while the program is put away"), rawDoc(rb, m.ch2).right(60));
    note(QStringLiteral("the last words: %1").arg(inFile ? QStringLiteral("in the document's file") : QStringLiteral("waiting to be sent")));
    killDev(b);
    check(outsideSteps({QStringLiteral("wake")}, 60000), QStringLiteral("(the script switched the screen on)"));
    if (!start(f, b, rb))
        return;
    showOn(b, QStringLiteral("Chapter Two"));
    {
        const bool waited = waitFor([&] { return norm(editorText(b)) == norm(shownTwo); }, 20000);
        check(waited, QStringLiteral("started again, the tablet shows every word"), editorText(b).right(60));
        const bool both = waitFor([&] { return sameEverywhere({m.folder, rb}, m.ch2, shownTwo, &detail); }, 60000);
        check(both, QStringLiteral("... and Desk has them, too"), detail);
    }

    step(QStringLiteral("the screen off for 45 s; Desk writes meanwhile"));
    // (Desk's editor takes the focus and with it the front, so Android puts the tablet's program away; Desk brings it back)
    const int tabletTask = op(b, "front").value(QStringLiteral("task")).toInt(-1);
    showOn(a, QStringLiteral("Chapter Three"));
    op(a, "focusEditor");
    settle(1000);
    check(tabletTask >= 0 && ok(op(a, "front", {{"task", tabletTask}})), QStringLiteral("(the tablet's program is in front)"), QString::number(tabletTask));
    settle(1000);
    waitFor([&] { return buttonText(b) == QLatin1String("Everything sent"); }, 30000);
    const QString three = wordsText(ctx().seed + 2, 120);
    typeOn(a, three, 350); // (about 45 s: Desk writes on while the screen is off, it is not put away)
    check(outsideSteps({QStringLiteral("input keyevent 223"), QStringLiteral("sleep 45"), QStringLiteral("wake")}, 120000), QStringLiteral("(the script switched the screen off and on)"));
    QElapsedTimer back;
    back.start();
    {
        const bool answers = waitFor([&] { return !standsStill(b); }, 20000);
        check(answers, QStringLiteral("back in front, the tablet's program goes on"));
        fact(QStringLiteral("A-L01 the tablet's program goes on after the return"), QStringLiteral("%1 s").arg(back.elapsed() / 1000.0, 0, 'f', 1));
        if (!answers) // (what the screen shows, and where each process stands)
            outsideSteps({QStringLiteral("screen still"), QStringLiteral("stacks")}, 180000);
    }
    waitTyped(a, 60000);
    {
        const bool waited = waitFor([&] { return rawDoc(rb, m.ch3).contains(norm(three).right(40)); }, 60000);
        check(waited, QStringLiteral("the tablet has what Desk wrote while it was put away"), rawDoc(rb, m.ch3).right(60));
        fact(QStringLiteral("A-L01 Desk's text on the tablet after the return"), QStringLiteral("%1 s").arg(back.elapsed() / 1000.0, 0, 'f', 1));
    }
    grabOn(b, QStringLiteral("back"));

    step(QStringLiteral("another program in front; the connection ends meanwhile"));
    const int task = op(b, "front").value(QStringLiteral("task")).toInt(-1);
    settle(1000);
    showOn(b, QStringLiteral("Chapter One"));
    op(b, "focusEditor");
    settle(1500);
    op(a, "front");
    settle(8000);
    QFile block(a.lsdir + QStringLiteral("/ls-block.txt")); // (Desk refuses the tablet: it closes the connection, which the tablet cannot see now)
    if (block.open(QIODevice::WriteOnly | QIODevice::Truncate))
        block.write((b.id + QLatin1Char('\n')).toUtf8());
    block.close();
    settle(5000);
    check(task >= 0 && ok(op(a, "front", {{"task", task}})), QStringLiteral("(the tablet's program comes back in front)"), QString::number(task));
    settle(700);
    back.restart();
    const QString one = wordsText(ctx().seed + 3, 120);
    typeOn(b, one, 60);
    waitTyped(b, 60000);
    {
        bool readOnly = false;
        const bool waited = waitFor([&] { return norm(editorText(b, &readOnly)).contains(norm(one)); }, 20000);
        check(waited, QStringLiteral("typed in the second of the return: every word is in the text"), QStringLiteral("%1 | read-only %2").arg(editorText(b).right(160)).arg(readOnly));
        // (half a minute after the last word of the host the tablet hosts the project itself: "Up to date", which it says only while no other
        // device is there. It has been away for longer than that when the connection did not come back between the two times that it was put
        // away, and then the bar is gone before anybody could read it: run 52031818450)
        QString said;
        const bool says = waitFor([&] {
            said = buttonText(b);
            return said == QLatin1String("Up to date") || barsOf(b).value(QStringLiteral("barOffline")).contains(QLatin1String("You can go on writing"));
        }, 40000);
        check(says, QStringLiteral("the tablet says that no other device is there: not connected and writing goes on, or it hosts the project itself"),
              barsOf(b).values().join(QStringLiteral(" / ")) + QStringLiteral(" | ") + buttonText(b));
        note(QStringLiteral("the tablet says: ") + said);
        fact(QStringLiteral("A-L01 the tablet knows that it is alone after the return"), QStringLiteral("%1 s").arg(back.elapsed() / 1000.0, 0, 'f', 1));
    }
    grabOn(b, QStringLiteral("alone"));
    const QString shownOne = editorText(b);
    block.remove();
    {
        const bool waited = waitFor([&] { return sameEverywhere({m.folder, rb}, m.ch1, shownOne, &detail); }, 90000);
        check(waited, QStringLiteral("connected again, both devices have it"), detail);
        check(QDir(m.folder + QStringLiteral("/conflicts")).entryList({QStringLiteral("*.json")}, QDir::Files).isEmpty(), QStringLiteral("... and nobody is asked anything"));
        const bool sent = waitFor([&] { return buttonText(b) == QLatin1String("Everything sent"); }, 30000);
        check(sent, QStringLiteral("the tablet says \"Everything sent\""), buttonText(b));
    }
    quit(b);
    quit(a);

    step(QStringLiteral("the tablet hosts a project and is put away"));
    const Made n = makeProject(b.root + QStringLiteral("/projects"), QStringLiteral("Second Novel"));
    if (!start(f, a, QString()) || !start(f, b, n.file))
        return;
    const QString second = shareAndJoin(b, {&a}, QStringLiteral("Second Novel"));
    if (second.isEmpty())
        return;
    const QString ra = replicaOf(a, second);
    const int hostTask = op(b, "front").value(QStringLiteral("task")).toInt(-1);
    settle(1000);
    op(a, "front");
    back.restart();
    settle(2000);
    check(standsStill(b), QStringLiteral("(the tablet's program is put away: it answers nothing)"));
    {
        const bool says = waitFor([&] { return barsOf(a).value(QStringLiteral("barOffline")).contains(QLatin1String("You can go on writing")); }, 60000);
        check(says, QStringLiteral("Desk notices that the host does not answer any more, and says that writing goes on"), barsOf(a).values().join(QStringLiteral(" / ")) + QStringLiteral(" | ") + buttonText(a));
        fact(QStringLiteral("A-L01 Desk knows that the host is put away"), QStringLiteral("%1 s").arg(back.elapsed() / 1000.0, 0, 'f', 1));
    }
    grabOn(a, QStringLiteral("host-away"));
    showOn(a, QStringLiteral("Chapter Two"));
    op(a, "focusEditor");
    const QString late = wordsText(ctx().seed + 4, 120);
    typeOn(a, late, 60);
    waitTyped(a, 60000);
    const QString shownLate = editorText(a);
    check(norm(shownLate).contains(norm(late)), QStringLiteral("Desk writes a document meanwhile"), shownLate.right(160));
    check(hostTask >= 0 && ok(op(a, "front", {{"task", hostTask}})), QStringLiteral("(the tablet's program comes back in front)"), QString::number(hostTask));
    settle(1500); // (its late answer to standsStill comes now and is dropped)
    {
        const bool waited = waitFor([&] { return sameEverywhere({n.folder, ra}, n.ch2, shownLate, &detail); }, 90000);
        check(waited, QStringLiteral("the tablet is back: both devices have what Desk wrote"), detail);
    }
    quit(a);
    quit(b);
}

// ================================================================ A-L02 a server asks a tablet to open its locks (Android 0.112.0)
// The server is a stand-in: a Live Sync service in this process that calls itself a Quillbinder server and asks as the real one does (its
// locks are a random secret, encrypted to the writer's key). It calls the tablet every two seconds; the real one does every twenty. The
// tablet is reached at its own address in the network, so that its interfaces decide whether that is "at home".
//   1  in front, an encrypted project open that is not shared: the tablet gives its share by itself, and no window asks
//   2  the screen off, and an Emergency Opening is asked for: nothing is given; the window comes when the program is in front again
//   3  the window is open when the screen goes off: it is there once at the return; Don't Allow gives nothing
//   4  the addresses of a VPN are not "at home"
void caseAL02()
{
    encryptionSetUp();
    if (!qc::available()) {
        std::printf("SKIP  [crypto] this build has no encryption\n");
        return;
    }
    const kf::Roles writer = kf::roles();
    check(writer.complete(), QStringLiteral("(the run has the writer's two keys)"));
    if (!writer.complete())
        return;
    Fleet f;
    Dev &b = f.add(QStringLiteral("Tablet"));
    b.putAway = true;
    b.passphrase = kRunPass;
    {
        const QString base = ctx().fixtures.isEmpty() ? ctx().dir + QStringLiteral("/enc-fixture") : ctx().fixtures + QStringLiteral("/enc-keys");
        const QStringList l = QDir(base + QStringLiteral("/keys")).entryList({QStringLiteral("Quillbinder Keys*")}, QDir::Dirs);
        qc::KeyRing ring;
        const kf::Imported r = kf::importFolder(ring, l.isEmpty() ? QString() : base + QStringLiteral("/keys/") + l.first(), kRunPass);
        check(r.ok && r.mine == writer.mine && ring.save(b.data + QStringLiteral("/Quillbinder/keyring")), QStringLiteral("(the tablet has the keys)"), r.error);
    }
    if (!f.identities())
        return;

    // the server
    const std::unique_ptr<col::net::DeviceIdentity> id = col::net::DeviceIdentity::createEphemeral(QStringLiteral("NAS"));
    auto nas = std::make_unique<Dev>();
    nas->name = QStringLiteral("NAS");
    nas->root = Fleet::rootOf(nas->name);
    nas->lsdir = nas->root + QStringLiteral("/livesync");
    nas->port = freePort();
    nas->id = id->deviceId();
    nas->spki = id->publicKeyDer();
    QDir().mkpath(nas->lsdir);
    const QString nasDir = nas->lsdir, nasId = nas->id;
    const quint16 nasPort = nas->port;
    f.devs.push_back(std::move(nas));
    f.pairAll();
    {
        col::net::PeerStore known(b.lsdir); // (what a device keeps of a server that it was paired with)
        col::net::PeerRecord r;
        check(known.find(id->pin(), &r), QStringLiteral("(the tablet was paired with the server)"));
        r.server = true;
        known.add(r);
        // its other name, that of its encrypted projects: the tablet has met it with open locks before. So Live Sync starts there by itself, although
        // no shared project is open (item 212 of 0.103.0: otherwise it waits; until this case found it, such a tablet never heard the server)
        const std::unique_ptr<col::net::DeviceIdentity> other = col::net::DeviceIdentity::createEphemeral(QStringLiteral("NAS"));
        col::net::PeerRecord v = r;
        v.pin = other->pin();
        v.publicKey = other->publicKeyDer();
        v.vaultOf = nasId;
        v.vaultFingerprint = writer.mine;
        v.vaultKey = qc::KeyRing::device().exportPublicKey(writer.mine);
        v.vaultProof = "signed";
        known.add(v);
    }
    col::Service::Config c;
    c.dir = nasDir;
    c.identity = id.get();
    c.deviceName = QStringLiteral("NAS");
    c.port = nasPort;
    c.discovery = false;
    c.localSocket = false;
    c.server = true;
    col::Service server(c);
    QString kind, nonce, why;
    const QString locks = QStringLiteral("locks-of-the-case");
    const QByteArray secret = QCryptographicHash::hash("a share", QCryptographicHash::Sha256), emergency = QCryptographicHash::hash("the key of all", QCryptographicHash::Sha256);
    struct Said {
        QString kind, nonce, state;
        QByteArray secret;
    };
    QList<Said> said;
    server.setVaultAsk([&](const QString &) {
        QJsonObject o{{"open", false}};
        if (kind.isEmpty())
            return o;
        const bool all = kind == QLatin1String("emergency");
        const QByteArray text = col::serverlocks::toText(all ? col::serverlocks::Purpose::Emergency : col::serverlocks::Purpose::Share, locks, nasId, all ? emergency : secret);
        o.insert(QStringLiteral("asks"), QJsonArray{QJsonObject{{"kind", kind}, {"id", locks}, {"nonce", nonce}, {"writer", writer.mine}, {"recovery", writer.recovery},
                                                               {"message", QString::fromLatin1(qc::KeyRing::device().encrypt(text, {writer.mine}, nullptr, true))}}});
        return o;
    });
    QObject::connect(&server, &col::Service::vaultAnswered, &server, [&](const QString &, const QJsonObject &a) {
        for (const QJsonValue &v : a.value(QStringLiteral("answers")).toArray()) {
            const QJsonObject o = v.toObject();
            said << Said{o.value(QStringLiteral("kind")).toString(), o.value(QStringLiteral("nonce")).toString(), o.value(QStringLiteral("state")).toString(),
                         QByteArray::fromBase64(o.value(QStringLiteral("secret")).toString().toLatin1())};
        }
    });
    const auto last = [&](const QString &n) { // the last answer to the question `n`
        for (auto it = said.crbegin(); it != said.crend(); ++it)
            if (it->nonce == n)
                return *it;
        return Said();
    };
    const auto given = [&](const QString &n) {
        return std::any_of(said.cbegin(), said.cend(), [&](const Said &s) { return s.nonce == n && (s.state == QLatin1String("given") || !s.secret.isEmpty()); });
    };
    const bool runs = server.start(&why);
    check(runs, QStringLiteral("(the stand-in for the server runs)"), why);
    if (!runs)
        return;
    // the tablet's address in its network
    QHostAddress mine;
    QStringList cards;
    for (const QNetworkInterface &i : QNetworkInterface::allInterfaces())
        for (const QNetworkAddressEntry &e : i.addressEntries()) {
            cards << QStringLiteral("%1 (type %2, flags %3) %4/%5").arg(i.name()).arg(int(i.type())).arg(int(i.flags())).arg(e.ip().toString()).arg(e.prefixLength());
            if (mine.isNull() && !e.ip().isLoopback() && e.ip().protocol() == QAbstractSocket::IPv4Protocol && (i.flags() & QNetworkInterface::IsUp))
                mine = e.ip();
        }
    note(QStringLiteral("the tablet's network: ") + cards.join(QLatin1String("; ")));
    fact(QStringLiteral("A-L02 the tablet's network"), QJsonArray::fromStringList(cards));
    check(!mine.isNull(), QStringLiteral("(the tablet has an address in a network)"), cards.join(QLatin1String("; ")));
    server.setPeerAddress(b.id, mine.toString(), b.port);
    QTimer look;
    QObject::connect(&look, &QTimer::timeout, &server, [&server] { server.fetchRemoteProjects(); });
    look.start(2000);

    const Made m = makeProject(b.root + QStringLiteral("/projects"), QStringLiteral("Sealed Novel"));
    check(qc::encryptFolder(m.folder, qc::Recipients{writer.mine, writer.recovery}, {}, &why), QStringLiteral("(an encrypted project)"), why);
    if (!start(f, b, m.file))
        return;
    const auto asks = [&] { // how many windows of the question the tablet shows
        int n = 0;
        for (const QJsonValue &v : op(b, "windows").value(QStringLiteral("windows")).toArray())
            n += v.toObject().value(QStringLiteral("name")).toString() == QLatin1String("vaultAskDialog");
        return n;
    };
    QElapsedTimer t;

    step(QStringLiteral("at home, the program in front: the server has started and asks for the share"));
    nonce = QStringLiteral("n1");
    kind = QStringLiteral("open");
    t.start();
    {
        const bool came = waitFor([&] { return given(QStringLiteral("n1")); }, 30000);
        check(came && last(QStringLiteral("n1")).secret == secret, QStringLiteral("the tablet gives it by itself"), last(QStringLiteral("n1")).state);
        fact(QStringLiteral("A-L02 the share at home"), QStringLiteral("%1 s").arg(t.elapsed() / 1000.0, 0, 'f', 1));
        check(asks() == 0, QStringLiteral("... and no window asks"));
    }

    step(QStringLiteral("the screen off; an Emergency Opening is asked for meanwhile"));
    kind.clear();
    check(outsideSteps({QStringLiteral("input keyevent 223"), QStringLiteral("sleep 5")}, 60000), QStringLiteral("(the script switched the screen off)"));
    check(standsStill(b), QStringLiteral("(the tablet's program is put away: it answers nothing)"));
    nonce = QStringLiteral("n2");
    kind = QStringLiteral("emergency");
    settle(15000);
    check(!given(QStringLiteral("n2")), QStringLiteral("nothing is given while the program is put away"), last(QStringLiteral("n2")).state);
    check(outsideSteps({QStringLiteral("wake")}, 60000), QStringLiteral("(the script switched the screen on)"));
    t.restart();
    {
        const bool came = waitFor([&] { return hasWindow(b, QStringLiteral("vaultAskDialog")); }, 40000);
        check(came, QStringLiteral("in front again, the tablet asks"), last(QStringLiteral("n2")).state);
        fact(QStringLiteral("A-L02 the question after the return"), QStringLiteral("%1 s").arg(t.elapsed() / 1000.0, 0, 'f', 1));
    }
    settle(3000);
    outsideSteps({QStringLiteral("screen question")}, 60000);
    check(asks() == 1 && propOf(b, QStringLiteral("vaultAskDialog"), "windowTitle") == QLatin1String("Emergency Opening") && !given(QStringLiteral("n2")),
          QStringLiteral("... once, for the Emergency Opening, and gives nothing before the answer"),
          QStringLiteral("%1 | %2").arg(asks()).arg(propOf(b, QStringLiteral("vaultAskDialog"), "windowTitle")));
    check(click(b, QStringLiteral("vaultAskAllow")), QStringLiteral("(Allow)"));
    {
        const bool came = waitFor([&] { return given(QStringLiteral("n2")); }, 30000);
        check(came && last(QStringLiteral("n2")).secret == emergency, QStringLiteral("allowed: the server has the key"), last(QStringLiteral("n2")).state);
    }

    step(QStringLiteral("the question is open when the screen goes off"));
    nonce = QStringLiteral("n3");
    {
        const bool came = waitFor([&] { return hasWindow(b, QStringLiteral("vaultAskDialog")); }, 30000);
        check(came, QStringLiteral("another Emergency Opening is asked for by itself"), last(QStringLiteral("n3")).state);
    }
    settle(1000);
    check(outsideSteps({QStringLiteral("input keyevent 223"), QStringLiteral("sleep 12"), QStringLiteral("wake")}, 90000), QStringLiteral("(the script switched the screen off and on)"));
    waitFor([&] { return !standsStill(b); }, 20000);
    settle(6000);
    outsideSteps({QStringLiteral("screen again")}, 60000);
    check(asks() == 1, QStringLiteral("the window is there once"), QString::number(asks()));
    check(!given(QStringLiteral("n3")) && last(QStringLiteral("n3")).state == QLatin1String("asking"), QStringLiteral("... and nothing was given"), last(QStringLiteral("n3")).state);
    check(click(b, QStringLiteral("vaultAskRefuse")), QStringLiteral("(Don't Allow)"));
    {
        const bool came = waitFor([&] { return last(QStringLiteral("n3")).state == QLatin1String("refused"); }, 30000);
        check(came && !given(QStringLiteral("n3")) && asks() == 0, QStringLiteral("Don't Allow gives nothing, and the window is gone"), last(QStringLiteral("n3")).state);
    }
    kind.clear();

    step(QStringLiteral("a VPN"));
    check(col::serverlocks::isAtHome(mine, mine), QStringLiteral("the tablet's own network is \"at home\""));
    outsideSteps({QStringLiteral("vpn on")}, 60000);
    const QHostAddress inVpn(QStringLiteral("10.77.0.2"));
    const bool there = waitFor([&] { return QNetworkInterface::allAddresses().contains(inVpn); }, 5000);
    check(there, QStringLiteral("(the tablet has an address in a VPN)"));
    check(!col::serverlocks::isAtHome(inVpn, QHostAddress(QStringLiteral("10.77.0.1"))) && col::serverlocks::isAtHome(mine, mine), QStringLiteral("... and that is not"));
    outsideSteps({QStringLiteral("vpn off")}, 60000);
    quit(b);
    look.stop();
    server.stop();
}

// ================================================================ S-F09 Co-Op: live writing with one write token (0.105.0, item 250)
// The writer's typing reaches the watcher live (well before a save could carry it); the watcher sees the writer's cursor with the
// writer's name and color and the new text tinted; the watcher cannot type while the writer holds the token; the token is free 5 s
// after the writer's last change and the watcher takes it by typing; nothing typed is lost at the handover.
namespace {
// how long until a word typed on one device shows on the other: from the moment the writer's editor holds it
qint64 arrivalOf(Dev &writer, Dev &watcher, const QString &word, int ms)
{
    if (!waitFor([&] { return editorText(writer).contains(word); }, ms))
        return -1;
    QElapsedTimer t;
    t.start();
    if (!waitFor([&] { return editorText(watcher).contains(word); }, ms))
        return -1;
    return t.elapsed();
}
QJsonObject editorOf(Dev &d) { return op(d, "editor"); }

// (Android 0.109.1) S-F09 timed on the tablets themselves. A question of the case to the program on the other tablet takes its own
// time (tens to hundreds of ms on busy emulators): the measure above (ask both programs until the word shows) added that time to each
// arrival, and S-F09 missed its 0.5 s goal by it in most runs; its "1 s after Desk's last key" was counted from when the case's
// question found Desk's typing over, seconds late when the case was busy with the steps before, so that Laptop's keys came when
// Desk had been quiet for 4 s and were held for the token (coop::askAgain), as they should be then. Now each program's driver notes on
// its own clock when it typed each key and when a word first showed in its editor; the case carries those times to its own clock
// over the middle of its question's way there and back, so each is off by at most half of that way (the facts show it).
QElapsedTimer &caseClock()
{
    static QElapsedTimer t;
    if (!t.isValid())
        t.start();
    return t;
}

struct Stamp {
    qint64 at = -1;     // on the case's clock (ms); -1: not yet
    qint64 way = 0;     // the question's way there and back (ms): `at` is off by at most half of it
    bool early = false; // a word that was in the editor before it was looked for (its time says nothing)
};

Stamp stampOf(Dev &d, const char *name, const QJsonObject &args, const char *key)
{
    Stamp s;
    const qint64 t0 = caseClock().elapsed();
    const QJsonObject o = op(d, name, args);
    const qint64 t1 = caseClock().elapsed();
    s.way = t1 - t0;
    const qint64 since = qint64(o.value(QLatin1String(key)).toDouble(-1));
    s.at = since < 0 ? -1 : (t0 + t1) / 2 - since;
    s.early = o.value(QStringLiteral("early")).toBool();
    return s;
}
Stamp lastKeyOf(Dev &d) { return stampOf(d, "typing", {}, "sinceLastKey"); }
Stamp firstKeyOf(Dev &d) { return stampOf(d, "typing", {}, "sinceFirstKey"); }
// the writer's last key of a word of the text it types now; when a word first showed in the editor (watchFor first)
Stamp wordTypedOn(Dev &d, const QString &word) { return stampOf(d, "typing", {{"word", word}}, "sinceWord"); }
Stamp wordSeenOn(Dev &d, const QString &word) { return stampOf(d, "seen", {{"word", word}}, "since"); }
void watchFor(Dev &d, const QStringList &words) { op(d, "watchWords", {{"words", QJsonArray::fromStringList(words)}}); }

constexpr qint64 kShortWay = 30;   // (ms) short enough: such an answer is off by 15 ms at most

// ms from the writer's last key of `word` to the moment the watcher's editor showed it, timed on the tablets (see above; watchFor on the
// watcher before the writer types); -1 when it did not show within `ms` (or was there before). *off: how far off the measure can be at
// most (half of both questions' ways). A measure below 0 (within that) counts as 0.
qint64 arrivalTimed(Dev &writer, Dev &watcher, const QString &word, int ms, qint64 *off)
{
    Stamp typed, seen;
    if (!waitFor([&] { typed = wordTypedOn(writer, word); return typed.at >= 0; }, ms))
        return -1;
    if (!waitFor([&] { seen = wordSeenOn(watcher, word); return seen.at >= 0; }, ms) || seen.early)
        return -1;
    // (0.110.0) both programs keep their times: the same questions again, for a second at most, and the answers with the shortest ways
    // count. In run 51532967066 the first answers alone, up to 187 ms off, were held against the goal: 509 ms, over 500.
    QElapsedTimer again;
    again.start();
    while (again.elapsed() < 1000 && (typed.way > kShortWay || seen.way > kShortWay)) {
        const Stamp t = typed.way > kShortWay ? wordTypedOn(writer, word) : typed;
        const Stamp w = seen.way > kShortWay ? wordSeenOn(watcher, word) : seen;
        if (t.at >= 0 && t.way < typed.way)
            typed = t;
        if (w.at >= 0 && w.way < seen.way)
            seen = w;
    }
    if (off)
        *off = (typed.way + seen.way + 1) / 2;
    return qMax<qint64>(0, seen.at - typed.at);
}
} // namespace

void caseSF09()
{
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    Dev &b = f.add(QStringLiteral("Laptop"), Fleet::OnPartner);   // (Android 0.109.0: on the second tablet when there is one)
    if (!f.identities())
        return;
    f.pairAll();
    {
        // Desk's own color (File > Options > Live Sync); Laptop keeps the standard one of its device
        QSettings s(confFile(a), QSettings::IniFormat);
        s.setValue(QStringLiteral("livesync/coopColor"), QStringLiteral("#3cb44b"));
        s.sync();
    }
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Coop Novel"));
    if (!start(f, a, m.file) || !start(f, b, QString()))
        return;
    const QString uuid = shareAndJoin(a, {&b}, QStringLiteral("Coop Novel"));
    if (uuid.isEmpty())
        return;
    showOn(a, QStringLiteral("Chapter One"));
    showOn(b, QStringLiteral("Chapter One"));

    step(QStringLiteral("Desk types in chapter one; Laptop watches"));
    op(a, "focusEditor");
    const QString words = QStringLiteral(" Lanterns travel quietly between harbours while gulls circle, and the keeper writes everything down.");
    const QStringList marks{QStringLiteral("Lanterns"), QStringLiteral("quietly"), QStringLiteral("harbours"), QStringLiteral("circle"),
                            QStringLiteral("keeper")};
    watchFor(b, marks);
    typeOn(a, words, 110);
    QList<qint64> delays;
    qint64 off = 0;
    for (const QString &w : marks) {
        qint64 o = 0;
        delays << arrivalTimed(a, b, w, 20000, &o);
        off = qMax(off, o);
    }
    QStringList shown;
    qint64 worst = 0;
    bool all = true;
    for (qint64 d : delays) {
        shown << QString::number(d);
        all = all && d >= 0;
        worst = qMax(worst, d);
    }
    fact(QStringLiteral("S-F09 arrival (ms, from Desk's key to Laptop's editor, timed on the tablets)"), shown.join(QStringLiteral(", ")));
    fact(QStringLiteral("S-F09 arrival: how far off the measure can be at most (ms)"), QString::number(off));
    // (0.110.0) where that time goes: on Desk until the message leaves (it waits 80 ms for more keys), and how busy both programs were
    QStringList toSent;
    for (const QString &w : marks)
        toSent << QString::number(op(a, "typing", {{"word", w}}).value(QStringLiteral("wordToSent")).toInt(-1));
    fact(QStringLiteral("S-F09 arrival: from Desk's key to Desk's message, of that (ms)"), toSent.join(QStringLiteral(", ")));
    const auto busy = [](Dev &d) {
        const QJsonObject o = op(d, "pulse");
        return QStringLiteral("%1 longest, %2 over 100").arg(o.value(QStringLiteral("longest")).toInt(-1)).arg(o.value(QStringLiteral("over100")).toInt(-1));
    };
    const QJsonObject keys = op(a, "pulse");
    fact(QStringLiteral("S-F09 busy at a stretch while the words were typed (ms)"), QStringLiteral("Desk %1; Laptop %2").arg(busy(a), busy(b)));
    fact(QStringLiteral("S-F09 Desk's keys, one every 110 ms: the time between two (ms)"),
         QStringLiteral("%1 half of them at most, %2 the longest").arg(keys.value(QStringLiteral("keysHalf")).toInt(-1)).arg(keys.value(QStringLiteral("keysLongest")).toInt(-1)));
    check(all && worst <= 1500, QStringLiteral("each word Desk types shows on Laptop live (within 1.5 s; a save would take 2 to 10 s)"),
          shown.join(QStringLiteral(", ")));
    QList<qint64> sorted = delays;
    std::sort(sorted.begin(), sorted.end());
    // (Android 0.114.0) The goal is for a tablet that keeps step with the typing, one key every 110 ms. Emulated ones do on some of GitHub's machines only:
    // on the others half of the keys come 122 to 160 ms apart, and the words took 0.4 to 0.62 s there, with 0.113.0 and 0.114.0 alike (docs/dev-notes/test-suites.md)
    const int apart = keys.value(QStringLiteral("keysHalf")).toInt(-1);
    const bool slow = apart > 118;
    fact(QStringLiteral("S-F09 arrival: the goal here"), slow ? QStringLiteral("0.75 s: the tablet does not keep step with the typing") : QStringLiteral("0.5 s"));
    goal(all && sorted.at(sorted.size() / 2) <= (slow ? 750 : 500),
         QStringLiteral("... half of them or more within 0.5 s, or 0.75 s on a machine too slow for the typing (the goal; from Desk's key to Laptop's editor, timed on the tablets)"),
         QStringLiteral("%1 (each off by %2 ms at most); half of the keys came %3 ms apart or less").arg(shown.join(QStringLiteral(", "))).arg(off).arg(apart));
    // 0.106.0 (item 253): Laptop's word count follows the live text it shows (at most once a second), with no save in between
    int liveWords = -1, shownWords = -2;
    waitFor([&] {
        const QJsonObject o = editorOf(b);
        liveWords = text::count(o.value(QStringLiteral("text")).toString()).words;
        shownWords = o.value(QStringLiteral("count")).toString().remove(QRegularExpression(QStringLiteral("[^0-9]"))).toInt();
        return liveWords > 5 && shownWords == liveWords;
    }, 2500);
    check(liveWords > 5 && shownWords == liveWords, QStringLiteral("Laptop's word count follows the live text while Desk writes (no save in between)"),
          QStringLiteral("%1 shown, %2 in the text").arg(shownWords).arg(liveWords));
    const QJsonObject during = editorOf(b);
    check(during.value(QStringLiteral("coopCursor")).toInt() >= 0 && during.value(QStringLiteral("coopName")).toString() == QLatin1String("Desk")
              && during.value(QStringLiteral("coopColor")).toString() == QLatin1String("#3cb44b")
              && during.value(QStringLiteral("coopTints")).toInt() > 0,
          QStringLiteral("Laptop shows Desk's cursor with the name \"Desk\", in Desk's color, and Desk's new text tinted"),
          QString::fromUtf8(QJsonDocument(during).toJson(QJsonDocument::Compact)));
    grabOn(b, QStringLiteral("watching"));

    step(QStringLiteral("Laptop tries to type while Desk holds the token"));
    // (Android 0.109.1) Desk goes on writing while Laptop types: its sentence may be done by now, and a watcher's keys are rightly held
    // for the token once the writer has been quiet for 4 s (coop::askAgain)
    waitTyped(a, 60000);
    typeOn(a, QStringLiteral(" Still"), 250);
    op(b, "focusEditor");
    typeOn(b, QStringLiteral("NOPE"), 60);
    waitTyped(b, 10000);
    const Stamp nopeLast = lastKeyOf(b);
    waitTyped(a, 10000);
    const Stamp stillLast = lastKeyOf(a);
    fact(QStringLiteral("S-F09 Laptop's last key of NOPE, before Desk's last key (ms, timed on the tablets)"),
         QString::number(stillLast.at - nopeLast.at));
    settle(2500);
    check(!editorText(b).contains(QLatin1String("NOPE")) && !editorText(a).contains(QLatin1String("NOPE")),
          QStringLiteral("a watcher cannot type: Laptop's keys are not taken while Desk writes"));

    step(QStringLiteral("1 s after Desk's last key Laptop types: still Desk's token"));
    // (Android 0.109.1) Desk types a last word; the seconds count from its last key as Desk's program typed it
    typeOn(a, QStringLiteral(" Then"), 110);
    waitTyped(a, 10000);
    const Stamp deskLast = lastKeyOf(a);
    const auto sinceDesk = [&] { return caseClock().elapsed() - deskLast.at; };
    const QString deskText = editorText(a);
    check(deskLast.at >= 0 && norm(deskText).contains(norm(words + QStringLiteral(" Still Then"))), QStringLiteral("Desk's editor holds every key it typed"),
          norm(deskText).right(80));
    waitFor([] { return false; }, int(qMax<qint64>(0, 1000 - sinceDesk())));
    op(b, "focusEditor");
    typeOn(b, QStringLiteral("SOON"), 60);
    waitTyped(b, 10000);
    const Stamp soonFirst = firstKeyOf(b), soonLast = lastKeyOf(b);
    const qint64 soonFrom = soonFirst.at - deskLast.at, soonTo = soonLast.at - deskLast.at;
    const qint64 soonOff = (deskLast.way + qMax(soonFirst.way, soonLast.way) + 1) / 2;
    settle(1500);
    fact(QStringLiteral("S-F09 Laptop's keys 1 s after Desk's last key (ms after it, timed on the tablets)"),
         QStringLiteral("%1 to %2 (each off by %3 ms at most)").arg(soonFrom).arg(soonTo).arg(soonOff));
    check(!editorText(b).contains(QLatin1String("SOON")), QStringLiteral("before 5 s have passed the token stays with Desk"),
          QStringLiteral("Laptop's keys went from %1 ms to %2 ms after Desk's last key").arg(soonFrom).arg(soonTo));

    step(QStringLiteral("7 s after Desk's last key Laptop types: the token is free"));
    waitFor([] { return false; }, int(qMax<qint64>(0, 7000 - sinceDesk())));
    const QJsonObject after = editorOf(b);
    check(norm(after.value(QStringLiteral("text")).toString()) == norm(deskText),
          QStringLiteral("Laptop has Desk's whole text when Desk stops"), norm(after.value(QStringLiteral("text")).toString()).right(80));
    op(b, "focusEditor");
    const QString mine = QStringLiteral(" Laptop takes the pen now.");
    watchFor(a, {QStringLiteral("pen")});
    typeOn(b, mine, 110);
    qint64 offBack = 0;
    const qint64 back = arrivalTimed(b, a, QStringLiteral("pen"), 20000, &offBack);
    waitTyped(b, 30000);
    fact(QStringLiteral("S-F09 arrival on Desk after the handover (ms, timed on the tablets)"),
         QStringLiteral("%1 (off by %2 ms at most)").arg(back).arg(offBack));
    check(editorText(b).contains(QLatin1String("Laptop takes the pen")), QStringLiteral("Laptop took the token by typing: its keys are in its editor"));
    check(back >= 0 && back <= 1500, QStringLiteral("Laptop's words show on Desk live (host's window, through the host's own stream)"),
          QString::number(back));
    const QJsonObject onDesk = editorOf(a);
    check(onDesk.value(QStringLiteral("coopName")).toString() == QLatin1String("Laptop") && !onDesk.value(QStringLiteral("coopColor")).toString().isEmpty(),
          QStringLiteral("Desk shows Laptop's cursor with its name and the standard color of its device"),
          QString::fromUtf8(QJsonDocument(onDesk).toJson(QJsonDocument::Compact)));
    grabOn(a, QStringLiteral("watching-laptop"));

    step(QStringLiteral("the tint fades, the text is saved everywhere"));
    settle(6500);
    const QJsonObject faded = editorOf(a);
    check(faded.value(QStringLiteral("coopTints")).toInt() == 0, QStringLiteral("5 s after Laptop's last key the tint is gone on Desk"),
          QString::number(faded.value(QStringLiteral("coopTints")).toInt()));
    const QString want = editorText(b);
    check(norm(want).contains(norm(words)) && norm(want).endsWith(norm(mine)), QStringLiteral("nothing typed is lost at the handover"), norm(want).right(120));
    QString detail;
    const bool same = waitFor([&] { return sameEverywhere({m.folder, replicaOf(b, uuid)}, m.ch1, want, &detail); }, 30000);
    check(same, QStringLiteral("the host's folder and Laptop's copy hold the same text"), detail);
    check(norm(editorText(a)) == norm(want), QStringLiteral("Desk's editor shows the same text"), norm(editorText(a)).right(80));
    quit(b);
    quit(a);
}

// ================================================================ S-F10 Co-Op with three programs (0.105.0, item 250)
// A guest writes while the host and another guest watch (the host relays the stream to its own window and to the other guest); then
// the other guest takes the token after the 5 s; nothing is lost.
void caseSF10()
{
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    Dev &b = f.add(QStringLiteral("Laptop"));
    Dev &c = f.add(QStringLiteral("Tablet"));
    if (!f.identities())
        return;
    f.pairAll();
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Trio Novel"));
    if (!start(f, a, m.file) || !start(f, b, QString()) || !start(f, c, QString()))
        return;
    const QString uuid = shareAndJoin(a, {&b, &c}, QStringLiteral("Trio Novel"));
    if (uuid.isEmpty())
        return;
    for (Dev *d : {&a, &b, &c})
        showOn(*d, QStringLiteral("Chapter Two"));

    step(QStringLiteral("Laptop writes in chapter two; Desk (the host) and Tablet watch"));
    op(b, "focusEditor");
    const QString first = QStringLiteral(" Three friends share one page, and every word finds its way to the others.");
    typeOn(b, first, 110);
    const qint64 toDesk = arrivalOf(b, a, QStringLiteral("friends"), 20000);
    const qint64 toTablet = arrivalOf(b, c, QStringLiteral("page"), 20000);
    fact(QStringLiteral("S-F10 arrival (ms)"), QStringLiteral("Desk %1, Tablet %2").arg(toDesk).arg(toTablet));
    check(toDesk >= 0 && toDesk <= 1500 && toTablet >= 0 && toTablet <= 1500,
          QStringLiteral("Laptop's words show live on the host's window and on the other guest"), QStringLiteral("%1 / %2").arg(toDesk).arg(toTablet));
    check(editorOf(c).value(QStringLiteral("coopName")).toString() == QLatin1String("Laptop"),
          QStringLiteral("Tablet shows Laptop's name at its cursor"));
    waitTyped(b, 60000);
    QElapsedTimer quiet;
    quiet.start();

    step(QStringLiteral("Tablet takes the token 7 s after Laptop's last key"));
    waitFor([] { return false; }, qMax<qint64>(0, 7000 - quiet.elapsed()));
    op(c, "focusEditor");
    const QString second = QStringLiteral(" The tablet adds a closing line.");
    typeOn(c, second, 110);
    const qint64 toLaptop = arrivalOf(c, b, QStringLiteral("closing"), 20000);
    waitTyped(c, 30000);
    fact(QStringLiteral("S-F10 arrival after the handover (ms)"), QString::number(toLaptop));
    check(toLaptop >= 0 && toLaptop <= 1500, QStringLiteral("Tablet's words show live on Laptop"), QString::number(toLaptop));
    settle(6500);
    const QString want = editorText(c);
    check(norm(want).contains(norm(first)) && norm(want).endsWith(norm(second)), QStringLiteral("nothing typed is lost at the handover"), norm(want).right(120));
    QString detail;
    const bool same = waitFor([&] { return sameEverywhere({m.folder, replicaOf(b, uuid), replicaOf(c, uuid)}, m.ch2, want, &detail); }, 30000);
    check(same, QStringLiteral("all three folders hold the same text"), detail);
    for (Dev *d : {&a, &b})
        check(norm(editorText(*d)) == norm(want), QStringLiteral("%1's editor shows the same text").arg(d->name), norm(editorText(*d)).right(80));
    grabOn(a, QStringLiteral("trio-desk"));
    quit(c);
    quit(b);
    quit(a);
}

// ================================================================ S-Q01 the Quillbinder PIN, the whole way (rc8, item 278)
// A device that keeps nothing yet; Live Sync switched on in File > Options: the question where to keep passwords and keys, the
// Quillbinder PIN chosen (a weak one refused), the next start (a wrong PIN refused, the right one asked once), an encrypted
// project's passphrase kept under the PIN, Change PIN, the secrets moved to the system's key store and back. The real program
// through its windows, as a writer does it; the system's key store is the test build's file store (QB_TEST_KEYSTORE).
namespace {

const QString kPinOne = QStringLiteral("mk7pq2xz");
const QString kPinTwo = QStringLiteral("zq4wv8nt");
const QString kPinWrong = QStringLiteral("wrong-123x");

QStringList storeEntries(const Dev &d) { return QJsonDocument::fromJson(fileBytes(d.keys)).object().keys(); }

QString walletFileOf(const Dev &d)
{
    QDirIterator it(d.home, {QStringLiteral("wallet.qbw")}, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    return it.hasNext() ? it.next() : QString();
}

// what the wallet holds, opened in this process with a PIN; *opened false when the PIN does not open it (or there is none)
QStringList walletEntriesOf(const Dev &d, const QString &pin, bool *opened)
{
    *opened = false;
    const QString file = walletFileOf(d);
    if (file.isEmpty())
        return {};
    qc::Wallet w(file);
    *opened = w.unlock(pin) == qc::Wallet::Result::Ok;
    const QStringList l = *opened ? w.entries() : QStringList();
    w.lock();
    return l;
}

// any of the given secrets in plain in a file of the device (its home, its key store's file)
QStringList plainSecretsIn(const Dev &d, const QList<QByteArray> &secrets)
{
    QStringList found;
    QDirIterator it(d.root, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next();
        if (QFileInfo(f).size() > 16 * 1024 * 1024 || f.endsWith(QLatin1String(".log")))
            continue;
        const QByteArray all = fileBytes(f);
        for (const QByteArray &x : secrets)
            if (all.contains(x))
                found << QDir(d.root).relativeFilePath(f);
    }
    found.removeDuplicates();
    return found;
}

struct PinWindow {
    bool open = false, two = false, okOn = false;
    QString title, line;
};

PinWindow pinWindowOf(Dev &d)
{
    PinWindow p;
    for (const QJsonValue &v : op(d, "windows").value(QStringLiteral("windows")).toArray()) {
        const QJsonObject w = v.toObject();
        if (w.value(QStringLiteral("name")).toString() == QLatin1String("walletDialog")) {
            p.open = true;
            p.title = w.value(QStringLiteral("title")).toString();
        }
    }
    if (!p.open)
        return p;
    for (const QJsonValue &v : op(d, "texts", {{"in", "walletDialog"}}).value(QStringLiteral("texts")).toArray()) {
        const QJsonObject t = v.toObject();
        const QString n = t.value(QStringLiteral("name")).toString();
        if (n == QLatin1String("walletPass2"))
            p.two = true;
        else if (n == QLatin1String("walletOk"))
            p.okOn = t.value(QStringLiteral("enabled")).toBool();
        else if (n == QLatin1String("walletStrength"))
            p.line = t.value(QStringLiteral("text")).toString();
    }
    return p;
}

void typeIntoPinWindow(Dev &d, const QString &pin, bool twice)
{
    op(d, "lineEdit", {{"name", "walletPass"}, {"text", pin}, {"in", "walletDialog"}});
    if (twice)
        op(d, "lineEdit", {{"name", "walletPass2"}, {"text", pin}, {"in", "walletDialog"}});
    settle(250);
}

bool answerPin(Dev &d, const QString &pin, bool twice = false)
{
    typeIntoPinWindow(d, pin, twice);
    return click(d, QStringLiteral("walletOk"), QStringLiteral("walletDialog"));
}

// the program starts with a project; every PIN window is answered with `pin` (the windows counted), a key's passphrase with
// `passphrase` (counted); true once the main window shows the project
bool upAnswering(Dev &d, const QString &title, const QString &pin, const QByteArray &passphrase, int *pins, int *passes)
{
    bool pinShown = false, passShown = false;
    const bool up = waitFor([&] {
        if (pinWindowOf(d).open) {
            if (!pinShown) {
                ++*pins;
                pinShown = true;
                grabOn(d, QStringLiteral("start-pin-%1").arg(*pins), QStringLiteral("walletDialog"));
                answerPin(d, pin);
            }
        } else
            pinShown = false;
        if (hasWindow(d, QStringLiteral("unlockDialog"))) {
            if (!passShown) {
                ++*passes;
                passShown = true;
                op(d, "lineEdit", {{"name", "unlockPassphrase"}, {"text", QString::fromUtf8(passphrase)}, {"enter", true}, {"in", "unlockDialog"}});
            }
        } else
            passShown = false;
        const QJsonObject o = op(d, "ping");
        return o.value(QStringLiteral("main")).toBool() && o.value(QStringLiteral("title")).toString().contains(title) && o.value(QStringLiteral("modal")).toString().isEmpty();
    }, 90000);
    if (!up)
        grabOn(d, QStringLiteral("not-up"));
    return up;
}

bool startAnswering(Fleet &f, Dev &d, const QString &file, const QString &title, const QString &pin, const QByteArray &passphrase, int *pins, int *passes)
{
    return spawn(f, d, file) && upAnswering(d, title, pin, passphrase, pins, passes);
}

// for `ms` after the start: another PIN window or passphrase window (counted)
void watchWindows(Dev &d, int ms, int *pins, int *passes)
{
    bool pinShown = false, passShown = false;
    waitFor([&] {
        const bool p = pinWindowOf(d).open, k = hasWindow(d, QStringLiteral("unlockDialog"));
        if (p && !pinShown)
            ++*pins;
        if (k && !passShown)
            ++*passes;
        pinShown = p;
        passShown = k;
        return false;
    }, ms);
}

void openEncryptionPage(Dev &d)
{
    trigger(d, QStringLiteral("options"));
    waitWindow(d, QStringLiteral("qb::OptionsDialog"));
    op(d, "pick", {{"name", "optionPages"}, {"text", "Encryption"}});
    settle(500);
}

// Live Sync works: its button says "Up to date" (the service runs in the program while it is open; it needs the device's key)
bool liveSyncUp(Dev &d)
{
    QStringList seen;
    const bool up = waitFor([&] {
        const QString t = buttonText(d);
        if (seen.isEmpty() || seen.last() != t)
            seen << t;
        return upToDate(t);
    }, 60000);
    if (!up)
        note(QStringLiteral("(the Live Sync button said: %1)").arg(seen.join(QLatin1String(" > "))));
    return up;
}

// Live Sync > Share This Project; a question on the way is noted and answered with its first button that goes on
bool shareHere(Dev &d, const QString &label)
{
    if (!trigger(d, QStringLiteral("lsShareProject")))
        return false;
    QStringList boxes;
    waitFor([&] {
        const QJsonObject b = op(d, "msgbox");
        if (ok(b)) {
            const QJsonArray buttons = b.value(QStringLiteral("buttons")).toArray();
            QString go;
            for (const QJsonValue &v : buttons)
                if (go.isEmpty() && v.toString() != QLatin1String("Cancel") && v.toString() != QLatin1String("No"))
                    go = v.toString();
            boxes << b.value(QStringLiteral("text")).toString().left(200) + QStringLiteral(" [") + go + QLatin1Char(']');
            grabOn(d, label + QStringLiteral("-box"));
            op(d, "msgbox", {{"button", go}});
        }
        return buttonText(d) != QLatin1String("Not shared") && !buttonText(d).isEmpty();
    }, 20000);
    if (!boxes.isEmpty())
        note(QStringLiteral("(sharing asked: %1)").arg(boxes.join(QLatin1String(" | "))));
    grabOn(d, label);
    return liveSyncUp(d);
}

bool checkedOf(Dev &d, const char *name) { return op(d, "find", {{"name", QLatin1String(name)}}).value(QStringLiteral("checked")).toBool(); }
QString textOf(Dev &d, const char *name) { return op(d, "find", {{"name", QLatin1String(name)}}).value(QStringLiteral("text")).toString(); }

bool okButtonOn(Dev &d, const QString &in)
{
    for (const QJsonValue &v : op(d, "texts", {{"in", in}}).value(QStringLiteral("texts")).toArray()) {
        const QJsonObject t = v.toObject();
        if (t.value(QStringLiteral("class")).toString() == QLatin1String("QPushButton") && t.value(QStringLiteral("text")).toString() == QLatin1String("OK"))
            return t.value(QStringLiteral("enabled")).toBool();
    }
    return false;
}

} // namespace

void caseSQ01()
{
    encryptionSetUp();
    if (!qc::available() || !qc::Wallet::available()) {
        std::printf("SKIP  [crypto] this build has no encryption or no wallet\n");
        return;
    }
    // (the question where to keep passwords and keys is asked in this test's programs, as in the writer's)
    qputenv("QB_TEST_ASK_PLACE", "1");
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    Fleet::setLiveSync(a, false);
    const QString own = QFileInfo(a.own).completeBaseName();
    const QString lsKey = col::net::DeviceIdentity::keyEntry();

    step(QStringLiteral("a device that keeps nothing yet"));
    if (!start(f, a, QString()))
        return;
    check(storeEntries(a).isEmpty() && walletFileOf(a).isEmpty(), QStringLiteral("nothing is kept on the device yet"), storeEntries(a).join(QLatin1Char(',')));

    step(QStringLiteral("the first need: File > Options > Live Sync, Turn on Live Sync"));
    trigger(a, QStringLiteral("options"));
    waitWindow(a, QStringLiteral("qb::OptionsDialog"));
    op(a, "pick", {{"name", "optionPages"}, {"text", "Live Sync"}});
    settle(500);
    click(a, QStringLiteral("liveSyncOn"));
    check(waitWindow(a, QStringLiteral("secretPlaceDialog"), 10000), QStringLiteral("the first key to keep: the program asks where to keep passwords and keys"));
    grabOn(a, QStringLiteral("question"), QStringLiteral("secretPlaceDialog"));
    check(checkedOf(a, "placeSystem"), QStringLiteral("... the system's key store is chosen until the writer chooses otherwise"));
    click(a, QStringLiteral("placePin"), QStringLiteral("secretPlaceDialog"));
    settle(300);
    op(a, "click", {{"text", "OK"}, {"in", "secretPlaceDialog"}});
    PinWindow p;
    waitFor([&] { return (p = pinWindowOf(a)).open; }, 10000);
    check(p.open && p.title == QLatin1String("Choose a Quillbinder PIN") && p.two, QStringLiteral("a Quillbinder PIN: its window asks for a new one, typed twice"), p.title);

    step(QStringLiteral("weak PINs are refused"));
    QStringList let;
    for (const QString &weak : {QStringLiteral("1234"), QStringLiteral("abcdefgh"), QStringLiteral("12345678"), QStringLiteral("password")}) {
        typeIntoPinWindow(a, weak, true);
        p = pinWindowOf(a);
        if (p.okOn || p.line.isEmpty())
            let << weak + QStringLiteral(" (") + p.line + QLatin1Char(')');
    }
    check(let.isEmpty(), QStringLiteral("item 278: every weak PIN is refused with its reason, OK stays off"), let.join(QLatin1String(", ")));
    grabOn(a, QStringLiteral("weak"), QStringLiteral("walletDialog"));
    typeIntoPinWindow(a, kPinOne, false);
    op(a, "lineEdit", {{"name", "walletPass2"}, {"text", kPinTwo}, {"in", "walletDialog"}});
    settle(250);
    check(!pinWindowOf(a).okOn, QStringLiteral("two different entries: OK stays off"));

    step(QStringLiteral("a good PIN, typed twice"));
    answerPin(a, kPinOne, true);
    check(waitFor([&] { return !pinWindowOf(a).open; }, 20000), QStringLiteral("the PIN is taken"));
    settle(1500);
    check(checkedOf(a, "liveSyncOn"), QStringLiteral("Live Sync is on"));
    grabOn(a, QStringLiteral("live-sync-on"), QStringLiteral("qb::OptionsDialog"));
    op(a, "close", {{"in", "qb::OptionsDialog"}});
    bool opened = false;
    QStringList held;
    waitFor([&] {
        held = walletEntriesOf(a, kPinOne, &opened);
        return opened && held.contains(lsKey);
    }, 40000);
    check(opened && held.contains(lsKey) && !storeEntries(a).contains(lsKey), QStringLiteral("item 278: Live Sync's key is kept under the PIN, not in the system's key store"),
          held.join(QLatin1Char(',')) + QStringLiteral(" / ") + storeEntries(a).join(QLatin1Char(',')));
    step(QStringLiteral("the device's project is shared (Live Sync > Share This Project): the service uses the key"));
    check(shareHere(a, QStringLiteral("share-own")), QStringLiteral("Live Sync works with its key under the PIN (the button says \"Up to date\")"), buttonText(a));
    check(plainSecretsIn(a, {kPinOne.toUtf8()}).isEmpty(), QStringLiteral("the PIN stands in plain in no file"), plainSecretsIn(a, {kPinOne.toUtf8()}).join(QLatin1Char(',')));
    check(quit(a), QStringLiteral("the program closes"));

    step(QStringLiteral("the next start: the PIN, a wrong one first"));
    if (!spawn(f, a, QString()))
        return;
    waitFor([&] { return (p = pinWindowOf(a)).open; }, 40000);
    check(p.open && p.title == QLatin1String("Quillbinder PIN") && !p.two, QStringLiteral("the next start asks for the PIN (Live Sync needs its key)"), p.title);
    answerPin(a, kPinWrong);
    check(waitFor([&] { return (p = pinWindowOf(a)).open && p.line.contains(QLatin1String("That is not the PIN")); }, 20000),
          QStringLiteral("item 278: a wrong PIN is refused; the window says so and asks again"), p.line);
    grabOn(a, QStringLiteral("wrong"), QStringLiteral("walletDialog"));
    answerPin(a, kPinOne);
    int pins = 0, passes = 0;
    const bool up = waitFor([&] {
        const QJsonObject o = op(a, "ping");
        return o.value(QStringLiteral("main")).toBool() && o.value(QStringLiteral("title")).toString().contains(own) && !pinWindowOf(a).open;
    }, 40000);
    check(up, QStringLiteral("the right PIN: the program opens"));
    watchWindows(a, 8000, &pins, &passes);
    check(pins == 0, QStringLiteral("the PIN is asked once in a session"), QString::number(pins));
    check(liveSyncUp(a), QStringLiteral("Live Sync works (the shared project is hosted again)"), buttonText(a));
    check(quit(a), QStringLiteral("the program closes"));

    step(QStringLiteral("an encrypted project: its key's passphrase is kept under the PIN"));
    const QString keyFolder = [] {
        const QString base = ctx().fixtures.isEmpty() ? ctx().dir + QStringLiteral("/enc-fixture") : ctx().fixtures + QStringLiteral("/enc-keys");
        const QStringList l = QDir(base + QStringLiteral("/keys")).entryList({QStringLiteral("Quillbinder Keys*")}, QDir::Dirs);
        return l.isEmpty() ? QString() : base + QStringLiteral("/keys/") + l.first();
    }();
    QString mine, recovery;
    {
        qc::KeyRing ring;
        const kf::Imported r = kf::importFolder(ring, keyFolder, kRunPass);
        check(r.ok && ring.save(a.data + QStringLiteral("/Quillbinder/keyring")), QStringLiteral("the device has the run's keys"), r.error);
        mine = r.mine;
        recovery = r.recovery;
    }
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Sealed Notes"));
    QString err;
    check(qc::encryptFolder(m.folder, qc::Recipients{mine, recovery}, {}, &err), QStringLiteral("the project is encrypted"), err);
    const QString passEntry = qc::KeyStore::passphraseEntry(mine);
    pins = passes = 0;
    check(startAnswering(f, a, m.file, QStringLiteral("Sealed Notes"), kPinOne, kRunPass, &pins, &passes) && passes == 1 && pins <= 1,
          QStringLiteral("the project opens after its key's passphrase is typed once (and the PIN at most once)"),
          QStringLiteral("passphrase windows %1, PIN windows %2").arg(passes).arg(pins));
    waitFor([&] {
        held = walletEntriesOf(a, kPinOne, &opened);
        return held.contains(passEntry);
    }, 30000);
    check(held.contains(passEntry) && held.contains(lsKey) && !storeEntries(a).contains(passEntry),
          QStringLiteral("item 278: the passphrase is kept under the PIN, beside Live Sync's key"), held.join(QLatin1Char(',')));
    check(shareHere(a, QStringLiteral("share-sealed")), QStringLiteral("the encrypted project is shared too"), buttonText(a));
    check(quit(a), QStringLiteral("the program closes"));
    pins = passes = 0;
    check(startAnswering(f, a, m.file, QStringLiteral("Sealed Notes"), kPinOne, kRunPass, &pins, &passes), QStringLiteral("the next start opens the project"));
    watchWindows(a, 6000, &pins, &passes);
    check(pins == 1 && passes == 0, QStringLiteral("item 278: the next start asks for the PIN once and not for the passphrase"),
          QStringLiteral("PIN windows %1, passphrase windows %2").arg(pins).arg(passes));
    check(liveSyncUp(a), QStringLiteral("Live Sync works"), buttonText(a));

    step(QStringLiteral("File > Options > Encryption: Change PIN"));
    openEncryptionPage(a);
    check(checkedOf(a, "secretPlacePin") && !checkedOf(a, "secretPlaceSystem"), QStringLiteral("the options show the PIN as the place"));
    grabOn(a, QStringLiteral("options-pin"), QStringLiteral("qb::OptionsDialog"));
    click(a, QStringLiteral("secretPlaceChangePin"));
    check(waitWindow(a, QStringLiteral("changePinDialog"), 10000), QStringLiteral("Change PIN opens its window"));
    op(a, "lineEdit", {{"name", "pinOld"}, {"text", kPinOne}, {"in", "changePinDialog"}});
    op(a, "lineEdit", {{"name", "pinNew"}, {"text", QStringLiteral("abc")}, {"in", "changePinDialog"}});
    op(a, "lineEdit", {{"name", "pinNew2"}, {"text", QStringLiteral("abc")}, {"in", "changePinDialog"}});
    settle(300);
    check(!okButtonOn(a, QStringLiteral("changePinDialog")) && !textOf(a, "pinLine").isEmpty(), QStringLiteral("a weak new PIN is refused with its reason"), textOf(a, "pinLine"));
    op(a, "lineEdit", {{"name", "pinOld"}, {"text", kPinWrong}, {"in", "changePinDialog"}});
    op(a, "lineEdit", {{"name", "pinNew"}, {"text", kPinTwo}, {"in", "changePinDialog"}});
    op(a, "lineEdit", {{"name", "pinNew2"}, {"text", kPinTwo}, {"in", "changePinDialog"}});
    settle(300);
    op(a, "click", {{"text", "OK"}, {"in", "changePinDialog"}});
    settle(3000);
    const QString wrongLine = textOf(a, "pinLine");
    // (in this session the wallet is open: the PIN until now is checked all the same)
    check(hasWindow(a, QStringLiteral("changePinDialog")) && wrongLine.contains(QLatin1String("not the PIN")),
          QStringLiteral("item 278: Change PIN with a wrong PIN until now is refused"), wrongLine);
    grabOn(a, QStringLiteral("change-wrong"), QStringLiteral("changePinDialog"));
    op(a, "lineEdit", {{"name", "pinOld"}, {"text", kPinOne}, {"in", "changePinDialog"}});
    settle(300);
    op(a, "click", {{"text", "OK"}, {"in", "changePinDialog"}});
    check(waitFor([&] { return !hasWindow(a, QStringLiteral("changePinDialog")); }, 20000) && textOf(a, "secretPlaceNote").contains(QLatin1String("changed")),
          QStringLiteral("the right PIN until now: the PIN is changed, and the options say so"), textOf(a, "secretPlaceNote"));
    bool oldOpens = false;
    walletEntriesOf(a, kPinOne, &oldOpens);
    held = walletEntriesOf(a, kPinTwo, &opened);
    check(opened && !oldOpens && held.contains(passEntry) && held.contains(lsKey), QStringLiteral("the new PIN opens the secrets, the old one does not"));
    op(a, "close", {{"in", "qb::OptionsDialog"}});
    check(quit(a), QStringLiteral("the program closes"));
    if (!spawn(f, a, m.file))
        return;
    waitFor([&] { return (p = pinWindowOf(a)).open; }, 40000);
    answerPin(a, kPinOne);
    check(waitFor([&] { return (p = pinWindowOf(a)).open && p.line.contains(QLatin1String("That is not the PIN")); }, 20000),
          QStringLiteral("the next start: the old PIN is refused"), p.line);
    answerPin(a, kPinTwo);
    pins = passes = 0;
    check(upAnswering(a, QStringLiteral("Sealed Notes"), kPinTwo, kRunPass, &pins, &passes) && passes == 0,
          QStringLiteral("... the new one opens the program and the project"), QStringLiteral("passphrase windows %1").arg(passes));
    check(liveSyncUp(a), QStringLiteral("Live Sync works with the new PIN"), buttonText(a));

    step(QStringLiteral("File > Options > Encryption: the system's key store"));
    openEncryptionPage(a);
    click(a, QStringLiteral("secretPlaceSystem"));
    // (the PIN is open in this session: no window; one that comes is answered)
    waitFor([&] {
        if (pinWindowOf(a).open)
            answerPin(a, kPinTwo);
        return checkedOf(a, "secretPlaceSystem") && !textOf(a, "secretPlaceNote").isEmpty();
    }, 30000);
    const QString movedNote = textOf(a, "secretPlaceNote");
    check(checkedOf(a, "secretPlaceSystem") && movedNote.contains(QLatin1String("system's key store")), QStringLiteral("the system's key store is chosen; the options say the secrets are there now"),
          movedNote);
    grabOn(a, QStringLiteral("options-system"), QStringLiteral("qb::OptionsDialog"));
    QStringList inStore = storeEntries(a);
    check(inStore.contains(lsKey) && inStore.contains(passEntry), QStringLiteral("item 278: Live Sync's key and the passphrase are in the system's key store"), inStore.join(QLatin1Char(',')));
    check(walletFileOf(a).isEmpty() || (walletEntriesOf(a, kPinTwo, &opened).isEmpty()), QStringLiteral("... and nothing is left under the PIN"), walletFileOf(a));
    check(op(a, "find", {{"name", "secretPlaceChangePin"}}).value(QStringLiteral("enabled")).toBool() == false, QStringLiteral("Change PIN is off while no PIN is used"));
    op(a, "close", {{"in", "qb::OptionsDialog"}});
    check(quit(a), QStringLiteral("the program closes"));
    pins = passes = 0;
    check(startAnswering(f, a, m.file, QStringLiteral("Sealed Notes"), kPinTwo, kRunPass, &pins, &passes), QStringLiteral("the next start opens the project"));
    watchWindows(a, 6000, &pins, &passes);
    check(pins == 0 && passes == 0, QStringLiteral("item 278: from the system's key store nothing is asked: no PIN, no passphrase"),
          QStringLiteral("PIN windows %1, passphrase windows %2").arg(pins).arg(passes));
    check(liveSyncUp(a), QStringLiteral("Live Sync works with its key from the system's key store"), buttonText(a));

    step(QStringLiteral("and back to a PIN"));
    openEncryptionPage(a);
    click(a, QStringLiteral("secretPlacePin"));
    waitFor([&] { return (p = pinWindowOf(a)).open; }, 15000);
    check(p.open && p.title == QLatin1String("Choose a Quillbinder PIN") && p.two, QStringLiteral("a new PIN is chosen (the old one went with its file)"), p.title);
    typeIntoPinWindow(a, QStringLiteral("qwertzui"), true);
    check(!pinWindowOf(a).okOn, QStringLiteral("a weak PIN is refused here too"), pinWindowOf(a).line);
    answerPin(a, kPinOne, true);
    waitFor([&] { return !pinWindowOf(a).open && checkedOf(a, "secretPlacePin"); }, 30000);
    held = walletEntriesOf(a, kPinOne, &opened);
    inStore = storeEntries(a);
    check(checkedOf(a, "secretPlacePin") && opened && held.contains(lsKey) && held.contains(passEntry) && !inStore.contains(lsKey) && !inStore.contains(passEntry),
          QStringLiteral("item 278: everything is under the PIN again, and gone from the system's key store"),
          held.join(QLatin1Char(',')) + QStringLiteral(" / ") + inStore.join(QLatin1Char(',')));
    op(a, "close", {{"in", "qb::OptionsDialog"}});
    check(quit(a), QStringLiteral("the program closes"));
    pins = passes = 0;
    check(startAnswering(f, a, m.file, QStringLiteral("Sealed Notes"), kPinOne, kRunPass, &pins, &passes), QStringLiteral("the last start opens the project"));
    watchWindows(a, 6000, &pins, &passes);
    check(pins == 1 && passes == 0, QStringLiteral("... with the PIN once, without the passphrase"), QStringLiteral("PIN windows %1, passphrase windows %2").arg(pins).arg(passes));
    check(liveSyncUp(a), QStringLiteral("Live Sync works"), buttonText(a));
    const QStringList plain = plainSecretsIn(a, {kPinOne.toUtf8(), kPinTwo.toUtf8(), kRunPass});
    check(plain.isEmpty(), QStringLiteral("item 278: no PIN and no passphrase stands in plain in any file of the device"), plain.join(QLatin1Char(',')));
    grabOn(a, QStringLiteral("end"));
    check(quit(a), QStringLiteral("the program closes"));
}

// ================================================================ X-17 the toolbars and full screen with a mouse and keys (rc8, item 277)
// The real program on the tablet, in a second process of the app, the pointer and the keys from outside the program through the
// app's test input (wl_fake_input.cpp; rc8 began it on Linux in KWin's virtual session, Android 0.109.0 keeps the tablet alone), as
// a writer's mouse and keyboard reach it: Status dragged by its grip to the editor's right side and Labels into the binder's strip
// (the line around the pane while they are dragged), Reset Toolbar Places, Ctrl+Shift+F11 to full screen, the Menus button
// clicked, Escape back.
namespace {

struct Geo {
    QRect r;
    bool visible = false;
};

Geo geoOf(Dev &d, const QString &name)
{
    const QJsonObject o = op(d, "find", {{"name", name}});
    Geo g;
    if (ok(o)) {
        g.r = QRect(o.value(QStringLiteral("x")).toInt(), o.value(QStringLiteral("y")).toInt(), o.value(QStringLiteral("w")).toInt(), o.value(QStringLiteral("h")).toInt());
        g.visible = o.value(QStringLiteral("visible")).toBool();
    }
    return g;
}

QString rectText(const QRect &r) { return QStringLiteral("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height()); }

// where a point of the program's main window is on the screen: the pointer is put somewhere and the program says where it arrived
bool calibrate(FakeInput &in, Dev &d, QPointF *offset)
{
    QJsonObject lm;
    const int before = op(d, "lastMouse").value(QStringLiteral("count")).toInt();
    in.moveTo(640, 420);
    settle(200);
    in.moveTo(641, 421);
    const bool arrived = waitFor([&] {
        lm = op(d, "lastMouse");
        return lm.value(QStringLiteral("count")).toInt() > before && lm.value(QStringLiteral("type")).toString() == QLatin1String("move");
    }, 3000);
    if (arrived)
        *offset = QPointF(641, 421) - QPointF(lm.value(QStringLiteral("x")).toDouble(), lm.value(QStringLiteral("y")).toDouble());
    return arrived;
}

} // namespace

void caseX17()
{
    FakeInput in;
    QString why;
    if (!in.open(&why)) {
        check(false, QStringLiteral("the app's test input can be used"), why);
        return;
    }
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    Fleet::setLiveSync(a, false);
    if (!start(f, a, QString()))
        return;
    const QString platform = op(a, "ping").value(QStringLiteral("platform")).toString();
    fact(QStringLiteral("X-17 platform"), platform);
    check(platform == QLatin1String("android"), QStringLiteral("the program runs on the tablet in a second process of the app"), platform);

    step(QStringLiteral("the window maximized; where the pointer arrives"));
    op(a, "window", {{"state", "maximized"}});
    waitFor([&] { return op(a, "window").value(QStringLiteral("max")).toBool(); }, 8000);
    settle(1000);
    QPointF offset;
    check(calibrate(in, a, &offset), QStringLiteral("the pointer moved from outside reaches the program's window"));
    auto screen = [&](const QPoint &p) { return QPointF(p) + offset; };
    in.moveTo(screen(QPoint(400, 300)).x(), screen(QPoint(400, 300)).y());
    settle(300);
    const QJsonObject lm = op(a, "lastMouse");
    const QPointF got(lm.value(QStringLiteral("x")).toDouble(), lm.value(QStringLiteral("y")).toDouble());
    check(qAbs(got.x() - 400) <= 1.5 && qAbs(got.y() - 300) <= 1.5, QStringLiteral("... at the point aimed at"), QStringLiteral("%1,%2").arg(got.x()).arg(got.y()));

    step(QStringLiteral("Status and Labels shown, their places as at first"));
    trigger(a, QStringLiteral("resetToolbarPlaces"));
    for (const char *k : {"showBarStatus", "showBarLabels"})
        if (!op(a, "action", {{"name", QLatin1String(k)}}).value(QStringLiteral("checked")).toBool())
            trigger(a, QLatin1String(k));
    settle(800);
    Geo status = geoOf(a, QStringLiteral("statusesBar")), labels = geoOf(a, QStringLiteral("labelsBar"));
    const Geo ef = geoOf(a, QStringLiteral("editorFrame")), bf = geoOf(a, QStringLiteral("binderFrame"));
    check(status.visible && labels.visible && ef.visible && bf.visible, QStringLiteral("the Status and Labels toolbars, the editor and the binder are shown"));
    if (!status.visible || !labels.visible)
        return;

    // a toolbar by its grip with the pointer from outside: the button down, small steps, the line looked at before the button goes up
    auto drag = [&](const Geo &bar, const QPoint &to, const QString &label) {
        const QPoint grip = bar.r.width() >= bar.r.height() ? QPoint(bar.r.x() + 5, bar.r.center().y()) : QPoint(bar.r.center().x(), bar.r.y() + 5);
        in.moveTo(screen(grip).x(), screen(grip).y());
        settle(200);
        in.button(0x110, true);
        settle(200);
        for (int i = 1; i <= 16; ++i) {
            const QPointF p = screen(grip + (to - grip) * i / 16);
            in.moveTo(p.x(), p.y());
            settle(50);
        }
        settle(400);
        // (the line's layer covers the window; the frame it draws is its lineRect)
        Geo line;
        const QStringList r = propOf(a, QStringLiteral("focusLine"), "lineRect").split(QLatin1Char(','));
        if (r.size() == 4) {
            line.r = QRect(r[0].toInt(), r[1].toInt(), r[2].toInt(), r[3].toInt());
            line.visible = !line.r.isEmpty();
        }
        grabOn(a, label);
        in.button(0x110, false);
        settle(900);
        return line;
    };
    auto around = [](const Geo &line, const Geo &pane) {
        return line.visible && qAbs(line.r.left() - pane.r.left()) <= 10 && qAbs(line.r.right() - pane.r.right()) <= 10 && qAbs(line.r.top() - pane.r.top()) <= 10
               && qAbs(line.r.bottom() - pane.r.bottom()) <= 10;
    };

    step(QStringLiteral("Status by its grip to the editor's right side"));
    Geo line = drag(status, QPoint(ef.r.right() - 14, ef.r.top() + 160), QStringLiteral("drag-status"));
    check(around(line, ef), QStringLiteral("item 277: while it is dragged the line runs around the editor"), rectText(line.r) + QStringLiteral(" / editor ") + rectText(ef.r));
    status = geoOf(a, QStringLiteral("statusesBar"));
    check(status.visible && status.r.height() > status.r.width() && status.r.left() >= ef.r.right() - 90 && status.r.right() <= ef.r.right() + 6,
          QStringLiteral("item 277: Status stands upright at the editor's right side"), rectText(status.r));
    check(propOf(a, QStringLiteral("focusLine"), "lineRect") == QLatin1String("0,0,0,0"), QStringLiteral("after the drop the line is gone"),
          propOf(a, QStringLiteral("focusLine"), "lineRect"));

    step(QStringLiteral("Labels by its grip into the strip inside the binder's left edge"));
    const Geo bfNow = geoOf(a, QStringLiteral("binderFrame"));
    line = drag(labels, QPoint(bfNow.r.left() + 18, bfNow.r.top() + 300), QStringLiteral("drag-labels"));
    check(around(line, bfNow), QStringLiteral("item 277: while it is dragged the line runs around the binder"), rectText(line.r) + QStringLiteral(" / binder ") + rectText(bfNow.r));
    labels = geoOf(a, QStringLiteral("labelsBar"));
    check(labels.visible && labels.r.height() > labels.r.width() && labels.r.left() <= bfNow.r.left() + 40,
          QStringLiteral("item 277: Labels stands upright at the binder's left side"), rectText(labels.r));
    grabOn(a, QStringLiteral("dropped"));

    step(QStringLiteral("View > Toolbars > Reset Toolbar Places"));
    trigger(a, QStringLiteral("resetToolbarPlaces"));
    settle(800);
    status = geoOf(a, QStringLiteral("statusesBar"));
    const Geo statusAtTop = status;
    check(status.visible && status.r.width() > status.r.height() && status.r.bottom() <= geoOf(a, QStringLiteral("editorFrame")).r.top() + 2,
          QStringLiteral("Status is back at the top, lying"), rectText(status.r));

    step(QStringLiteral("Status's right-click menu > Place This Toolbar: the line while a pane's side is pointed at (261)"));
    {
        const QPoint grip(statusAtTop.r.x() + 5, statusAtTop.r.center().y());
        const QPointF g = screen(grip);
        in.moveTo(g.x(), g.y());
        settle(200);
        in.button(0x111, true);
        settle(60);
        in.button(0x111, false);
        QJsonArray menus;
        waitFor([&] { return !(menus = op(a, "popups").value(QStringLiteral("popups")).toArray()).isEmpty(); }, 4000);
        check(!menus.isEmpty(), QStringLiteral("a right-click on the grip from outside opens the toolbar's menu"));
        // where the menu stands on the screen: the pointer moved a little inside it says so
        QPointF menuAt;
        bool placed = false;
        if (!menus.isEmpty()) {
            const int before = op(a, "lastMouse").value(QStringLiteral("count")).toInt();
            in.moveTo(g.x() + 12, g.y() + 8);
            QJsonObject lm2;
            placed = waitFor([&] {
                lm2 = op(a, "lastMouse");
                const QString win = lm2.value(QStringLiteral("win")).toString(), menuName = menus.first().toObject().value(QStringLiteral("name")).toString();
                return lm2.value(QStringLiteral("count")).toInt() > before && (menuName.isEmpty() ? win.contains(QLatin1String("QMenu")) : win == menuName);
            }, 3000);
            if (placed)
                menuAt = QPointF(g.x() + 12, g.y() + 8) - QPointF(lm2.value(QStringLiteral("x")).toDouble(), lm2.value(QStringLiteral("y")).toDouble());
        }
        // the entry Place This Toolbar, pointed at: its submenu opens beside it
        auto entryOf = [](const QJsonObject &menu, const QString &start) {
            for (const QJsonValue &v : menu.value(QStringLiteral("entries")).toArray())
                if (v.toObject().value(QStringLiteral("text")).toString().startsWith(start))
                    return v.toObject();
            return QJsonObject();
        };
        QJsonObject first = menus.isEmpty() ? QJsonObject() : menus.first().toObject();
        const QJsonObject place = entryOf(first, QStringLiteral("Place This Toolbar"));
        if (!placed || place.isEmpty())
            note(QStringLiteral("(the menu: placed %1, its entries %2; the last mouse event %3)")
                     .arg(placed)
                     .arg(QString::fromUtf8(QJsonDocument(first.value(QStringLiteral("entries")).toArray()).toJson(QJsonDocument::Compact)).left(400),
                          QString::fromUtf8(QJsonDocument(op(a, "lastMouse")).toJson(QJsonDocument::Compact))));
        bool lineShown = false;
        QString lineAt, target;
        if (placed && !place.isEmpty()) {
            in.moveTo(menuAt.x() + place.value(QStringLiteral("x")).toInt() + 30, menuAt.y() + place.value(QStringLiteral("y")).toInt() + place.value(QStringLiteral("h")).toInt() / 2);
            QJsonObject sub;
            waitFor([&] {
                for (const QJsonValue &v : op(a, "popups").value(QStringLiteral("popups")).toArray())
                    if (!entryOf(v.toObject(), QStringLiteral("At the Binder")).isEmpty())
                        sub = v.toObject();
                return !sub.isEmpty();
            }, 4000);
            check(!sub.isEmpty(), QStringLiteral("... Place This Toolbar opens its list of places"));
            const QJsonObject binderEntry = entryOf(sub, QStringLiteral("At the Binder's Right Side"));
            if (!sub.isEmpty() && !binderEntry.isEmpty()) {
                // the submenu by Qt's count beside the first menu; on the screen from where the first menu is
                const QPointF subAt = menuAt + QPointF(sub.value(QStringLiteral("x")).toInt() - first.value(QStringLiteral("x")).toInt(),
                                                       sub.value(QStringLiteral("y")).toInt() - first.value(QStringLiteral("y")).toInt());
                const QPointF from(subAt.x() + 10, menuAt.y() + place.value(QStringLiteral("y")).toInt() + place.value(QStringLiteral("h")).toInt() / 2);
                in.moveTo(from.x(), from.y()); // (straight across into the submenu first, so that it stays open)
                settle(250);
                const QPointF to(subAt.x() + binderEntry.value(QStringLiteral("x")).toInt() + 30, subAt.y() + binderEntry.value(QStringLiteral("y")).toInt() + binderEntry.value(QStringLiteral("h")).toInt() / 2);
                for (int i = 1; i <= 6; ++i) {
                    in.moveTo(from.x() + (to.x() - from.x()) * i / 6, from.y() + (to.y() - from.y()) * i / 6);
                    settle(60);
                }
                lineShown = waitFor([&] {
                    lineAt = propOf(a, QStringLiteral("focusLine"), "lineRect");
                    return lineAt != QLatin1String("0,0,0,0") && !lineAt.isEmpty();
                }, 3000);
                grabOn(a, QStringLiteral("place-menu"));
            }
        }
        const Geo binderNow = geoOf(a, QStringLiteral("binderFrame"));
        Geo line;
        const QStringList r = lineAt.split(QLatin1Char(','));
        if (r.size() == 4) {
            line.r = QRect(r[0].toInt(), r[1].toInt(), r[2].toInt(), r[3].toInt());
            line.visible = !line.r.isEmpty();
        }
        check(lineShown && around(line, binderNow), QStringLiteral("item 277 (261): pointing at \"At the Binder's Right Side\" from outside shows the line around the binder"),
              lineAt + QStringLiteral(" / binder ") + rectText(binderNow.r));
        in.tap(1);
        settle(200);
        in.tap(1);
        check(waitFor([&] { return op(a, "popups").value(QStringLiteral("popups")).toArray().isEmpty() && propOf(a, QStringLiteral("focusLine"), "lineRect") == QLatin1String("0,0,0,0"); }, 3000),
              QStringLiteral("... the menu closed with Escape: the line is gone"), propOf(a, QStringLiteral("focusLine"), "lineRect"));
    }

    step(QStringLiteral("Ctrl+Shift+F11 from the keyboard: full screen"));
    op(a, "focusEditor");
    settle(300);
    in.tap(87, {29, 42});
    const bool full = waitFor([&] { return op(a, "window").value(QStringLiteral("full")).toBool(); }, 6000);
    check(full, QStringLiteral("item 277: Ctrl+Shift+F11 from outside: full screen"));
    settle(1000);
    const QJsonObject mi = op(a, "window");
    const Geo menus = geoOf(a, QStringLiteral("fullScreenMenuButton"));
    check(mi.value(QStringLiteral("h")).toInt() >= 1070 && mi.value(QStringLiteral("w")).toInt() >= 1910, QStringLiteral("... the window covers the whole screen"),
          QStringLiteral("%1x%2").arg(mi.value(QStringLiteral("w")).toInt()).arg(mi.value(QStringLiteral("h")).toInt()));
    check(menus.visible && menus.r.left() < 10 && menus.r.bottom() > mi.value(QStringLiteral("h")).toInt() - 80, QStringLiteral("... no menu bar; the Menus button at the bottom left"),
          rectText(menus.r));
    grabOn(a, QStringLiteral("full-screen"));

    step(QStringLiteral("the Menus button clicked with the pointer"));
    if (full && calibrate(in, a, &offset)) {
        const QPointF m = screen(menus.r.center());
        in.moveTo(m.x(), m.y());
        settle(200);
        in.button(0x110, true);
        settle(80);
        in.button(0x110, false);
        QString popup;
        waitFor([&] { return (popup = op(a, "windows").value(QStringLiteral("popup")).toString()).contains(QLatin1String("QMenu")); }, 4000);
        check(popup.contains(QLatin1String("QMenu")), QStringLiteral("item 277: a click on Menus opens the list of menus"), popup);
        grabOn(a, QStringLiteral("menus"), QStringLiteral("QMenu"));
        in.tap(1);
        check(waitFor([&] { return op(a, "windows").value(QStringLiteral("popup")).toString().isEmpty(); }, 3000), QStringLiteral("... Escape closes it"));
    } else
        check(false, QStringLiteral("the pointer reaches the window in full screen"));

    step(QStringLiteral("Escape in the text leaves full screen"));
    op(a, "focusEditor");
    settle(300);
    in.tap(1);
    check(waitFor([&] { return !op(a, "window").value(QStringLiteral("full")).toBool(); }, 6000), QStringLiteral("item 277: Escape from outside leaves full screen"));
    settle(800);
    grabOn(a, QStringLiteral("after"));
    in.close();
    check(quit(a), QStringLiteral("the program closes"));
}

// ================================================================ two computers (rc8, items 272 to 274)
// A device on another computer: there `qb_crashsafe_tests --remote-agent <port> <dir>` (the Linux line's tools/run-two-computers.sh) starts its
// program and drives it; a case here talks to it through that agent (the driver's questions, and the few things done with the
// device's folders there). The two computers reach each other in their network; Live Sync runs as installed (its own port, its
// own discovery), so they find each other as two writers' computers do.

int remoteAgent(quint16 port)
{
    QTcpServer server;
    if (!server.listen(QHostAddress::Any, port)) {
        std::printf("the agent cannot listen on port %d: %s\n", port, qPrintable(server.errorString()));
        return 1;
    }
    std::printf("agent listening on port %d\n", port);
    // (a trial of both sides on one computer: this side's Live Sync on another port than the controller's)
    if (!qEnvironmentVariableIsEmpty("QB_CS_AGENT_LSPORT"))
        qputenv("QB_LS_PORT", qgetenv("QB_CS_AGENT_LSPORT"));
    auto fleet = std::make_unique<Fleet>();
    Dev *dev = nullptr;
    QMap<QString, Dev *> named;   // (Android 0.109.0) the devices of the case by name; a question may name its device ("dev")
    Made made;
    QTcpSocket *s = nullptr;
    bool end = false;
    QElapsedTimer idle;
    idle.start();
    while (!end) {
        if (!s) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
            if (server.waitForNewConnection(200)) {
                s = server.nextPendingConnection();
                std::printf("controller connected from %s\n", qPrintable(s->peerAddress().toString()));
                idle.restart();
            } else if (idle.elapsed() > 3 * 3600 * 1000)
                break; // (nobody came)
            continue;
        }
        if (s->state() != QAbstractSocket::ConnectedState) {
            // (a connection that ended without "end": a look whether the port is open, or a controller that went away; the agent
            // waits for the next one, its device as it is)
            s->deleteLater();
            s = nullptr;
            idle.restart();
            continue;
        }
        if (!s->canReadLine()) {
            s->waitForReadyRead(50);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            continue;
        }
        const QJsonObject q = QJsonDocument::fromJson(s->readLine()).object();
        const QString what = q.value(QStringLiteral("op")).toString();
        QJsonObject a{{"ok", true}};
        Fleet &f = *fleet;
        if (named.contains(q.value(QStringLiteral("dev")).toString()))
            dev = named.value(q.value(QStringLiteral("dev")).toString());
        // (the end of one case: its devices close, the next case gets devices of its own)
        auto resetAll = [&] {
            for (Dev *d : std::as_const(named))
                quit(*d);
            if (dev && !named.values().contains(dev))
                quit(*dev);
            dev = nullptr;
            named.clear();
            fleet = std::make_unique<Fleet>();
        };
        if (what == QLatin1String("reset")) {
            resetAll();
        } else if (what == QLatin1String("add")) {
            // (Android 0.109.0) a device of the same name still there: the case before ended without its reset (stopped at its time
            // limit); and the device's folder as new, not the one an earlier case left (its pairing, its copies: the second case of a
            // tablet found "Laptop Notes" there, the full run of 2026-12-20 on 7d91b94)
            const QString name = q.value(QStringLiteral("name")).toString();
            if (named.contains(name))
                resetAll();
            QDir(Fleet::rootOf(name)).removeRecursively();
            Fleet &g = *fleet;
            dev = &g.add(name);
            dev->switches = q.value(QStringLiteral("switches")).toBool();
            Fleet::setLiveSync(*dev, q.value(QStringLiteral("liveSync")).toBool(true));
            named.insert(dev->name, dev);
        } else if (what == QLatin1String("file")) {   // (Android 0.109.0) the reading helpers for a folder there
            a["bytes"] = QString::fromLatin1(fileBytes(q.value(QStringLiteral("path")).toString()).toBase64());
        } else if (what == QLatin1String("text")) {
            QString err;
            a["text"] = textOnDisk(q.value(QStringLiteral("folder")).toString(), q.value(QStringLiteral("docId")).toString(), &err);
            a["error"] = err;
        } else if (what == QLatin1String("all")) {
            a["text"] = allFilesText(q.value(QStringLiteral("folder")).toString());
        } else if (what == QLatin1String("snaps")) {
            a["titles"] = QJsonArray::fromStringList(snapshotTitlesOf(q.value(QStringLiteral("folder")).toString(), q.value(QStringLiteral("docId")).toString()));
        } else if (!dev) {
            a = {{"ok", false}, {"error", "no device yet"}};
        } else if (what == QLatin1String("identity")) {
            a["ok"] = f.identities();
            a["id"] = dev->id;
            a["instance"] = dev->instance;
            a["spki"] = QString::fromLatin1(dev->spki.toBase64());
        } else if (what == QLatin1String("setting")) {
            QSettings st(confFile(*dev), QSettings::IniFormat);
            st.setValue(q.value(QStringLiteral("key")).toString(), q.value(QStringLiteral("value")).toVariant());
            st.sync();
        } else if (what == QLatin1String("project")) {
            made = makeProject(dev->root + QStringLiteral("/projects"), q.value(QStringLiteral("title")).toString());
            a["folder"] = made.folder;
            a["file"] = made.file;
            a["ch1"] = made.ch1;
            a["ch2"] = made.ch2;
            a["ch3"] = made.ch3;
        } else if (what == QLatin1String("start")) {
            QString open = q.value(QStringLiteral("open")).toString();
            if (open == QLatin1String("own"))
                open.clear();
            else if (QFileInfo(open).isDir())   // (a joined copy's folder: its project file)
                open = Project::resolveProjectFile(open);
            a["ok"] = start(f, *dev, open, q.value(QStringLiteral("title")).toString());
        } else if (what == QLatin1String("hosted")) {
            a["uuid"] = uuidHostedBy(*dev, q.value(QStringLiteral("title")).toString());
        } else if (what == QLatin1String("drv")) {
            a = call(*dev, q.value(QStringLiteral("q")).toObject(), q.value(QStringLiteral("ms")).toInt(15000));
        } else if (what == QLatin1String("entry")) {
            const col::RegistryEntry e = entryOf(*dev, q.value(QStringLiteral("uuid")).toString());
            a["folder"] = e.folder;
            a["access"] = e.access;
            a["host"] = e.host;
            a["epoch"] = e.epoch;
            a["hostDeviceId"] = e.hostDeviceId;
        } else if (what == QLatin1String("doc")) {
            a["text"] = rawDoc(q.value(QStringLiteral("folder")).toString(), q.value(QStringLiteral("docId")).toString());
        } else if (what == QLatin1String("pair")) {
            col::net::PeerStore ps(dev->lsdir);
            col::net::PeerRecord r;
            r.pin = QByteArray::fromBase64(q.value(QStringLiteral("pin")).toString().toLatin1());
            r.publicKey = QByteArray::fromBase64(q.value(QStringLiteral("spki")).toString().toLatin1());
            r.name = q.value(QStringLiteral("name")).toString();
            r.instanceId = q.value(QStringLiteral("instance")).toString();
            r.pairedAt = QDateTime::currentSecsSinceEpoch();
            r.myKey = QByteArray::fromBase64(q.value(QStringLiteral("myKey")).toString().toLatin1());
            r.discoveryKey = QByteArray::fromBase64(q.value(QStringLiteral("discoveryKey")).toString().toLatin1());
            ps.add(r);
        } else if (what == QLatin1String("paired")) {
            col::net::PeerStore ps(dev->lsdir);
            a["ok"] = ps.contains(QByteArray::fromBase64(q.value(QStringLiteral("pin")).toString().toLatin1()));
        } else if (what == QLatin1String("quit")) {
            a["ok"] = quit(*dev);
        } else if (what == QLatin1String("kill")) {
            killDev(*dev);
        } else if (what == QLatin1String("end")) {
            end = true;
        } else {
            a = {{"ok", false}, {"error", QStringLiteral("unknown op ") + what}};
        }
        s->write(QJsonDocument(a).toJson(QJsonDocument::Compact) + '\n');
        s->flush();
        s->waitForBytesWritten(5000);
    }
    for (Dev *d : std::as_const(named))
        quit(*d);
    if (dev && !named.values().contains(dev))
        quit(*dev);
    std::printf("agent ends\n");
    return 0;
}

namespace {

// the controller's side: the agent of the other computer, and its device
struct Partner {
    QTcpSocket sock;
    Dev dev;
    QString host; // its address in the network
    bool connect(const QString &name, bool liveSync = true)
    {
        const QString where = qEnvironmentVariable("QB_CS_PARTNER");
        const int colon = where.lastIndexOf(QLatin1Char(':'));
        host = where.left(colon);
        const quint16 port = quint16(where.mid(colon + 1).toUInt());
        const bool reached = waitFor([&] {
            if (sock.state() == QAbstractSocket::ConnectedState)
                return true;
            sock.abort();
            sock.connectToHost(host, port);
            sock.waitForConnected(2000);
            return sock.state() == QAbstractSocket::ConnectedState;
        }, 120000);
        check(reached, QStringLiteral("the other computer's agent answers (%1)").arg(where), sock.errorString());
        if (!reached)
            return false;
        dev.name = name;
        dev.agent = &sock;
        return ok(agentCall(dev, {{"op", "add"}, {"name", name}, {"switches", false}, {"liveSync", liveSync}}));
    }
    bool identity()
    {
        const QJsonObject o = agentCall(dev, {{"op", "identity"}}, 60000);
        dev.id = o.value(QStringLiteral("id")).toString();
        dev.instance = o.value(QStringLiteral("instance")).toString();
        dev.spki = QByteArray::fromBase64(o.value(QStringLiteral("spki")).toString().toLatin1());
        return ok(o) && !dev.id.isEmpty();
    }
    ~Partner()
    {
        if (sock.state() == QAbstractSocket::ConnectedState) {
            agentCall(dev, {{"op", "reset"}}, 90000); // (the agent waits for the next case; it ends by its time limit)
            sock.disconnectFromHost();
        }
    }
};

// this computer's address in the network the other computer is in
QString ownAddress(const QString &partner)
{
    if (!qEnvironmentVariableIsEmpty("QB_CS_SELF"))
        return qEnvironmentVariable("QB_CS_SELF");
    const QHostAddress p(partner);
    for (const QNetworkInterface &i : QNetworkInterface::allInterfaces())
        for (const QNetworkAddressEntry &e : i.addressEntries())
            if (e.ip().protocol() == QAbstractSocket::IPv4Protocol && !e.ip().isLoopback() && p.isInSubnet(e.ip(), e.prefixLength()))
                return e.ip().toString();
    return QString();
}

} // namespace

// ================================================================ S-F11 Co-Op on two computers in one network (rc8, item 272)
// Desk here, Laptop on the other computer: paired through both windows by address, the project shared and joined, then Co-Op as
// in S-F09: the live text, the token while one writes and after 5 s, the colors, the word count, nothing lost; Live Sync as
// installed on both (its own port, its discovery).
void caseSF11()
{
    if (qEnvironmentVariableIsEmpty("QB_CS_PARTNER")) {
        std::printf("SKIP  [two computers] the other computer's agent is not named (QB_CS_PARTNER)\n");
        return;
    }
    Partner p;
    if (!p.connect(QStringLiteral("Laptop")))
        return;
    Dev &b = p.dev;
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    a.switches = false;
    const QString self = ownAddress(p.host);
    check(!self.isEmpty(), QStringLiteral("this computer has an address in the other one's network"), self);
    if (!f.identities() || !p.identity())
        return;
    {
        QSettings st(confFile(a), QSettings::IniFormat);
        st.setValue(QStringLiteral("livesync/coopColor"), QStringLiteral("#3cb44b"));
        st.sync();
    }
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Coop Novel"));
    if (!start(f, a, m.file) || !ok(agentCall(b, {{"op", "start"}, {"open", "own"}}, 120000))) {
        check(false, QStringLiteral("both programs start"));
        return;
    }

    step(QStringLiteral("pairing through both windows, Laptop by Desk's address"));
    trigger(a, QStringLiteral("options"));
    waitWindow(a, QStringLiteral("qb::OptionsDialog"));
    op(a, "pick", {{"name", "optionPages"}, {"text", "Live Sync"}});
    settle(400);
    check(click(a, QStringLiteral("liveSyncPair")) && waitWindow(a, QStringLiteral("pairingDialog")), QStringLiteral("Desk: Pair a Device... opens"));
    trigger(b, QStringLiteral("lsJoinProject"));
    check(waitWindow(b, QStringLiteral("joinDialog")), QStringLiteral("Laptop: Join a Project... opens"));
    check(click(b, QStringLiteral("joinPairFirst"), QStringLiteral("joinDialog")) && waitWindow(b, QStringLiteral("pairingDialog")),
          QStringLiteral("Laptop: Pair a Device... from there"));
    click(b, QStringLiteral("pairByAddress"), QStringLiteral("pairingDialog"));
    check(waitFor([&] { return ok(op(b, "input", {{"text", self}})); }, 10000), QStringLiteral("Laptop: Connect by Address... takes Desk's address (%1)").arg(self));
    QString codeA, codeB;
    const bool codes = waitFor([&] {
        codeA = op(a, "find", {{"name", "pairCode"}}).value(QStringLiteral("text")).toString();
        codeB = op(b, "find", {{"name", "pairCode"}}).value(QStringLiteral("text")).toString();
        return codeA.size() >= 6 && codeB.size() >= 6;
    }, 30000);
    check(codes && codeA == codeB, QStringLiteral("both windows show the same six digits"), codeA + QStringLiteral(" / ") + codeB);
    click(a, QStringLiteral("pairMatch"), QStringLiteral("pairingDialog"));
    settle(1500);
    click(b, QStringLiteral("pairMatch"), QStringLiteral("pairingDialog"));
    auto paired = [&](Dev &d) { return op(d, "find", {{"name", "pairState"}, {"in", "pairingDialog"}}).value(QStringLiteral("text")).toString().startsWith(QLatin1String("Paired")); };
    check(waitFor([&] { return paired(a) && paired(b); }, 30000), QStringLiteral("Codes Match on both: both say \"Paired\""));
    grabOn(a, QStringLiteral("paired-desk"), QStringLiteral("pairingDialog"));
    grabOn(b, QStringLiteral("paired-laptop"), QStringLiteral("pairingDialog"));
    op(a, "close", {{"in", "pairingDialog"}});
    op(b, "close", {{"in", "pairingDialog"}});
    op(a, "close", {{"in", "qb::OptionsDialog"}});
    op(b, "close", {{"in", "joinDialog"}});
    settle(1000);

    const QString uuid = shareAndJoin(a, {&b}, QStringLiteral("Coop Novel"));
    if (uuid.isEmpty())
        return;
    const QString rb = replicaOf(b, uuid);
    showOn(a, QStringLiteral("Chapter One"));
    showOn(b, QStringLiteral("Chapter One"));

    step(QStringLiteral("Desk types in chapter one; Laptop on the other computer watches"));
    op(a, "focusEditor");
    const QString words = QStringLiteral(" Lanterns travel quietly between harbours while gulls circle, and the keeper writes everything down.");
    typeOn(a, words, 110);
    QList<qint64> delays;
    for (const char *w : {"Lanterns", "quietly", "harbours", "circle", "keeper"})
        delays << arrivalOf(a, b, QLatin1String(w), 20000);
    QStringList shown;
    qint64 worst = 0;
    bool all = true;
    for (qint64 d : delays) {
        shown << QString::number(d);
        all = all && d >= 0;
        worst = qMax(worst, d);
    }
    fact(QStringLiteral("S-F11 arrival (ms)"), shown.join(QStringLiteral(", ")));
    check(all && worst <= 1500, QStringLiteral("item 272: each word Desk types shows on the other computer live (within 1.5 s)"), shown.join(QStringLiteral(", ")));
    int liveWords = -1, shownWords = -2;
    waitFor([&] {
        const QJsonObject o = editorOf(b);
        liveWords = text::count(o.value(QStringLiteral("text")).toString()).words;
        shownWords = o.value(QStringLiteral("count")).toString().remove(QRegularExpression(QStringLiteral("[^0-9]"))).toInt();
        return liveWords > 5 && shownWords == liveWords;
    }, 2500);
    check(liveWords > 5 && shownWords == liveWords, QStringLiteral("item 272: Laptop's word count follows the live text"), QStringLiteral("%1 shown, %2 in the text").arg(shownWords).arg(liveWords));
    const QJsonObject during = editorOf(b);
    check(during.value(QStringLiteral("coopName")).toString() == QLatin1String("Desk") && during.value(QStringLiteral("coopColor")).toString() == QLatin1String("#3cb44b")
              && during.value(QStringLiteral("coopTints")).toInt() > 0,
          QStringLiteral("item 272: Laptop shows Desk's cursor, name and chosen color, and Desk's new text tinted"),
          QString::fromUtf8(QJsonDocument(during).toJson(QJsonDocument::Compact)));
    grabOn(b, QStringLiteral("laptop-watching"));

    step(QStringLiteral("Laptop tries to type while Desk holds the token"));
    op(b, "focusEditor");
    typeOn(b, QStringLiteral("NOPE"), 60);
    waitTyped(b, 10000);
    settle(2500);
    check(!editorText(b).contains(QLatin1String("NOPE")) && !editorText(a).contains(QLatin1String("NOPE")), QStringLiteral("item 272: a watcher's keys are not taken while the other writes"));
    waitTyped(a, 60000);
    QElapsedTimer quiet;
    quiet.start();
    const QString deskText = editorText(a);

    step(QStringLiteral("7 s after Desk's last key Laptop types: the token goes over"));
    waitFor([] { return false; }, qMax<qint64>(0, 7000 - quiet.elapsed()));
    check(norm(editorText(b)) == norm(deskText), QStringLiteral("Laptop has Desk's whole text when Desk stops"));
    op(b, "focusEditor");
    const QString mine = QStringLiteral(" Laptop takes the pen now.");
    typeOn(b, mine, 110);
    const qint64 back = arrivalOf(b, a, QStringLiteral("pen"), 20000);
    waitTyped(b, 30000);
    fact(QStringLiteral("S-F11 arrival on Desk after the handover (ms)"), QString::number(back));
    check(back >= 0 && back <= 1500, QStringLiteral("item 272: after the handover Laptop's words show on Desk live"), QString::number(back));
    const QJsonObject onDesk = editorOf(a);
    const QString laptopColor = onDesk.value(QStringLiteral("coopColor")).toString();
    check(onDesk.value(QStringLiteral("coopName")).toString() == QLatin1String("Laptop") && !laptopColor.isEmpty()
              && QColor(laptopColor).isValid() && laptopColor != QLatin1String("#3cb44b"),
          QStringLiteral("item 272: Desk shows Laptop's cursor with its name, in a color other than Desk's"), laptopColor);
    grabOn(a, QStringLiteral("desk-watching"));

    step(QStringLiteral("nothing lost; both folders hold the same text"));
    settle(6500);
    const QString want = editorText(b);
    check(norm(want).contains(norm(words)) && norm(want).endsWith(norm(mine)), QStringLiteral("nothing typed is lost at the handover"), norm(want).right(100));
    QString got;
    const bool same = waitFor([&] {
        got = agentCall(b, {{"op", "doc"}, {"folder", rb}, {"docId", m.ch1}}).value(QStringLiteral("text")).toString();
        return rawDoc(m.folder, m.ch1) == norm(want) && got == norm(want);
    }, 40000);
    check(same, QStringLiteral("item 272: Desk's folder and the copy on the other computer hold the same text"), got.right(80));
    check(norm(editorText(a)) == norm(want), QStringLiteral("Desk's editor shows the same text"));
    quit(b);
    quit(a);
}

// ================================================================ S-F13 two computers: Live Sync switched on with the hosted project
// open, the takeover and the reunion (rc8, item 274)
// Desk hosts, Laptop (the other computer) joined. Desk switches Live Sync off, writes in the project it hosts, and switches Live
// Sync on again in File > Options while the project is open: the window closes and opens it again, and Laptop gets what was written.
// Then Desk's computer goes off (its program killed): Laptop takes the hosting over and writes on; Desk starts again, meets the
// newer hosting and follows it; after a minute in step Desk hosts again; nothing is lost.
void caseSF13()
{
    if (qEnvironmentVariableIsEmpty("QB_CS_PARTNER")) {
        std::printf("SKIP  [two computers] the other computer's agent is not named (QB_CS_PARTNER)\n");
        return;
    }
    Partner p;
    if (!p.connect(QStringLiteral("Laptop")))
        return;
    Dev &b = p.dev;
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    a.switches = false;
    const QString self = ownAddress(p.host);
    if (!f.identities() || !p.identity())
        return;
    // paired before (as Pair a Device leaves both): each keeps the other
    {
        const auto key = [](const char *tag) { return QCryptographicHash::hash(QByteArray("cs-key-") + tag, QCryptographicHash::Sha256).left(16); };
        col::net::PeerStore ps(a.lsdir);
        col::net::PeerRecord r;
        r.pin = col::net::DeviceIdentity::pinOfPublicKey(b.spki);
        r.publicKey = b.spki;
        r.name = b.name;
        r.instanceId = b.instance;
        r.pairedAt = QDateTime::currentSecsSinceEpoch();
        r.myKey = key("a>b");
        r.discoveryKey = key("b>a");
        ps.add(r);
        check(ok(agentCall(b, {{"op", "pair"}, {"pin", QString::fromLatin1(col::net::DeviceIdentity::pinOfPublicKey(a.spki).toBase64())},
                               {"spki", QString::fromLatin1(a.spki.toBase64())}, {"name", a.name}, {"instance", a.instance},
                               {"myKey", QString::fromLatin1(key("b>a").toBase64())}, {"discoveryKey", QString::fromLatin1(key("a>b").toBase64())}})),
              QStringLiteral("both computers keep the other as paired"));
    }
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Harbour Novel"));
    if (!start(f, a, m.file) || !ok(agentCall(b, {{"op", "start"}, {"open", "own"}}, 120000))) {
        check(false, QStringLiteral("both programs start"));
        return;
    }
    const QString uuid = shareAndJoin(a, {&b}, QStringLiteral("Harbour Novel"));
    if (uuid.isEmpty())
        return;
    const QString rb = replicaOf(b, uuid);
    auto docOnB = [&](const QString &id) { return agentCall(b, {{"op", "doc"}, {"folder", rb}, {"docId", id}}).value(QStringLiteral("text")).toString(); };

    step(QStringLiteral("Desk: File > Options > Live Sync, off; it writes in the project it hosts"));
    auto liveSyncSwitch = [&](bool on) {
        trigger(a, QStringLiteral("options"));
        waitWindow(a, QStringLiteral("qb::OptionsDialog"));
        op(a, "pick", {{"name", "optionPages"}, {"text", "Live Sync"}});
        settle(500);
        if (op(a, "find", {{"name", "liveSyncOn"}}).value(QStringLiteral("checked")).toBool() != on)
            click(a, QStringLiteral("liveSyncOn"));
        settle(1200);
        const bool now = op(a, "find", {{"name", "liveSyncOn"}}).value(QStringLiteral("checked")).toBool();
        op(a, "close", {{"in", "qb::OptionsDialog"}});
        settle(800);
        return now == on;
    };
    check(liveSyncSwitch(false), QStringLiteral("Live Sync is switched off on Desk"));
    check(waitFor([&] { return op(a, "ping").value(QStringLiteral("title")).toString().contains(QLatin1String("Harbour Novel")); }, 15000),
          QStringLiteral("the hosted project stays open"));
    showOn(a, QStringLiteral("Chapter One"));
    op(a, "focusEditor");
    const QString offline = QStringLiteral(" Written on Desk while Live Sync was off.");
    typeOn(a, offline, 90);
    waitTyped(a, 30000);
    op(a, "key", {{"keys", "Ctrl+S"}});
    settle(1500);
    check(rawDoc(m.folder, m.ch1).contains(norm(offline)), QStringLiteral("the text is saved in Desk's folder"));
    check(!docOnB(m.ch1).contains(norm(offline)), QStringLiteral("... Laptop does not have it yet"));

    step(QStringLiteral("Desk switches Live Sync on while the project is open"));
    op(a, "focusEditor");
    const QString justBefore = QStringLiteral(" Typed just before.");
    typeOn(a, justBefore, 90);
    waitTyped(a, 20000);
    check(liveSyncSwitch(true), QStringLiteral("Live Sync is switched on on Desk"));
    const bool reopened = waitFor([&] {
        const QJsonObject o = op(a, "ping");
        return o.value(QStringLiteral("title")).toString().contains(QLatin1String("Harbour Novel")) && upToDate(buttonText(a));
    }, 60000);
    check(reopened, QStringLiteral("item 274: the project is open again, Live Sync \"Up to date\""), buttonText(a));
    const bool arrived = waitFor([&] {
        const QString t = docOnB(m.ch1);
        return t.contains(norm(offline)) && t.contains(norm(justBefore));
    }, 60000);
    check(arrived, QStringLiteral("item 274: Laptop gets what Desk wrote while Live Sync was off and just before it was switched on"), docOnB(m.ch1).right(90));
    showOn(b, QStringLiteral("Chapter One"));
    check(waitFor([&] { return norm(editorText(b)).contains(norm(offline)); }, 20000), QStringLiteral("... and shows it in its editor"));
    grabOn(a, QStringLiteral("switched-on-desk"));

    step(QStringLiteral("Desk's computer goes off: Laptop takes the hosting over"));
    showOn(b, QStringLiteral("Chapter Two"));
    waitFor([] { return false; }, 12000); // (the signed addresses pass round)
    killDev(a);
    QElapsedTimer since;
    since.start();
    const bool bHosts = waitFor([&] {
        const col::RegistryEntry e = entryOf(b, uuid);
        return e.host && e.epoch >= 2;
    }, 150000);
    check(bHosts, QStringLiteral("item 274: Laptop hosts in a new epoch"), QStringLiteral("after %1 s").arg(since.elapsed() / 1000));
    check(waitFor([&] { return upToDate(buttonText(b)); }, 30000), QStringLiteral("... its button says \"Up to date\""), buttonText(b) + QStringLiteral(" | ") + buttonTip(b));
    op(b, "focusEditor");
    const QString onLaptop = QStringLiteral(" Laptop writes on while Desk is away.");
    typeOn(b, onLaptop, 90);
    waitTyped(b, 30000);
    grabOn(b, QStringLiteral("takeover-laptop"));

    step(QStringLiteral("Desk starts again: the reunion"));
    if (!start(f, a, m.file))
        return;
    const bool follows = waitFor([&] {
        const col::RegistryEntry e = entryOf(a, uuid);
        return !e.host && e.hostDeviceId == b.id;
    }, 150000);
    check(follows, QStringLiteral("item 274: Desk meets the newer hosting and follows Laptop"),
          QStringLiteral("host=%1 epoch=%2").arg(entryOf(a, uuid).host).arg(entryOf(a, uuid).epoch));
    const bool same = waitFor([&] { return rawDoc(m.folder, m.ch2).contains(norm(onLaptop)) && rawDoc(m.folder, m.ch1) == docOnB(m.ch1); }, 60000);
    check(same, QStringLiteral("item 274: Desk's folder gets Laptop's text; both hold the same chapters"), rawDoc(m.folder, m.ch2).right(80));
    grabOn(a, QStringLiteral("reunion-desk"));

    step(QStringLiteral("the handback after a minute in step"));
    const bool back = waitFor([&] {
        const col::RegistryEntry e = entryOf(a, uuid);
        return e.host && e.epoch >= 3;
    }, 200000);
    check(back, QStringLiteral("item 274: Desk hosts again"), QStringLiteral("host=%1 epoch=%2").arg(entryOf(a, uuid).host).arg(entryOf(a, uuid).epoch));
    check(waitFor([&] { return entryOf(b, uuid).hostDeviceId == a.id && upToDate(buttonText(b)); }, 60000), QStringLiteral("Laptop follows Desk again"),
          buttonText(b));
    showOn(b, QStringLiteral("Chapter Three"));
    op(b, "focusEditor");
    const QString last = QStringLiteral(" The last line, after the handback.");
    typeOn(b, last, 90);
    waitTyped(b, 30000);
    const QString shownB = editorText(b);
    check(waitFor([&] { return rawDoc(m.folder, m.ch3) == norm(shownB) && docOnB(m.ch3) == norm(shownB); }, 40000),
          QStringLiteral("item 274: editing goes on after the handback; nothing was lost"), rawDoc(m.folder, m.ch3).right(80));
    quit(b);
    quit(a);
}

// ================================================================ S-F12 over the internet through the official server (rc8, items 272, 273)
// Two computers that cannot reach each other directly in a network: a GitHub machine (QB_CS_ROLE=host; the Linux line's .github/workflows/wan-peer.yml)
// and a VM of the writer's network (QB_CS_ROLE=guest), both through the official connecting server. The host switches sync over the
// internet on, shares a project and invites; its code reaches the guest on the branch "ci/wan-peer" (the code is good for 10 minutes
// and for one device; the host lets in only the device named for this run, QB_CS_NONCE). The guest asks to join with the code, the
// host allows, the copy comes over; then Co-Op in chapter one, each side's steps following the other's words in the text. A run
// without a direct connection between the two is reported as such (Live Sync sends no project data through the server).
namespace {

// 0.109.0 (item 386): on the branch ci/wan-peer (tools/ci-branch.sh), read with git (no cache between, no request limit)
const char *kInviteRepo = "https://github.com/Shelin-boop/Quillbinder_Collection.git";

// the file invite-<nonce>.txt of the branch ci/wan-peer ("" while it is not there)
QString inviteOf(const QString &nonce)
{
    QTemporaryDir dir;
    auto git = [&](const QStringList &args, QByteArray *out = nullptr) {
        QProcess p;
        p.setWorkingDirectory(dir.path());
        p.start(QStringLiteral("git"), args);
        const bool ok = p.waitForFinished(60000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
        if (out)
            *out = p.readAllStandardOutput();
        return ok;
    };
    QByteArray text;
    if (!git({QStringLiteral("init"), QStringLiteral("-q")})
        || !git({QStringLiteral("fetch"), QStringLiteral("-q"), QStringLiteral("--depth"), QStringLiteral("1"), QString::fromLatin1(kInviteRepo),
                 QStringLiteral("refs/heads/ci/wan-peer")})
        || !git({QStringLiteral("show"), QStringLiteral("FETCH_HEAD:invite-%1.txt").arg(nonce)}, &text))
        return QString();
    return QString::fromUtf8(text).trimmed();
}

// sync over the internet on, through the project's public server: File > Options > Live Sync, as a writer does it
bool internetOn(Dev &d, QString *state)
{
    trigger(d, QStringLiteral("options"));
    waitWindow(d, QStringLiteral("qb::OptionsDialog"));
    op(d, "pick", {{"name", "optionPages"}, {"text", "Live Sync"}});
    settle(600);
    const QJsonObject choice = op(d, "find", {{"name", "liveSyncWanOfficial"}});
    if (!ok(choice)) // 0.115.0: its address is typed in (a released program of before, S-F15, still has the choice)
        op(d, "lineEdit", {{"name", "liveSyncWanServer"}, {"text", "quillbinder.net"}, {"enter", true}});
    else if (!choice.value(QStringLiteral("checked")).toBool())
        click(d, QStringLiteral("liveSyncWanOfficial"));
    settle(400);
    if (!op(d, "find", {{"name", "liveSyncWanOn"}}).value(QStringLiteral("checked")).toBool()) {
        click(d, QStringLiteral("liveSyncWanOn"));
        // (rc8, S-F15) the first time, a program without the test switches asks whether invitation links open its Join window:
        // as a writer answers it
        if (waitFor([&] { return ok(op(d, "msgbox")); }, 5000)) {
            const QJsonObject b = op(d, "msgbox");
            note(QStringLiteral("(sync over the internet asked: %1)").arg(b.value(QStringLiteral("title")).toString()));
            grabOn(d, QStringLiteral("internet-asked"));
            op(d, "msgbox", {{"button", b.value(QStringLiteral("buttons")).toArray().contains(QStringLiteral("Open Them Here")) ? QStringLiteral("Open Them Here")
                                                                                                                              : QStringLiteral("OK")}});
        }
    }
    // (the server check of item 280 came with rc8; a released program before it only says so in the line: S-F15 with rc7)
    const bool up = waitFor([&] {
        return propOf(d, QStringLiteral("liveSyncWanState"), "qbServerCheck") == QLatin1String("ok")
               || op(d, "find", {{"name", "liveSyncWanState"}}).value(QStringLiteral("text")).toString().startsWith(QLatin1String("Online at the sync server"));
    }, 120000);
    *state = op(d, "find", {{"name", "liveSyncWanState"}}).value(QStringLiteral("text")).toString();
    grabOn(d, QStringLiteral("internet-on"), QStringLiteral("qb::OptionsDialog"));
    op(d, "close", {{"in", "qb::OptionsDialog"}});
    settle(600);
    return up;
}

// the editor's text stays the same for `ms` (the other side has stopped typing)
bool quietFor(Dev &d, int ms, int limit)
{
    QString last = editorText(d);
    QElapsedTimer still;
    still.start();
    return waitFor([&] {
        const QString now = editorText(d);
        if (now != last) {
            last = now;
            still.restart();
        }
        return still.elapsed() >= ms;
    }, limit);
}

} // namespace

void caseSF12()
{
    const QString role = qEnvironmentVariable("QB_CS_ROLE"), nonce = qEnvironmentVariable("QB_CS_NONCE");
    if ((role != QLatin1String("host") && role != QLatin1String("guest")) || nonce.isEmpty()) {
        std::printf("SKIP  [internet] one side of a test over the internet (QB_CS_ROLE, QB_CS_NONCE)\n");
        return;
    }
    const bool host = role == QLatin1String("host");
    const QString me = host ? QStringLiteral("Runner %1").arg(nonce) : QStringLiteral("VM %1").arg(nonce);
    const QString other = host ? QStringLiteral("VM %1").arg(nonce) : QStringLiteral("Runner %1").arg(nonce);
    fact(QStringLiteral("S-F12 role"), role);
    Fleet f;
    Dev &a = f.add(me);
    a.switches = false;
    if (!f.identities())
        return;
    const QString title = QStringLiteral("Internet Novel");
    const QString ready = QStringLiteral(" Guest is ready."), hostLine = QStringLiteral(" Host writes over the internet."),
                  answer = QStringLiteral(" Guest answers."), done = QStringLiteral(" Host is done.");

    if (host) {
        const Made m = makeProject(a.root + QStringLiteral("/projects"), title);
        if (!start(f, a, m.file))
            return;
        step(QStringLiteral("sync over the internet on, through the official server"));
        QString state;
        check(internetOn(a, &state), QStringLiteral("item 273: the official connecting server answers; sync over the internet is on"), state);
        fact(QStringLiteral("S-F12 internet state (host)"), state);
        const QString uuid = [&] {
            check(trigger(a, QStringLiteral("lsShareProject")), QStringLiteral("Share This Project... is offered"));
            QString u;
            waitFor([&] { return !(u = uuidHostedBy(a, title)).isEmpty(); }, 30000);
            return u;
        }();
        check(!uuid.isEmpty() && waitFor([&] { return upToDate(buttonText(a)); }, 30000), QStringLiteral("the project is shared"));
        op(a, "close", {{"in", "hostedDialog"}});

        step(QStringLiteral("Invite over the Internet...; the code goes to the other side"));
        {
            // (Android 0.106.0, the Android phase: it failed on the tablet without a word) the command's state and the windows open
            const QJsonObject inv = op(a, "trigger", {{"name", QStringLiteral("lsInvite")}});
            const bool opened = ok(inv) && waitWindow(a, QStringLiteral("inviteDialog"));
            QStringList wins;
            if (!opened)
                for (const QJsonValue &v : op(a, "windows").value(QStringLiteral("windows")).toArray())
                    wins << v.toObject().value(QStringLiteral("name")).toString() + QLatin1Char('/') + v.toObject().value(QStringLiteral("title")).toString();
            check(opened, QStringLiteral("item 273: Invite over the Internet... opens"),
                  opened ? QString() : QStringLiteral("the command: found %1, enabled %2; the windows: %3; the state: %4")
                                           .arg(inv.value(QStringLiteral("found")).toBool()).arg(inv.value(QStringLiteral("enabled")).toBool())
                                           .arg(wins.join(QLatin1String(", ")), buttonText(a)));
        }
        QString code;
        waitFor([&] { return !(code = op(a, "find", {{"name", "inviteCode"}}).value(QStringLiteral("text")).toString()).isEmpty(); }, 30000);
        check(!code.isEmpty(), QStringLiteral("item 273: the invitation shows a join code"), op(a, "find", {{"name", "inviteTime"}}).value(QStringLiteral("text")).toString());
        if (code.isEmpty())
            return;
        grabOn(a, QStringLiteral("invite"), QStringLiteral("inviteDialog"));
        writeText(ctx().dir + QStringLiteral("/invite.txt"), code.toUtf8());
        QElapsedTimer made;
        made.start();
        // the other side asks; a code that ran out is made anew (the workflow publishes the newest)
        QString asked;
        const bool came = waitFor([&] {
            asked = op(a, "find", {{"name", "inviteAskText"}}).value(QStringLiteral("text")).toString();
            if (!asked.isEmpty())
                return true;
            if (made.elapsed() > 9 * 60 * 1000 && click(a, QStringLiteral("inviteNew"), QStringLiteral("inviteDialog"))) {
                settle(3000);
                code = op(a, "find", {{"name", "inviteCode"}}).value(QStringLiteral("text")).toString();
                writeText(ctx().dir + QStringLiteral("/invite.txt"), code.toUtf8());
                made.restart();
            }
            return false;
        }, 50 * 60 * 1000);
        check(came, QStringLiteral("item 273: the other device asks to join with the code"), asked);
        if (!came)
            return;
        grabOn(a, QStringLiteral("asked"), QStringLiteral("inviteDialog"));
        if (!asked.contains(other)) {
            click(a, QStringLiteral("inviteRefuse"), QStringLiteral("inviteDialog"));
            check(false, QStringLiteral("the device that asks is the one of this run (else it is refused)"), asked);
            return;
        }
        check(click(a, QStringLiteral("inviteAllow"), QStringLiteral("inviteDialog")), QStringLiteral("item 273: Allow lets it in"));
        QString result;
        waitFor([&] { return !(result = op(a, "find", {{"name", "inviteResult"}}).value(QStringLiteral("text")).toString()).isEmpty(); }, 120000);
        fact(QStringLiteral("S-F12 invitation result"), result);
        grabOn(a, QStringLiteral("allowed"), QStringLiteral("inviteDialog"));
        op(a, "close", {{"in", "inviteDialog"}});

        step(QStringLiteral("Co-Op over the internet: the host follows the guest's words"));
        showOn(a, QStringLiteral("Chapter One"));
        const bool guestReady = waitFor([&] { return editorText(a).contains(ready.trimmed()); }, 20 * 60 * 1000);
        check(guestReady, QStringLiteral("item 272: the guest's words arrive over the internet"), editorText(a).right(80));
        if (!guestReady) {
            fact(QStringLiteral("S-F12 button (host)"), buttonText(a) + QStringLiteral(" | ") + buttonTip(a));
            quit(a);
            return;
        }
        note(QStringLiteral("(the host's editor when the guest's words came: %1)").arg(QString::fromUtf8(QJsonDocument(op(a, "editor")).toJson(QJsonDocument::Compact))));
        quietFor(a, 7000, 60000);
        op(a, "focusEditor");
        typeOn(a, hostLine, 110);
        waitTyped(a, 30000);
        const bool answered = waitFor([&] { return editorText(a).contains(answer.trimmed()); }, 5 * 60 * 1000);
        check(answered, QStringLiteral("item 272: after the handover the guest's answer arrives"), editorText(a).right(80));
        const QJsonObject during = op(a, "editor");
        check(during.value(QStringLiteral("coopName")).toString() == other && !during.value(QStringLiteral("coopColor")).toString().isEmpty(),
              QStringLiteral("item 272: the host shows the guest's cursor with its name and color"), QString::fromUtf8(QJsonDocument(during).toJson(QJsonDocument::Compact)));
        grabOn(a, QStringLiteral("host-watching"));
        quietFor(a, 7000, 60000);
        op(a, "focusEditor");
        typeOn(a, done, 110);
        waitTyped(a, 30000);
        waitFor([] { return false; }, 20000);
        const QString t = rawDoc(m.folder, m.ch1);
        check(t.contains(norm(ready)) && t.contains(norm(hostLine)) && t.contains(norm(answer)) && t.contains(norm(done)),
              QStringLiteral("item 272: the host's folder holds every line of both"), t.right(120));
        quit(a);
        return;
    }

    // ---- the guest: a VM of the writer's network
    if (!start(f, a, QString()))
        return;
    step(QStringLiteral("the code from the other side (the branch ci/wan-peer)"));
    QString code;
    const bool got = waitFor([&] {
        code = inviteOf(nonce);
        if (code.isEmpty())
            waitFor([] { return false; }, 15000);
        return !code.isEmpty();
    }, 60 * 60 * 1000);
    check(got, QStringLiteral("the host's invitation code arrives"), QStringLiteral("ci/wan-peer: invite-%1.txt").arg(nonce));
    if (!got)
        return;
    step(QStringLiteral("Join a Project... > Join with a Code"));
    trigger(a, QStringLiteral("lsJoinProject"));
    check(waitWindow(a, QStringLiteral("joinDialog")), QStringLiteral("Join a Project... opens"));
    op(a, "lineEdit", {{"name", "joinCodeField"}, {"text", code}, {"in", "joinDialog"}});
    settle(500);
    check(click(a, QStringLiteral("joinCodeButton"), QStringLiteral("joinDialog")), QStringLiteral("item 273: Join with Code can be pressed"));
    // 0.109.0: the join window's own note (joinNote; the code's note is hidden once the code is whole), and the wait ends when it
    // says that the join ended without the project, so that the failure names the program's reason at once
    QString note;
    bool ended = false;
    const bool waited = waitFor([&] {
        note = op(a, "find", {{"name", "joinNote"}, {"in", "joinDialog"}}).value(QStringLiteral("text")).toString();
        ended = note.contains(QLatin1String("could not be joined"));
        return ended || (op(a, "ping").value(QStringLiteral("title")).toString().contains(title) && upToDate(buttonText(a)));
    }, 20 * 60 * 1000);
    const bool joined = waited && !ended;
    grabOn(a, QStringLiteral("joined"));
    fact(QStringLiteral("S-F12 join note (guest)"), note);
    check(joined, QStringLiteral("item 273: the host lets it in and the copy comes over the internet: the project is open, \"Up to date\""),
          note + QStringLiteral(" | ") + buttonText(a) + QStringLiteral(" | ") + buttonTip(a));
    if (!joined) {
        quit(a);
        return;
    }
    op(a, "close", {{"in", "joinDialog"}});
    QString uuid;
    {
        col::Registry r(a.lsdir);
        for (const col::RegistryEntry &e : r.entries())
            if (!e.host)
                uuid = e.uuid;
    }
    step(QStringLiteral("Co-Op over the internet: the guest writes first"));
    showOn(a, QStringLiteral("Chapter One"));
    op(a, "focusEditor");
    typeOn(a, ready, 110);
    waitTyped(a, 30000);
    const bool hostWrote = waitFor([&] { return editorText(a).contains(hostLine.trimmed()); }, 5 * 60 * 1000);
    check(hostWrote, QStringLiteral("item 272: the host's words arrive live on the guest"), editorText(a).right(80));
    const QJsonObject during = op(a, "editor");
    check(during.value(QStringLiteral("coopName")).toString() == other && !during.value(QStringLiteral("coopColor")).toString().isEmpty(),
          QStringLiteral("item 272: the guest shows the host's cursor with its name and color"), QString::fromUtf8(QJsonDocument(during).toJson(QJsonDocument::Compact)));
    grabOn(a, QStringLiteral("guest-watching"));
    quietFor(a, 7000, 60000);
    op(a, "focusEditor");
    typeOn(a, answer, 110);
    waitTyped(a, 30000);
    check(editorText(a).contains(answer.trimmed()), QStringLiteral("item 272: after 5 s the guest takes the token by typing"));
    const bool finished = waitFor([&] { return editorText(a).contains(done.trimmed()); }, 5 * 60 * 1000);
    check(finished, QStringLiteral("the host's last line arrives"));
    waitFor([] { return false; }, 15000);
    const QString t = editorText(a);
    check(norm(t).contains(norm(ready)) && norm(t).contains(norm(hostLine)) && norm(t).contains(norm(answer)) && norm(t).contains(norm(done)),
          QStringLiteral("item 272: the guest's editor holds every line of both"), norm(t).right(120));
    fact(QStringLiteral("S-F12 copy (guest)"), uuid.isEmpty() ? QString() : replicaOf(a, uuid));
    quit(a);
}

// ================================================================ X-18 the window as it was left (265), the binder beside a toolbar (266) (rc8)
// On the tablet, maximized, with the pointer from outside the program (rc8 began it in KWin's session on Linux): View > Profiles >
// Shelin's, the inspector's edge moved with the pointer, closed and started again: the
// panes are as wide as they were left. Labels at the binder's right side: the binder shows no horizontal scroll bar, also after a
// restart and with the window made smaller and maximized again.
void caseX18()
{
    FakeInput in;
    QString why;
    if (!in.open(&why)) {
        check(false, QStringLiteral("the app's test input can be used"), why);
        return;
    }
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    Fleet::setLiveSync(a, false);
    auto startHere = [&] { return start(f, a, QString()); };
    auto widths = [&] {
        return QList<int>{geoOf(a, QStringLiteral("binderFrame")).r.width(), geoOf(a, QStringLiteral("editorFrame")).r.width(),
                          geoOf(a, QStringLiteral("inspectorFrame")).r.width()};
    };
    auto text = [](const QList<int> &l) {
        QStringList t;
        for (int x : l)
            t << QString::number(x);
        return t.join(QLatin1Char('/'));
    };
    auto same = [](const QList<int> &x, const QList<int> &y) {
        if (x.size() != y.size())
            return false;
        for (int i = 0; i < x.size(); ++i)
            if (qAbs(x[i] - y[i]) > 3)
                return false;
        return true;
    };
    auto answerBoxes = [&](int ms) {
        QStringList seen;
        waitFor([&] {
            const QJsonObject b = op(a, "msgbox");
            if (ok(b)) {
                QString go;
                for (const QJsonValue &v : b.value(QStringLiteral("buttons")).toArray())
                    if (go.isEmpty() && v.toString() != QLatin1String("Cancel") && v.toString() != QLatin1String("No"))
                        go = v.toString();
                seen << b.value(QStringLiteral("text")).toString().left(160) + QStringLiteral(" [") + go + QLatin1Char(']');
                op(a, "msgbox", {{"button", go}});
            }
            return false;
        }, ms);
        if (!seen.isEmpty())
            note(QStringLiteral("(questions answered: %1)").arg(seen.join(QLatin1String(" | "))));
    };
    if (!startHere())
        return;
    op(a, "window", {{"state", "maximized"}});
    waitFor([&] { return op(a, "window").value(QStringLiteral("max")).toBool(); }, 8000);
    settle(1200);

    step(QStringLiteral("View > Profiles > Shelin's"));
    check(ok(op(a, "menuEntry", {{"name", "profileMenu"}, {"text", "Shelin's"}})), QStringLiteral("View > Profiles offers Shelin's"));
    answerBoxes(4000);
    settle(1500);
    QPointF offset;
    check(calibrate(in, a, &offset), QStringLiteral("the pointer reaches the window"));
    auto screen = [&](const QPoint &p) { return QPointF(p) + offset; };
    const QList<int> withProfile = widths();
    grabOn(a, QStringLiteral("profile"));

    step(QStringLiteral("the inspector's edge 90 px to the left, with the pointer"));
    {
        const Geo ef = geoOf(a, QStringLiteral("editorFrame")), inf = geoOf(a, QStringLiteral("inspectorFrame"));
        const QPoint handle((ef.r.right() + inf.r.left()) / 2 + 1, inf.r.center().y());
        in.moveTo(screen(handle).x(), screen(handle).y());
        settle(200);
        in.button(0x110, true);
        for (int i = 1; i <= 10; ++i) {
            in.moveTo(screen(handle).x() - 9 * i, screen(handle).y());
            settle(40);
        }
        in.button(0x110, false);
        settle(800);
    }
    const QList<int> left = widths();
    check(left.value(2) >= withProfile.value(2) + 60, QStringLiteral("the inspector is wider by the move"), text(withProfile) + QStringLiteral(" -> ") + text(left));

    step(QStringLiteral("closed and started again (265)"));
    check(quit(a), QStringLiteral("the program closes"));
    if (!startHere())
        return;
    waitFor([&] { return op(a, "window").value(QStringLiteral("max")).toBool(); }, 8000);
    settle(2500);
    const QList<int> again = widths();
    check(op(a, "window").value(QStringLiteral("max")).toBool(), QStringLiteral("the window opens maximized, as it was left"));
    check(same(left, again), QStringLiteral("item 265: the panes are as wide as they were left (binder/editor/inspector)"), text(left) + QStringLiteral(" -> ") + text(again));
    grabOn(a, QStringLiteral("again"));

    step(QStringLiteral("Labels at the binder's right side (266)"));
    if (!calibrate(in, a, &offset))
        return;
    if (!op(a, "action", {{"name", "showBarLabels"}}).value(QStringLiteral("checked")).toBool())
        trigger(a, QStringLiteral("showBarLabels"));
    settle(600);
    {
        op(a, "window", {{"state", "normal"}});
        settle(1500);
        const QJsonObject sb = op(a, "scrollbars", {{"name", "qb::BinderTree"}});
        note(QStringLiteral("(before Labels is placed, the window not maximized: window %1 wide, binder frame %2, its list %3, scroll bar %4)")
                 .arg(op(a, "window").value(QStringLiteral("w")).toInt()).arg(geoOf(a, QStringLiteral("binderFrame")).r.width())
                 .arg(sb.value(QStringLiteral("ww")).toInt()).arg(sb.value(QStringLiteral("h")).toBool()));
        op(a, "window", {{"state", "maximized"}});
        settle(1500);
        calibrate(in, a, &offset);
    }
    const Geo labels = geoOf(a, QStringLiteral("labelsBar")), bf = geoOf(a, QStringLiteral("binderFrame"));
    const QJsonObject before = op(a, "scrollbars", {{"name", "qb::BinderTree"}});
    {
        const QPoint grip = labels.r.width() >= labels.r.height() ? QPoint(labels.r.x() + 5, labels.r.center().y()) : QPoint(labels.r.center().x(), labels.r.y() + 5);
        const QPoint to(bf.r.right() - 16, bf.r.top() + 260);
        in.moveTo(screen(grip).x(), screen(grip).y());
        settle(200);
        in.button(0x110, true);
        for (int i = 1; i <= 16; ++i) {
            const QPointF p = screen(grip + (to - grip) * i / 16);
            in.moveTo(p.x(), p.y());
            settle(50);
        }
        settle(300);
        in.button(0x110, false);
        settle(1200);
    }
    const Geo placed = geoOf(a, QStringLiteral("labelsBar"));
    check(placed.visible && placed.r.height() > placed.r.width(), QStringLiteral("Labels stands upright beside the binder"), rectText(placed.r));
    auto bars = [&](const QString &when) {
        const QJsonObject sb = op(a, "scrollbars", {{"name", "qb::BinderTree"}});
        note(QStringLiteral("(%1: window %2 wide, binder frame %3, its list %4, its titles %5 px wider, Labels %6)")
                 .arg(when).arg(op(a, "window").value(QStringLiteral("w")).toInt()).arg(geoOf(a, QStringLiteral("binderFrame")).r.width())
                 .arg(sb.value(QStringLiteral("ww")).toInt()).arg(sb.value(QStringLiteral("hmax")).toInt()).arg(rectText(geoOf(a, QStringLiteral("labelsBar")).r)));
        return sb;
    };
    const QJsonObject right = bars(QStringLiteral("right after"));
    check(qAbs(right.value(QStringLiteral("ww")).toInt() - before.value(QStringLiteral("ww")).toInt()) <= 2 && !right.value(QStringLiteral("h")).toBool(),
          QStringLiteral("item 266: the toolbar beside the binder takes no width from its list (the binder gets wider); no horizontal scroll bar"),
          QStringLiteral("list %1 -> %2 px").arg(before.value(QStringLiteral("ww")).toInt()).arg(right.value(QStringLiteral("ww")).toInt()));
    grabOn(a, QStringLiteral("labels-at-binder"));
    op(a, "window", {{"state", "normal"}});
    settle(1500);
    const QJsonObject small1 = bars(QStringLiteral("the window not maximized"));
    op(a, "window", {{"state", "maximized"}});
    settle(1500);
    check(!bars(QStringLiteral("maximized again")).value(QStringLiteral("h")).toBool(), QStringLiteral("item 266: maximized again: no horizontal scroll bar"));
    check(quit(a), QStringLiteral("the program closes"));
    if (!startHere())
        return;
    settle(2500);
    check(!bars(QStringLiteral("after a restart")).value(QStringLiteral("h")).toBool(), QStringLiteral("item 266: after a restart: no horizontal scroll bar"));
    grabOn(a, QStringLiteral("labels-after-restart"));
    op(a, "window", {{"state", "normal"}});
    settle(1500);
    const QJsonObject small2 = bars(QStringLiteral("after a restart, the window not maximized"));
    check(small2.value(QStringLiteral("h")).toBool() == small1.value(QStringLiteral("h")).toBool()
              && qAbs(small2.value(QStringLiteral("ww")).toInt() - small1.value(QStringLiteral("ww")).toInt()) <= 2,
          QStringLiteral("item 266: the smaller window shows the binder the same before and after a restart (a scroll bar only for titles wider than the list)"),
          QStringLiteral("%1 px %2 / %3 px %4").arg(small1.value(QStringLiteral("ww")).toInt()).arg(small1.value(QStringLiteral("h")).toBool())
              .arg(small2.value(QStringLiteral("ww")).toInt()).arg(small2.value(QStringLiteral("h")).toBool()));
    in.close();
    check(quit(a), QStringLiteral("the program closes"));
}

// ================================================================ S-F14 Live Sync online at quillbinder.net while Read Aloud reads (rc8, item 232)
// The real program with the real parts: the internet library (QB_WAN_LIB, from a released AppImage: tools/get-wan-lib.sh), the voice
// engine (QB_VOICE_ENGINE_LIB) and Pocket TTS's English voice (QB_CS_POCKET_DIR, its files as the catalog names them). Sync over the
// internet on through the official server, a shared project, Read Aloud reads a long chapter for three minutes: Live Sync stays
// connected the whole time (no "The connection to the Live Sync service was lost", the button "Up to date", the text not read-only),
// and what is typed afterwards is saved through Live Sync. Then the same once more after the program was closed with "Keep hosting"
// on (the hosting went on in the service process, the program takes it back at its start).
namespace {

QString lostNote(Dev &d)
{
    for (const QJsonValue &v : op(d, "texts", {{"in", "qb::MainWindow"}}).value(QStringLiteral("texts")).toArray()) {
        const QString t = v.toObject().value(QStringLiteral("text")).toString();
        if (t.contains(QLatin1String("connection to the Live Sync service was lost"), Qt::CaseInsensitive))
            return t;
    }
    return QString();
}

// Read Aloud reads for `seconds`; every 5 s Live Sync is looked at; the first thing that went wrong is returned ("" when all held)
QString readWhileOnline(Dev &d, int seconds, int *checks, int *reading)
{
    showOn(d, QStringLiteral("Chapter One"));
    op(d, "focusEditor");
    op(d, "key", {{"keys", "Ctrl+Home"}});
    trigger(d, QStringLiteral("readAloudPlay"));
    // (the first Play loads the engines in a work thread and goes on by itself; a window that opens instead says why)
    const bool began = waitFor([&] {
        if (hasWindow(d, QStringLiteral("qb::OptionsDialog")))
            return true;
        return op(d, "action", {{"name", "readAloudStop"}}).value(QStringLiteral("enabled")).toBool();
    }, 90000);
    if (hasWindow(d, QStringLiteral("qb::OptionsDialog"))) {
        grabOn(d, QStringLiteral("play-opened-options"), QStringLiteral("qb::OptionsDialog"));
        op(d, "close", {{"in", "qb::OptionsDialog"}});
        return QStringLiteral("Play opened File > Options instead of reading (the engine or the voice is not there)");
    }
    if (!began)
        note(QStringLiteral("(the reading did not begin within 90 s; the Read Aloud button: %1)").arg(propOf(d, QStringLiteral("readAloudPlay"), "toolTip")));
    QString wrong;
    QElapsedTimer t;
    t.start();
    *checks = *reading = 0;
    while (t.elapsed() < seconds * 1000 && wrong.isEmpty()) {
        waitFor([] { return false; }, 5000);
        ++*checks;
        *reading += op(d, "action", {{"name", "readAloudStop"}}).value(QStringLiteral("enabled")).toBool();
        const QString lost = lostNote(d), button = buttonText(d);
        bool ro = false;
        editorText(d, &ro);
        if (!lost.isEmpty())
            wrong = QStringLiteral("after %1 s: %2").arg(t.elapsed() / 1000).arg(lost);
        else if (!upToDate(button) && button != QLatin1String("Sending changes..."))
            wrong = QStringLiteral("after %1 s the Live Sync button says \"%2\" (%3)").arg(t.elapsed() / 1000).arg(button, buttonTip(d));
        else if (ro)
            wrong = QStringLiteral("after %1 s the text is read-only").arg(t.elapsed() / 1000);
    }
    trigger(d, QStringLiteral("readAloudStop"));
    return wrong;
}

} // namespace

void caseSF14()
{
    const QString pocket = qEnvironmentVariable("QB_CS_POCKET_DIR");
    if (qEnvironmentVariableIsEmpty("QB_WAN_LIB") || qEnvironmentVariableIsEmpty("QB_VOICE_ENGINE_LIB") || !QFileInfo::exists(pocket + QStringLiteral("/model.safetensors"))) {
        std::printf("SKIP  [internet, voice] needs QB_WAN_LIB, QB_VOICE_ENGINE_LIB and QB_CS_POCKET_DIR (the real parts)\n");
        return;
    }
    // the AI engine of the build (Read Aloud loads it first, also for the small voices)
    const QString qbai = ctx().buildDir + QLatin1String(plat::isWindows ? "/qbai/qbai.dll" : "/qbai/libqbai.so.1");   // (Windows 0.106.0)
    if (qEnvironmentVariableIsEmpty("QB_AI_ENGINE_LIB") && QFileInfo::exists(qbai))
        qputenv("QB_AI_ENGINE_LIB", qbai.toUtf8());
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    a.switches = false;
    {
        // Read Aloud: Pocket TTS, English, as Options > Read Aloud leaves it; the voice installed as the program installs it
        QSettings st(confFile(a), QSettings::IniFormat);
        st.setValue(QStringLiteral("readaloud/engine"), QStringLiteral("pocket"));
        st.setValue(QStringLiteral("readaloud/language"), QStringLiteral("en"));
        st.setValue(QStringLiteral("readaloud/voice"), QStringLiteral("female1"));
        st.setValue(QStringLiteral("readaloud/settingsOpened"), true);
        st.sync();
        const QString dir = a.data + QStringLiteral("/Quillbinder/ai-models/pocket-en");
        check(copyTree(pocket, dir) && writeText(dir + QStringLiteral("/.checked"), QByteArray()), QStringLiteral("Pocket TTS's English voice is installed"));
    }
    if (plat::isAndroid) {
        // (Android 0.109.0) the AI engine and the voice engine are packages on the tablet, in the app's own folder, which every
        // program of the app shares: installed from their packages here (the app carries them; the script puts them on the
        // tablet for this case); without them Play opens File > Options
        QStringList log, found;
        QString err;
        bool restart = false, all = true;
        const QDir engines(ctx().buildDir + QStringLiteral("/addons-dist/engines"));
        for (const QString &kind : {QStringLiteral("ai-engine-android-*.qbpkg"), QStringLiteral("voice-engine-android-*.qbpkg")}) {
            const QStringList l = engines.entryList({kind}, QDir::Files, QDir::Name);
            all = all && !l.isEmpty() && addons::install(engines.filePath(l.first()), &log, &err, &restart);
            found << l;
        }
        check(all, QStringLiteral("(the AI engine and the voice engine are installed on the tablet)"), found.join(QLatin1String(", ")) + QLatin1Char(' ') + err);
    }
    if (!f.identities())
        return;
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Reading Novel"));
    writeText(m.folder + QStringLiteral("/content/") + m.ch1 + QStringLiteral("/text.md"), wordsText(ctx().seed, 2500).toUtf8());
    if (!start(f, a, m.file))
        return;
    QString state;
    check(internetOn(a, &state), QStringLiteral("item 232: sync over the internet is on through the official server"), state);
    fact(QStringLiteral("S-F14 internet state"), state);
    check(trigger(a, QStringLiteral("lsShareProject")) && waitFor([&] { return upToDate(buttonText(a)); }, 30000), QStringLiteral("the project is shared"),
          buttonText(a));
    op(a, "close", {{"in", "hostedDialog"}});

    step(QStringLiteral("Read Aloud reads for three minutes while Live Sync is online"));
    int checks = 0, reading = 0;
    QString wrong = readWhileOnline(a, 180, &checks, &reading);
    fact(QStringLiteral("S-F14 reading"), QStringLiteral("%1 looks, reading at %2").arg(checks).arg(reading));
    check(reading >= checks / 2, QStringLiteral("Read Aloud reads (the voice engine and Pocket TTS)"), QStringLiteral("%1 of %2 looks").arg(reading).arg(checks));
    check(wrong.isEmpty(), QStringLiteral("item 232: Live Sync stays connected while Read Aloud reads (in the program)"), wrong);
    grabOn(a, QStringLiteral("reading"));
    op(a, "focusEditor");
    typeOn(a, QStringLiteral(" Typed after the reading."), 90);
    waitTyped(a, 20000);
    check(waitFor([&] { return rawDoc(m.folder, m.ch1).contains(norm(QStringLiteral("Typed after the reading."))) && upToDate(buttonText(a)); }, 30000),
          QStringLiteral("... and what is typed afterwards is saved through it"), buttonText(a));

    // (Android 0.106.0) an app leaves no program behind on Android: "Keep hosting" is not offered there, and File > Quit with the
    // hosting on ends at once, without a word about a background program
    step(QStringLiteral("Android: no Keep hosting; the program quits at once while it hosts"));
    trigger(a, QStringLiteral("options"));
    waitWindow(a, QStringLiteral("qb::OptionsDialog"));
    op(a, "pick", {{"name", "optionPages"}, {"text", "Live Sync"}});
    settle(500);
    check(!op(a, "find", {{"name", "liveSyncKeep"}}).value(QStringLiteral("visible")).toBool(), QStringLiteral("Android: Keep hosting is not offered"));
    op(a, "close", {{"in", "qb::OptionsDialog"}});
    QElapsedTimer quitClock;
    quitClock.start();
    check(quit(a) && quitClock.elapsed() < 10000, QStringLiteral("the program quits at once while it hosts (%1 ms)").arg(quitClock.elapsed()));
    return;
    step(QStringLiteral("Keep hosting on, the program closed and started again: the same once more"));
    trigger(a, QStringLiteral("options"));
    waitWindow(a, QStringLiteral("qb::OptionsDialog"));
    op(a, "pick", {{"name", "optionPages"}, {"text", "Live Sync"}});
    settle(500);
    if (!op(a, "find", {{"name", "liveSyncKeep"}}).value(QStringLiteral("checked")).toBool())
        click(a, QStringLiteral("liveSyncKeep"));
    if (!op(a, "find", {{"name", "liveSyncWanKeep"}}).value(QStringLiteral("checked")).toBool())
        click(a, QStringLiteral("liveSyncWanKeep"));
    settle(500);
    op(a, "close", {{"in", "qb::OptionsDialog"}});
    check(quit(a), QStringLiteral("the program closes (the hosting goes on in the service process)"));
    check(waitFor([&] { return !serviceProcessesOf(a).isEmpty(); }, 20000), QStringLiteral("the service process hosts on"));
    if (!start(f, a, m.file))
        return;
    check(waitFor([&] { return upToDate(buttonText(a)); }, 60000), QStringLiteral("the program takes the hosting back"), buttonText(a));
    wrong = readWhileOnline(a, 90, &checks, &reading);
    check(wrong.isEmpty(), QStringLiteral("item 232: Live Sync stays connected while Read Aloud reads (after the hosting came back)"), wrong);
    // the service process of Keep hosting is ended by the next close: Keep hosting off again
    trigger(a, QStringLiteral("options"));
    waitWindow(a, QStringLiteral("qb::OptionsDialog"));
    op(a, "pick", {{"name", "optionPages"}, {"text", "Live Sync"}});
    settle(500);
    if (op(a, "find", {{"name", "liveSyncKeep"}}).value(QStringLiteral("checked")).toBool())
        click(a, QStringLiteral("liveSyncKeep"));
    op(a, "close", {{"in", "qb::OptionsDialog"}});
    quit(a);
    for (qint64 pid : serviceProcessesOf(a))
        plat::killHard(pid);
}

// ================================================================ S-F15 the released AppImage: Live Sync online while Read Aloud reads (rc8, item 232)
// S-F14 again, but the program and its Live Sync service are the ones a writer has: a released AppImage (QB_CS_APPIMAGE; tools/
// get-wan-lib.sh keeps one, with QB_GET_VOICE=1 also the release's engine packages and Pocket TTS's English voice), started from its
// file through the AppImage's runtime (mounted with FUSE where the machine allows it, else unpacked: APPIMAGE_EXTRACT_AND_RUN;
// QB_CS_APPIMAGE_EXTRACT=1 forces that), the First Start window answered with OK (it puts the AppImage into ~/Applications and
// installs the AppImage's own parts), Read Aloud's two engine packages of the same release installed with the program's own
// --install (QB_CS_ENGINE_PKGS, a list with ':'), Pocket TTS's English voice as a download leaves it (QB_CS_POCKET_DIR). Live Sync
// turned on in File > Options (on a machine without a key store the program asks: the Quillbinder PIN), sync over the internet
// through the official server, the project shared, Read Aloud reads for three minutes; then once more after Keep hosting and a
// new start. The driver is preloaded: the AppImage's Qt is the same 6.12.1 build as the test machine's, and the driver needs one Qt.
namespace {

const QString kAppPin = QStringLiteral("rv6tm3kq");

// the AppImage can be mounted here: its runtime's --appimage-mount prints the mount point and holds it until it is ended (a machine
// can have /dev/fuse and still refuse the mount, as a service without the right to mount does)
bool fuseUsable(const QString &appImage)
{
    if (qEnvironmentVariableIsSet("QB_CS_APPIMAGE_EXTRACT"))
        return false;
    QProcess p;
    QProcessEnvironment pe = QProcessEnvironment::systemEnvironment();
    pe.remove(QStringLiteral("LD_PRELOAD"));
    p.setProcessEnvironment(pe);
    p.start(appImage, {QStringLiteral("--appimage-mount")});
    if (!p.waitForStarted(10000))
        return false;
    QByteArray out;
    waitFor([&] {
        out += p.readAllStandardOutput();
        return out.startsWith('/') || p.state() == QProcess::NotRunning;
    }, 15000);
    const bool mounted = out.startsWith('/') && p.state() == QProcess::Running;
    p.terminate();
    if (!p.waitForFinished(10000)) {
        p.kill();
        p.waitForFinished(5000);
    }
    return mounted;
}

QProcessEnvironment appEnv(Fleet &f, Dev &d, bool fuse)
{
    QProcessEnvironment pe = QProcessEnvironment::systemEnvironment();
    const QMap<QString, QString> e = f.env(d, true);
    for (auto i = e.begin(); i != e.end(); ++i)
        pe.insert(i.key(), i.value());
    // (the runtime sets these for the program; none of the suites' Live Sync switches: a release build reads none of them anyway)
    for (const char *k : {"APPIMAGE", "APPDIR", "ARGV0", "OWD", "QB_LS_PORT", "QB_LS_NO_DISCOVERY", "QB_LS_PEERS", "QB_LS_BLOCK", "QB_LS_SWITCH_ON"})
        pe.remove(QLatin1String(k));
    pe.insert(QStringLiteral("QB_CS_DRIVER_NAME"), d.drvName);
    pe.insert(QStringLiteral("QB_CS_DRIVER_SERVICE_NAME"), d.drvName + QStringLiteral("-svc"));
    const QString run = d.home + QStringLiteral("/run");
    QDir().mkpath(run);
    QFile::setPermissions(run, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    pe.insert(QStringLiteral("XDG_RUNTIME_DIR"), run);
    if (!fuse) {
        pe.insert(QStringLiteral("APPIMAGE_EXTRACT_AND_RUN"), QStringLiteral("1"));
        pe.insert(QStringLiteral("NO_CLEANUP"), QStringLiteral("1"));   // (the service runs from the same unpacked folder)
    }
    return pe;
}

// the AppImage started from its file with `args`, as a writer starts it; true once its driver answers
// (372) the first start of a full AppImage installs its add-ons, the engines among them, before its program starts: `waitMs`
bool spawnApp(Fleet &f, Dev &d, const QString &appImage, const QStringList &args, bool fuse, int waitMs = 180000)
{
    if (d.proc) {
        delete d.proc;
        d.proc = nullptr;
    }
    auto *p = new QProcess;
    p->setProcessEnvironment(appEnv(f, d, fuse));
    plat::prepareChild(p);
    p->setProcessChannelMode(QProcess::MergedChannels);
    p->setStandardOutputFile(d.log, QIODevice::Append);
    p->setWorkingDirectory(d.home);
    p->start(appImage, args);
    p->waitForStarted(10000);
    d.proc = p;
    d.pid = plat::pidOf(p);   // (Android 0.106.0: the second process behind the launcher)
    if (!connectDriver(d, waitMs)) {
        check(false, QStringLiteral("%1: the AppImage's program starts and its window can be reached").arg(d.name), readText(d.log).right(600));
        return false;
    }
    return true;
}

// the program's own --install of a package (no window); its output
QString installByHand(Fleet &f, Dev &d, const QString &appImage, const QString &pkg, bool fuse, bool *ok)
{
    QProcess p;
    p.setProcessEnvironment(appEnv(f, d, fuse));
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.setWorkingDirectory(d.home);
    p.start(appImage, {QStringLiteral("--install"), pkg});
    *ok = p.waitForFinished(300000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
    return QString::fromLocal8Bit(p.readAll()).trimmed().right(300);
}

// Live Sync on in File > Options > Live Sync; where the program asks where to keep keys, the Quillbinder PIN (`how` says which)
bool liveSyncOnByHand(Dev &d, QString *how)
{
    trigger(d, QStringLiteral("options"));
    waitWindow(d, QStringLiteral("qb::OptionsDialog"));
    op(d, "pick", {{"name", "optionPages"}, {"text", "Live Sync"}});
    settle(600);
    if (!op(d, "find", {{"name", "liveSyncOn"}}).value(QStringLiteral("checked")).toBool())
        click(d, QStringLiteral("liveSyncOn"));
    *how = QStringLiteral("the system's key store");
    if (waitWindow(d, QStringLiteral("secretPlaceDialog"), 10000)) {
        grabOn(d, QStringLiteral("question"), QStringLiteral("secretPlaceDialog"));
        click(d, QStringLiteral("placePin"), QStringLiteral("secretPlaceDialog"));
        settle(300);
        op(d, "click", {{"text", "OK"}, {"in", "secretPlaceDialog"}});
        *how = QStringLiteral("the Quillbinder PIN (the program asked: no key store here)");
    }
    if (waitFor([&] { return pinWindowOf(d).open; }, 8000)) {
        answerPin(d, kAppPin, pinWindowOf(d).two);
        waitFor([&] { return !pinWindowOf(d).open; }, 20000);
    }
    settle(1500);
    const bool on = op(d, "find", {{"name", "liveSyncOn"}}).value(QStringLiteral("checked")).toBool();
    grabOn(d, QStringLiteral("live-sync-on"), QStringLiteral("qb::OptionsDialog"));
    op(d, "close", {{"in", "qb::OptionsDialog"}});
    settle(600);
    return on;
}

// the device's program processes (not its Live Sync service): an unpacked AppImage's runtime waits for everything started under it, a
// service that hosts on included, so the process the case started is no sign of the program
QList<qint64> programProcessesOf(const Dev &d)
{
    // (Windows 0.106.0: through plat::processes; there the program is quillbinder.exe of the released folder)
    QList<qint64> l;
    for (const plat::ProcessInfo &p : plat::processes()) {
        if (!(plat::isWindows ? p.exe.endsWith(QLatin1String("/quillbinder.exe"), Qt::CaseInsensitive) : p.exe.endsWith(QLatin1String("/usr/bin/quillbinder"))))
            continue;
        if (!p.commandLine.contains(QLatin1String("--live-sync-service")) && p.environment.contains(homeEntry(d), Qt::CaseInsensitive))
            l << p.pid;
    }
    return l;
}

// File > Quit as a writer does it: a question box answered with Close or OK, a PIN window with the PIN (counted in *pins)
bool quitApp(Dev &d, int *pins)
{
    if (!d.proc || d.proc->state() == QProcess::NotRunning)
        return true;
    auto gone = [&] { return d.proc->state() == QProcess::NotRunning || programProcessesOf(d).isEmpty(); };
    // (with Keep hosting the program hands the hosting to a service process; under a Quillbinder PIN that service asks for the PIN in a
    // window of its own: answered as the writer answers it)
    Dev svc;
    svc.name = d.name + QStringLiteral("'s service");
    bool svcPin = false;
    auto serviceAsks = [&] {
        if (!svc.sock || svc.sock->state() != QLocalSocket::ConnectedState) {
            delete svc.sock;
            svc.sock = new QLocalSocket;
            svc.sock->connectToServer(d.drvName + QStringLiteral("-svc"));
            if (!svc.sock->waitForConnected(200))
                return;
        }
        if (pinWindowOf(svc).open) {
            if (!svcPin) {
                ++*pins;
                svcPin = true;
                note(QStringLiteral("%1 asks for the PIN: %2").arg(svc.name, pinWindowOf(svc).title));
                grabOn(svc, QStringLiteral("service-pin"), QStringLiteral("walletDialog"));
                answerPin(svc, kAppPin);
            }
        } else
            svcPin = false;
    };
    trigger(d, QStringLiteral("quit"));
    bool pinShown = false;
    const bool ended = waitFor([&] {
        if (gone())
            return true;
        const QJsonObject b = op(d, "msgbox");
        if (ok(b)) {
            note(QStringLiteral("%1 shows at the close: %2").arg(d.name, b.value(QStringLiteral("text")).toString().left(160)));
            const QJsonArray buttons = b.value(QStringLiteral("buttons")).toArray();
            op(d, "msgbox", {{"button", buttons.contains(QStringLiteral("Close")) ? QStringLiteral("Close") : QStringLiteral("OK")}});
        }
        if (pinWindowOf(d).open) {
            if (!pinShown) {
                ++*pins;
                pinShown = true;
                note(QStringLiteral("%1 asks for the PIN at the close: %2").arg(d.name, pinWindowOf(d).title));
                grabOn(d, QStringLiteral("close-pin"), QStringLiteral("walletDialog"));
                answerPin(d, kAppPin);
            }
        } else
            pinShown = false;
        serviceAsks();
        settle(300);
        return gone();
    }, 240000);
    delete svc.sock;
    svc.sock = nullptr;
    if (!ended) {
        QStringList shown;
        for (const QJsonValue &v : op(d, "windows").value(QStringLiteral("windows")).toArray())
            shown << v.toObject().value(QStringLiteral("name")).toString() + QLatin1Char('/') + v.toObject().value(QStringLiteral("title")).toString();
        note(QStringLiteral("(%1 did not end; its windows: %2)").arg(d.name, shown.join(QLatin1String(", "))));
        grabOn(d, QStringLiteral("not-closed"));
    }
    return ended;
}

QStringList newExtracted(const QDateTime &since)
{
    QStringList l;
    for (const QFileInfo &i : QDir(QDir::tempPath()).entryInfoList({QStringLiteral("appimage_extracted_*")}, QDir::Dirs | QDir::NoDotAndDotDot))
        if (i.birthTime().isValid() ? i.birthTime() >= since : i.lastModified() >= since)
            l << i.absoluteFilePath();
    return l;
}

} // namespace

void caseSF15()
{
    const QString app = qEnvironmentVariable("QB_CS_APPIMAGE");
    const QString pocket = qEnvironmentVariable("QB_CS_POCKET_DIR");
    const QStringList pkgs = qEnvironmentVariable("QB_CS_ENGINE_PKGS").split(QLatin1Char(':'), Qt::SkipEmptyParts);
    if (!QFileInfo(app).isFile() || !QFileInfo::exists(pocket + QStringLiteral("/model.safetensors")) || pkgs.size() < 2) {
        std::printf("SKIP  [internet, voice] needs QB_CS_APPIMAGE, QB_CS_ENGINE_PKGS and QB_CS_POCKET_DIR (a released AppImage and its parts)\n");
        return;
    }
    const QDateTime began = QDateTime::currentDateTime().addSecs(-2);
    Fleet f;
    Dev &a = f.add(QStringLiteral("Desk"));
    a.switches = false;
    a.drvName = QStringLiteral("qbdrv-sf15-%1").arg(QCoreApplication::applicationPid());
    // a writer's computer: no settings of the program yet, the AppImage as downloaded
    QDir(a.config + QStringLiteral("/Quillbinder")).removeRecursively();
    const QString downloaded = a.home + QStringLiteral("/Downloads/") + QFileInfo(app).fileName();
    QDir().mkpath(QFileInfo(downloaded).absolutePath());
    check(QFile::copy(app, downloaded) && QFile::setPermissions(downloaded, QFile(downloaded).permissions() | QFileDevice::ExeOwner | QFileDevice::ExeUser),
          QStringLiteral("the AppImage is downloaded"));
    const bool fuse = fuseUsable(downloaded);
    fact(QStringLiteral("S-F15 AppImage"),
         QStringLiteral("%1, %2").arg(QFileInfo(app).fileName(), fuse ? QStringLiteral("mounted (FUSE)") : QStringLiteral("unpacked (no FUSE mount here)")));

    step(QStringLiteral("the first start of the downloaded AppImage: First Start, OK"));
    if (!spawnApp(f, a, downloaded, {}, fuse, 600000))
        return;
    check(waitWindow(a, QStringLiteral("firstStartDialog"), 120000), QStringLiteral("the First Start window comes"));
    grabOn(a, QStringLiteral("first-start"), QStringLiteral("firstStartDialog"));
    op(a, "click", {{"text", "OK"}, {"in", "firstStartDialog"}});
    check(waitFor([&] { return op(a, "ping").value(QStringLiteral("main")).toBool(); }, 60000), QStringLiteral("the program's window comes"),
          op(a, "ping").value(QStringLiteral("title")).toString());
    settle(3000);
    const QString moved = a.home + QStringLiteral("/Applications/") + QFileInfo(app).fileName();
    const QString appNow = QFileInfo::exists(moved) ? moved : downloaded;
    fact(QStringLiteral("S-F15 the AppImage after the first start"), QDir(a.home).relativeFilePath(appNow));
    int pins = 0, passes = 0;
    check(quitApp(a, &pins), QStringLiteral("the program closes"));

    step(QStringLiteral("Read Aloud's parts: the release's engine packages (--install), Pocket TTS's English voice"));
    for (const QString &pkg : pkgs) {
        bool ok = false;
        const QString out = installByHand(f, a, appNow, pkg, fuse, &ok);
        check(ok, QStringLiteral("%1 is installed with the program's --install").arg(QFileInfo(pkg).fileName()), out);
    }
    {
        QSettings st(confFile(a), QSettings::IniFormat);
        st.setValue(QStringLiteral("readaloud/engine"), QStringLiteral("pocket"));
        st.setValue(QStringLiteral("readaloud/language"), QStringLiteral("en"));
        st.setValue(QStringLiteral("readaloud/voice"), QStringLiteral("female1"));
        st.setValue(QStringLiteral("readaloud/settingsOpened"), true);
        st.sync();
        const QString dir = a.data + QStringLiteral("/Quillbinder/ai-models/pocket-en");
        check(copyTree(pocket, dir) && writeText(dir + QStringLiteral("/.checked"), QByteArray()), QStringLiteral("Pocket TTS's English voice is installed"));
    }
    const Made m = makeProject(a.root + QStringLiteral("/projects"), QStringLiteral("Reading Novel"));
    writeText(m.folder + QStringLiteral("/content/") + m.ch1 + QStringLiteral("/text.md"), wordsText(ctx().seed, 2500).toUtf8());

    step(QStringLiteral("the second start with a project; Live Sync on, sync over the internet on, the project shared"));
    if (!spawnApp(f, a, appNow, {m.file}, fuse))
        return;
    const bool up = upAnswering(a, QStringLiteral("Reading Novel"), kAppPin, QByteArray(), &pins, &passes);
    check(up, QStringLiteral("the program shows the project"), op(a, "ping").value(QStringLiteral("title")).toString());
    if (!up)
        return;
    QString how;
    check(liveSyncOnByHand(a, &how), QStringLiteral("Live Sync is on (File > Options > Live Sync)"), how);
    fact(QStringLiteral("S-F15 keys kept in"), how);
    QString state;
    check(internetOn(a, &state), QStringLiteral("item 232: sync over the internet is on through the official server"), state);
    fact(QStringLiteral("S-F15 internet state"), state);
    check(trigger(a, QStringLiteral("lsShareProject")) && waitFor([&] {
              const QJsonObject b = op(a, "msgbox");
              if (ok(b))
                  op(a, "msgbox", {{"button", b.value(QStringLiteral("buttons")).toArray().contains(QStringLiteral("Share")) ? QStringLiteral("Share") : QStringLiteral("OK")}});
              return upToDate(buttonText(a));
          }, 60000),
          QStringLiteral("the project is shared"), buttonText(a) + QStringLiteral(" / ") + buttonTip(a));
    op(a, "close", {{"in", "hostedDialog"}});
    // (the service runs inside the program until Keep hosting needs a process of its own: counted, not checked)
    fact(QStringLiteral("S-F15 service processes while the program hosts"), QString::number(serviceProcessesOf(a).size()));

    step(QStringLiteral("Read Aloud reads for three minutes while Live Sync is online"));
    int checks = 0, reading = 0;
    QString wrong = readWhileOnline(a, 180, &checks, &reading);
    fact(QStringLiteral("S-F15 reading"), QStringLiteral("%1 looks, reading at %2").arg(checks).arg(reading));
    check(reading >= checks / 2, QStringLiteral("Read Aloud reads (the release's voice engine and Pocket TTS)"), QStringLiteral("%1 of %2 looks").arg(reading).arg(checks));
    check(wrong.isEmpty(), QStringLiteral("item 232: Live Sync stays connected while Read Aloud reads (the released AppImage)"), wrong);
    grabOn(a, QStringLiteral("reading"));
    op(a, "focusEditor");
    typeOn(a, QStringLiteral(" Typed after the reading."), 90);
    waitTyped(a, 20000);
    check(waitFor([&] { return rawDoc(m.folder, m.ch1).contains(norm(QStringLiteral("Typed after the reading."))) && upToDate(buttonText(a)); }, 30000),
          QStringLiteral("... and what is typed afterwards is saved through it"), buttonText(a));

    step(QStringLiteral("Keep hosting on, the program closed and started again: the same once more"));
    trigger(a, QStringLiteral("options"));
    waitWindow(a, QStringLiteral("qb::OptionsDialog"));
    op(a, "pick", {{"name", "optionPages"}, {"text", "Live Sync"}});
    settle(500);
    if (!op(a, "find", {{"name", "liveSyncKeep"}}).value(QStringLiteral("checked")).toBool())
        click(a, QStringLiteral("liveSyncKeep"));
    if (!op(a, "find", {{"name", "liveSyncWanKeep"}}).value(QStringLiteral("checked")).toBool())
        click(a, QStringLiteral("liveSyncWanKeep"));
    settle(500);
    op(a, "close", {{"in", "qb::OptionsDialog"}});
    const bool closed = quitApp(a, &pins);
    check(closed, QStringLiteral("the program closes (the hosting goes on in the service process)"));
    check(waitFor([&] { return !serviceProcessesOf(a).isEmpty(); }, 20000), QStringLiteral("the service process hosts on"));
    if (!closed) {
        // (a program that is still there would take the next start's project itself)
        for (qint64 pid : serviceProcessesOf(a))
            plat::killHard(pid);
        return;
    }
    if (spawnApp(f, a, appNow, {m.file}, fuse) && upAnswering(a, QStringLiteral("Reading Novel"), kAppPin, QByteArray(), &pins, &passes)) {
        check(waitFor([&] { return upToDate(buttonText(a)); }, 60000), QStringLiteral("the program takes the hosting back"), buttonText(a));
        wrong = readWhileOnline(a, 90, &checks, &reading);
        check(wrong.isEmpty(), QStringLiteral("item 232: Live Sync stays connected while Read Aloud reads (after the hosting came back)"), wrong);
        trigger(a, QStringLiteral("options"));
        waitWindow(a, QStringLiteral("qb::OptionsDialog"));
        op(a, "pick", {{"name", "optionPages"}, {"text", "Live Sync"}});
        settle(500);
        if (op(a, "find", {{"name", "liveSyncKeep"}}).value(QStringLiteral("checked")).toBool())
            click(a, QStringLiteral("liveSyncKeep"));
        op(a, "close", {{"in", "qb::OptionsDialog"}});
    } else
        check(false, QStringLiteral("the AppImage's program starts again with the project"));
    fact(QStringLiteral("S-F15 PIN windows at the starts and closes"), QString::number(pins));
    quitApp(a, &pins);
    for (qint64 pid : serviceProcessesOf(a))
        plat::killHard(pid);
    for (const QString &dir : newExtracted(began))
        QDir(dir).removeRecursively();
}


} // namespace cs
