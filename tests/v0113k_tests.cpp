// 0.113.0: a key for every project, and a key for every device (core/crypto/ProjectKeys.h). Several devices are several runs of this program, each
// with a data folder and a key store of its own ("--device"), which share a project's folder as a sync program or a USB stick would.
//   ./qb_v0113k_tests /tmp/shots       (QB_V0113K_PART=keys|words|access|tamper|backup|renew|large|unfinished|again: one part)
// Exit code = number of failed checks.
#include "test_program.h"

#include "core/Backup.h"
#include "core/BinderItem.h"
#include "core/BinderModel.h"
#include "core/DocumentStore.h"
#include "core/PathSafety.h"
#include "core/Project.h"
#include "core/SafeSave.h"
#include "core/Zip.h"
#include "core/crypto/KeyFolder.h"
#include "core/crypto/KeyStore.h"
#include "core/crypto/OpenPgp.h"
#include "core/crypto/Passphrase.h"
#include "core/crypto/ProjectCrypto.h"
#include "core/crypto/ProjectKeys.h"
#include "core/crypto/Vault.h"
#include "qbtest_child.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QProcess>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextDocument>
#include <QThread>
#include <QTimer>
#include <cstdio>

using namespace qb;
using namespace qb::crypto;
namespace pk = qb::crypto::projectkeys;

static int failures = 0;
static void check(bool ok, const QString &what, const QString &detail = QString())
{
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) {
        ++failures;
        if (!detail.isEmpty())
            std::printf("      %s\n", qPrintable(detail.left(2000)));
    }
    std::fflush(stdout);
}

static QByteArray readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static bool writeAll(const QString &path, const QByteArray &data)
{
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(data) == data.size();
}

static QString projectFileIn(const QString &folder) { return QDir(folder).filePath(QDir(folder).entryList({QStringLiteral("*.qbx")}, QDir::Files).value(0)); }

// ---------------------------------------------------------------- one device: a command, its answer as JSON

static QJsonObject toJson(const pk::Files &files)
{
    QJsonObject o;
    for (auto it = files.begin(); it != files.end(); ++it)
        o.insert(it.key(), it.value().isNull() ? QJsonValue() : QJsonValue(QString::fromUtf8(it.value())));
    return o;
}

static QJsonObject cardJson(const ServerKey &c)
{
    return {{QStringLiteral("device"), c.device}, {QStringLiteral("name"), c.name}, {QStringLiteral("fingerprint"), c.fingerprint}, {QStringLiteral("publicKey"), QString::fromLatin1(c.publicKey)}};
}

static ServerKey cardOf(const QJsonObject &o)
{
    ServerKey k;
    k.device = o.value(QStringLiteral("device")).toString();
    k.name = o.value(QStringLiteral("name")).toString();
    k.fingerprint = o.value(QStringLiteral("fingerprint")).toString();
    k.publicKey = o.value(QStringLiteral("publicKey")).toString().toLatin1();
    return k;
}

static pk::Right rightOf(const QString &w)
{
    for (pk::Right r : {pk::Right::Reader, pk::Right::LetsIn, pk::Right::Own, pk::Right::Server})
        if (pk::rightWord(r) == w)
            return r;
    return pk::Right::None;
}

static BinderItem *firstText(Project *p)
{
    return p->draft()->children.isEmpty() ? nullptr : p->draft()->children.last();
}

static QJsonObject command(const QStringList &a)
{
    const QString cmd = a.value(0), folder = a.value(1);
    const QString me = qEnvironmentVariable("QB_TEST_DEVICE_NAME");
    pk::setOwnCard(QStringLiteral("dev-") + me, me, {});
    QJsonObject o;
    QString error;
    const auto put = [&](const char *k, const QJsonValue &v) { o.insert(QLatin1String(k), v); };
    const auto infoOf = [&](const QString &f) {
        const pk::Info i = pk::read(f);
        QJsonObject d;
        for (const pk::Device &x : i.devices)
            d.insert(x.card.name, pk::rightWord(x.right));
        put("infoOk", i.ok);
        put("devices", d);
        put("here", pk::rightWord(i.here));
        put("sheet", i.sheet);
        put("current", i.current);
        put("removed", QJsonArray::fromStringList(i.removed));
    };
    if (cmd == QLatin1String("new")) { // <parent> <title> <text> : a project, not encrypted
        std::unique_ptr<Project> p = Project::create(folder, a.value(2), &error);
        if (p) {
            BinderItem *t = p->model()->createItem(p->draft(), -1, ItemType::Text, QStringLiteral("Chapter"));
            QTextCursor(p->docs()->text(t->id)).insertText(a.value(3));
            p->save(&error);
            put("folder", p->folderPath());
            put("id", backup::projectId(p.get()));
        }
    } else if (cmd == QLatin1String("card")) {
        QElapsedTimer t;
        t.start();
        put("ok", pk::readyDeviceKey(&error));
        put("took", t.elapsed());
        put("card", cardJson(pk::ownCard()));
    } else if (cmd == QLatin1String("twice")) { // the key is needed a second time while the key store of the first call takes its time
        qputenv("QB_TEST_KEYSTORE_TAKES_MS", "700");
        bool second = false, busy = false;
        QString why;
        qint64 took = -1;
        QTimer::singleShot(200, [&] {
            QElapsedTimer t;
            t.start();
            busy = pk::deviceKeyBusy();
            second = pk::readyDeviceKey(&why);
            took = t.elapsed();
        });
        put("ok", pk::readyDeviceKey(&error));
        put("busy", busy);
        put("second", second);
        put("why", why);
        put("took", took);
        put("after", !pk::deviceKeyBusy() && pk::readyDeviceKey());
        put("key", pk::deviceKey().fingerprint);
    } else if (cmd == QLatin1String("hold")) { // <ms>: this program makes the key, and takes that long
        QDir().mkpath(KeyRing::deviceDir());
        QLockFile turn(KeyRing::deviceDir() + QStringLiteral("/device-key.lock"));
        put("ok", turn.tryLock(1000));
        std::printf("holds\n");
        std::fflush(stdout);
        QThread::msleep(a.value(1).toULong());
    } else if (cmd == QLatin1String("encrypt")) { // <folder> <name>
        const pk::Created c = pk::create(QStringLiteral("K7T2M"), QStringLiteral("My Novel"));
        error = c.error;
        const bool ok = c.ok && pk::writeFiles(folder, c.files, &error) && encryptFolder(folder, c.recipients, {}, &error, c.set);
        put("ok", ok);
        put("words", c.words);
        put("sheet", c.sheet);
        put("set", c.set);
        put("files", c.files.size());
        infoOf(folder);
    } else if (cmd == QLatin1String("open")) { // <folder> [text to add]
        QString why;
        const Access acc = accessFor(folder, nullptr, &why);
        put("access", int(acc));
        put("why", why);
        put("words", accessText(acc, folder));
        if (acc == Access::Ready || acc == Access::Plain) {
            put("settled", pk::isSettled(folder));
            if (settingsOf(folder).converting == QLatin1String("renew") || !pk::isSettled(folder))
                put("finished", finishConversion(folder, {}, &error));
            std::unique_ptr<Project> p = Project::open(projectFileIn(folder), &error);
            if (p) {
                BinderItem *t = firstText(p.get());
                QTextDocument *doc = t ? p->docs()->text(t->id) : nullptr;
                if (doc && a.size() > 2) {
                    QTextCursor c(doc);
                    c.movePosition(QTextCursor::End);
                    c.insertText(a.value(2));
                    p->save(&error);
                }
                put("text", doc ? doc->toPlainText() : QString());
            }
        }
        infoOf(folder);
    } else if (cmd == QLatin1String("letin")) { // <folder> <card> <right>
        const pk::Files f = pk::letIn(folder, cardOf(QJsonDocument::fromJson(a.value(2).toUtf8()).object()), rightOf(a.value(3)), &error);
        put("ok", !f.isEmpty() && (a.value(4) == QLatin1String("dry") || pk::writeFiles(folder, f, &error)));
        put("files", toJson(f));
        put("me", pk::deviceKey().fingerprint);
    } else if (cmd == QLatin1String("accept")) { // <folder> <fingerprint of the one that let it in>
        const QString rel = pk::deviceFileName(pk::deviceKey().fingerprint);
        put("ok", pk::accept(readAll(folder + QLatin1Char('/') + rel), pk::projectFileOf(folder), a.value(2), QStringLiteral("My Novel"), &error));
    } else if (cmd == QLatin1String("words")) { // <folder> <words>
        const pk::Opened w = pk::openWithWords(folder, a.value(2), QStringLiteral("My Novel"));
        error = w.error;
        put("ok", w.ok && pk::writeFiles(folder, w.files, &error));
        put("wrong", w.wrongWords);
        put("test", pk::wordsOpen(pk::projectFileOf(folder), a.value(2)));
    } else if (cmd == QLatin1String("takeaway") || cmd == QLatin1String("newwords")) { // <folder> [fingerprint] [stop after n files]
        const pk::Changed c = cmd == QLatin1String("takeaway") ? pk::takeAway(folder, {a.value(2)}, &error) : pk::newWords(folder, &error);
        put("changed", c.ok);
        put("words", c.words);
        put("sheet", c.sheet);
        const QString stop = a.value(3); // "nothing": killed before the files, "files": after them and before the marker
        bool ok = c.ok && stop != QLatin1String("nothing");
        if (ok && stop == QLatin1String("files")) {
            ok = pk::writeFiles(folder, c.files, &error);
        } else if (ok) {
            if (!stop.isEmpty())
                qputenv("QB_TEST_CONVERT_STOP", stop.toUtf8());
            ok = changeKeys(folder, c.recipients, c.files, {}, &error);
        }
        put("ok", ok);
        infoOf(folder);
    } else if (cmd == QLatin1String("kept")) {
        QJsonArray l;
        for (const pk::Kept &k : pk::kept())
            l.append(QJsonObject{{QStringLiteral("title"), k.title}, {QStringLiteral("sheet"), k.sheet}, {QStringLiteral("right"), pk::rightWord(k.right)}, {QStringLiteral("tested"), k.tested}});
        put("kept", l);
    } else if (cmd == QLatin1String("backup")) { // <folder> <into>
        const Access acc = accessFor(folder);
        std::unique_ptr<Project> p = Project::open(projectFileIn(folder), &error);
        put("access", int(acc));
        QString path;
        put("ok", p && backup::backupProject(p.get(), a.value(2), 0, &path, &error));
        put("path", path);
    } else if (cmd == QLatin1String("restore")) { // <zip> <into> [words]
        const backup::Locked l = backup::lockedBackup(folder);
        put("locked", l.is);
        put("sheet", l.sheet);
        put("id", l.id);
        put("has", pk::openForKeyIds(l.keyIds));
        QString file;
        Error kind = Error::None;
        const QString dest = backup::restore(folder, a.value(2), &file, &error, &kind, a.value(3));
        put("dest", dest);
        put("file", file);
        put("kind", int(kind));
    } else if (cmd == QLatin1String("sum")) { // <folder> <file in it> : the checksum of what the program reads there
        put("access", int(accessFor(folder)));
        const vault::Scope scope(folder);
        QByteArray b;
        put("ok", vault::readFile(folder + QLatin1Char('/') + a.value(2), &b, &error));
        put("sum", QString::fromLatin1(QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex()));
    } else if (cmd == QLatin1String("forgetstore")) { // the key store was emptied
        put("ok", KeyStore::system().remove(KeyStore::passphraseEntry(pk::deviceKey().fingerprint)) == KeyStore::Status::Ok);
    } else {
        error = QStringLiteral("unknown command");
    }
    put("error", error);
    return o;
}

struct Device {
    QString name, home, program;
    QJsonObject card;
    void begin(QProcess &p, const QStringList &args) const
    {
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QStringLiteral("HOME"), home);
        qbtest::setDataHome(env, home + QStringLiteral("/data"));
        env.insert(QStringLiteral("XDG_CONFIG_HOME"), home + QStringLiteral("/config"));
        env.insert(QStringLiteral("QB_TEST_KEYSTORE"), QStringLiteral("file:") + home + QStringLiteral("/store"));
        env.insert(QStringLiteral("QB_TEST_DEVICE_NAME"), name);
        env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C.UTF-8"));
        p.setProcessEnvironment(env);
        p.setProcessChannelMode(QProcess::ForwardedErrorChannel);
        p.start(program, qbtest::selfArgs(QStringList{QStringLiteral("--device")} + args));
    }
    QJsonObject run(const QStringList &args) const
    {
        QProcess p;
        begin(p, args);
        p.waitForFinished(120000);
        const QByteArray out = p.readAllStandardOutput();
        const QJsonObject o = QJsonDocument::fromJson(out.mid(out.lastIndexOf("\n@@") + 3)).object();
        if (o.isEmpty())
            std::printf("      %s %s gave no answer: %s\n", qPrintable(name), qPrintable(args.value(0)), out.right(400).constData());
        return o;
    }
    QString key() const { return card.value(QStringLiteral("fingerprint")).toString(); }
    QString cardText() const { return QString::fromUtf8(QJsonDocument(card).toJson(QJsonDocument::Compact)); }
};

static Device blank(const QString &under, const QString &name)
{
    Device d;
    d.name = name;
    d.home = under + QLatin1Char('/') + name;
    d.program = qbtest::selfProgram();
    QDir().mkpath(d.home + QStringLiteral("/data"));
    QDir().mkpath(d.home + QStringLiteral("/config"));
    return d;
}

static Device device(const QString &under, const QString &name)
{
    Device d = blank(under, name);
    d.card = d.run({QStringLiteral("card"), name}).value(QStringLiteral("card")).toObject();
    return d;
}

static bool is(const QJsonObject &o, const char *key) { return o.value(QLatin1String(key)).toBool(); }
static QString text(const QJsonObject &o, const char *key) { return o.value(QLatin1String(key)).toString(); }
static QString dump(const QJsonObject &o) { return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact)); }
static const QString kReady = QString::number(int(Access::Ready));
static bool access(const QJsonObject &o, Access a) { return o.value(QStringLiteral("access")).toInt(-1) == int(a); }

static QMap<QString, QByteArray> hashes(const QString &folder)
{
    QMap<QString, QByteArray> m;
    QDirIterator it(folder, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        m.insert(QDir(folder).relativeFilePath(path), QCryptographicHash::hash(readAll(path), QCryptographicHash::Sha256));
    }
    return m;
}

static QStringList changedFiles(const QMap<QString, QByteArray> &a, const QMap<QString, QByteArray> &b)
{
    QStringList l;
    for (auto it = b.begin(); it != b.end(); ++it)
        if (a.value(it.key()) != it.value())
            l << it.key();
    for (auto it = a.begin(); it != a.end(); ++it)
        if (!b.contains(it.key()))
            l << QLatin1Char('-') + it.key();
    return l;
}

static bool copyFolder(const QString &from, const QString &to)
{
    QDirIterator it(from, QDir::Files | QDir::Hidden | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next(), target = to + QLatin1Char('/') + QDir(from).relativeFilePath(path);
        QDir().mkpath(QFileInfo(target).absolutePath());
        if (!QFile::copy(path, target))
            return false;
    }
    return true;
}

// a project of `d` with one text, encrypted; *made: the answer (words, sheet, set)
static QString encrypted(const Device &d, const QString &under, const QString &title, const QString &words, QJsonObject *made)
{
    QDir().mkpath(under);
    const QString folder = text(d.run({QStringLiteral("new"), under, title, words}), "folder");
    *made = d.run({QStringLiteral("encrypt"), folder, d.name});
    return folder;
}

// ---------------------------------------------------------------- the parts

static void keys(const QString &w)
{
    std::printf("-- the key of a project, the key of a device\n");
    const Device pc = device(w, QStringLiteral("Workstation")), tablet = device(w, QStringLiteral("Tablet"));
    check(pc.key().size() == 40 && tablet.key().size() == 40 && pc.key() != tablet.key(), QStringLiteral("each device makes a key of its own, without a question"));
    check(device(w, QStringLiteral("Workstation")).key() == pc.key(), QStringLiteral("... and has the same one at the next start"));
    QJsonObject a, b;
    const QString one = encrypted(pc, w + QStringLiteral("/shared"), QStringLiteral("One"), QStringLiteral("The first book."), &a);
    const QString two = encrypted(pc, w + QStringLiteral("/shared"), QStringLiteral("Two"), QStringLiteral("The second book."), &b);
    check(is(a, "ok") && is(b, "ok"), QStringLiteral("two projects are encrypted"), dump(a) + dump(b));
    check(text(a, "words").split(QLatin1Char(' ')).size() == 6 && text(a, "words") != text(b, "words") && text(a, "sheet") != text(b, "sheet"),
          QStringLiteral("each has six words and a sheet number of its own"), text(a, "words"));
    const ProjectSettings sa = settingsOf(one), sb = settingsOf(two);
    check(sa.recipients.isComplete() && sa.recipients.writer != sb.recipients.writer && sa.recipients.recovery != sb.recipients.recovery && sa.keySet != sb.keySet && !sa.keySet.isEmpty(),
          QStringLiteral("... a project key, a recovery key and an id of its own"));
    QStringList plain;
    int sealed = 0;
    for (const QString &rel : hashes(one).keys())
        if (vault::isSealedData(readAll(one + QLatin1Char('/') + rel).left(64)))
            ++sealed;
        else if (!vault::isPlainName(rel))
            plain << rel;
    check(plain.isEmpty() && sealed > 3, QStringLiteral("every file of the project is encrypted but the marker and the folder \"keys\""), plain.join(QLatin1Char(' ')));
    bool leak = false;
    for (const QString &rel : hashes(one).keys())
        for (const QString &word : {text(a, "words"), QStringLiteral("The first book"), QStringLiteral("BEGIN PGP PRIVATE KEY BLOCK-----\n\nxVg")})
            leak = leak || readAll(one + QLatin1Char('/') + rel).contains(word.toUtf8());
    for (const QString &rel : hashes(pc.home).keys())
        leak = leak || readAll(pc.home + QLatin1Char('/') + rel).contains(text(a, "words").toUtf8());
    check(!leak, QStringLiteral("the words are in no file, neither in the project nor in the program's own folder"));
    const QJsonObject open = pc.run({QStringLiteral("open"), one});
    check(access(open, Access::Ready) && text(open, "text") == QLatin1String("The first book."), QStringLiteral("a new start of the program opens it without a question"), dump(open));
    const QJsonObject no = tablet.run({QStringLiteral("open"), one});
    check(access(no, Access::NoSecretKey) && text(no, "words").contains(text(a, "sheet")) && text(no, "words").contains(QLatin1String("#K7T2M")),
          QStringLiteral("a device without access is told which sheet it needs"), dump(no));
    // the clock of another device is behind
    const KeyInfo info = [&] {
        KeyRing r;
        r.importKeys(tablet.card.value(QStringLiteral("publicKey")).toString().toLatin1());
        return r.key(tablet.key());
    }();
    check(info.created == QDateTime::fromSecsSinceEpoch(KeyRing::kKeyTime, QTimeZone::UTC), QStringLiteral("the keys carry no date that a device with a slow clock would take for the future"));
}

static void access(const QString &w)
{
    std::printf("-- letting in and taking away\n");
    const Device pc = device(w, QStringLiteral("Workstation")), tablet = device(w, QStringLiteral("Tablet")), editor = device(w, QStringLiteral("Editor")),
                 friendOf = device(w, QStringLiteral("Colleague")), laptop = device(w, QStringLiteral("Laptop"));
    QJsonObject a, b;
    const QString one = encrypted(pc, w + QStringLiteral("/shared"), QStringLiteral("One"), QStringLiteral("The first book."), &a);
    const QString two = encrypted(pc, w + QStringLiteral("/shared"), QStringLiteral("Two"), QStringLiteral("The second book."), &b);
    const auto before = hashes(one);
    const QJsonObject in = pc.run({QStringLiteral("letin"), one, tablet.cardText(), QStringLiteral("own")});
    check(is(in, "ok"), QStringLiteral("the PC lets the tablet in"), dump(in));
    const QString rel = pk::deviceFileName(tablet.key());
    QStringList added = changedFiles(before, hashes(one));
    added.sort();
    check(added == QStringList({QStringLiteral("keys/copy/") + rel.mid(5), rel}), QStringLiteral("that adds the tablet's file (twice) and changes nothing else"), added.join(QLatin1Char(' ')));
    // nobody vouched yet: the tablet does not believe a file that somebody may have put there
    check(access(tablet.run({QStringLiteral("open"), one}), Access::NoSecretKey), QStringLiteral("a file alone opens nothing: the tablet has to know who let it in"));
    check(!is(tablet.run({QStringLiteral("accept"), one, laptop.key()}), "ok"), QStringLiteral("... and it is not taken when another device than the known one made it"));
    const QJsonObject acc = tablet.run({QStringLiteral("accept"), one, pc.key()});
    check(is(acc, "ok"), QStringLiteral("the tablet knows the PC, and takes the access"), dump(acc));
    QJsonObject o = tablet.run({QStringLiteral("open"), one, QStringLiteral(" Written on the tablet.")});
    check(access(o, Access::Ready) && text(o, "text") == QLatin1String("The first book. Written on the tablet."), QStringLiteral("it opens the project and writes in it"), dump(o));
    check(text(pc.run({QStringLiteral("open"), one}), "text").endsWith(QLatin1String("tablet.")), QStringLiteral("... and the PC reads that"));
    check(access(tablet.run({QStringLiteral("open"), two}), Access::NoSecretKey), QStringLiteral("the tablet cannot open the other project"));
    check(text(o, "here") == QLatin1String("own") && o.value(QStringLiteral("devices")).toObject().size() == 2, QStringLiteral("both are in the list, as devices of the owner"), dump(o));

    // somebody else's device
    check(is(pc.run({QStringLiteral("letin"), one, editor.cardText(), QStringLiteral("reader")}), "ok") && is(editor.run({QStringLiteral("accept"), one, pc.key()}), "ok"),
          QStringLiteral("an editor's device gets access"));
    QJsonObject no = editor.run({QStringLiteral("letin"), one, friendOf.cardText(), QStringLiteral("reader")});
    check(!is(no, "ok") && text(no, "error").contains(QLatin1String("may not")), QStringLiteral("it may not let in a colleague"), dump(no));
    no = editor.run({QStringLiteral("takeaway"), one, tablet.key()});
    check(!is(no, "changed") && text(no, "error").contains(QLatin1String("owner")), QStringLiteral("... and may take nobody's access away"), dump(no));
    check(is(pc.run({QStringLiteral("letin"), one, editor.cardText(), QStringLiteral("lets-in")}), "ok") && is(editor.run({QStringLiteral("letin"), one, friendOf.cardText(), QStringLiteral("reader")}), "ok")
              && is(friendOf.run({QStringLiteral("accept"), one, editor.key()}), "ok") && access(friendOf.run({QStringLiteral("open"), one}), Access::Ready),
          QStringLiteral("with the permission it lets the colleague in"));
    no = editor.run({QStringLiteral("letin"), one, laptop.cardText(), QStringLiteral("own")});
    check(!is(no, "ok"), QStringLiteral("... but nobody as one of the owner's own devices"), dump(no));
    check(is(tablet.run({QStringLiteral("letin"), one, laptop.cardText(), QStringLiteral("own")}), "ok") && is(laptop.run({QStringLiteral("accept"), one, tablet.key()}), "ok"),
          QStringLiteral("the tablet, one of the owner's own, lets in the laptop"));

    // the tablet is stolen; whoever has it has a copy of the project as it was
    const QString stolen = w + QStringLiteral("/stolen");
    copyFolder(one, stolen);
    const QJsonObject away = laptop.run({QStringLiteral("takeaway"), one, tablet.key()});
    check(is(away, "ok") && text(away, "current") != text(o, "current"), QStringLiteral("the laptop takes its access away: the project has a new key"), dump(away));
    const QJsonObject left = away.value(QStringLiteral("devices")).toObject();
    check(!left.contains(QStringLiteral("Tablet")) && left.size() == 4 && text(left, "Editor") == QLatin1String("lets-in") && text(left, "Colleague") == QLatin1String("reader"),
          QStringLiteral("the others stay in the list with the rights they had"), dump(left));
    int old = 0;
    const QStringList ids = messageKeyIds(projectFileIn(stolen));
    for (const QString &r : hashes(one).keys())
        for (const QString &id : messageKeyIds(one + QLatin1Char('/') + r))
            if (ids.contains(id) && id != messageKeyIds(projectFileIn(one)).last())
                ++old;
    check(old == 0, QStringLiteral("no file is encrypted to the old key any more"), QString::number(old));
    for (const Device *d : {&pc, &editor, &friendOf, &laptop}) {
        const QJsonObject r = d->run({QStringLiteral("open"), one});
        check(access(r, Access::Ready) && text(r, "text").contains(QLatin1String("first book")), d->name + QStringLiteral(" goes on with the new key by itself"), dump(r));
    }
    pc.run({QStringLiteral("open"), one, QStringLiteral(" A secret after the theft.")});
    o = tablet.run({QStringLiteral("open"), one});
    check(access(o, Access::NoSecretKey) && text(o, "why").contains(QLatin1String("earlier")), QStringLiteral("the tablet cannot open what is written now"), dump(o));
    check(access(tablet.run({QStringLiteral("open"), stolen}), Access::Ready), QStringLiteral("... but still what it had copied before (no program can take that back)"));
    // let in again
    no = editor.run({QStringLiteral("letin"), one, tablet.cardText(), QStringLiteral("reader")});
    check(!is(no, "ok"), QStringLiteral("the editor cannot bring it back"), dump(no));
    check(is(pc.run({QStringLiteral("letin"), one, tablet.cardText(), QStringLiteral("own")}), "ok") && access(tablet.run({QStringLiteral("open"), one}), Access::Ready),
          QStringLiteral("the owner can, and it opens the project again"));
    // the key store of the laptop was emptied
    laptop.run({QStringLiteral("forgetstore")});
    o = laptop.run({QStringLiteral("open"), one});
    check(!access(o, Access::Ready) && !text(o, "why").isEmpty(), QStringLiteral("a device whose key store lost the key says so"), dump(o));
}

static void words(const QString &w)
{
    std::printf("-- the six words\n");
    const Device pc = device(w, QStringLiteral("Workstation")), tablet = device(w, QStringLiteral("Tablet")), third = device(w, QStringLiteral("Third"));
    QJsonObject a, b;
    const QString one = encrypted(pc, w + QStringLiteral("/shared"), QStringLiteral("One"), QStringLiteral("The first book."), &a);
    const QString two = encrypted(pc, w + QStringLiteral("/shared"), QStringLiteral("Two"), QStringLiteral("The second book."), &b);
    QJsonObject o = tablet.run({QStringLiteral("words"), one, text(b, "words")});
    check(!is(o, "ok") && is(o, "wrong"), QStringLiteral("the words of another project do not open it"), dump(o));
    QString typed = QStringLiteral("  ") + text(a, "words").toUpper().replace(QLatin1Char(' '), QStringLiteral("  \n")) + QLatin1Char(' ');
    const auto before = hashes(one);
    o = tablet.run({QStringLiteral("words"), one, typed});
    check(is(o, "ok") && is(o, "test"), QStringLiteral("the right ones do, with capitals and too many spaces"), dump(o));
    check(changedFiles(before, hashes(one)).size() == 2, QStringLiteral("they add the device's file and change nothing else"));
    o = tablet.run({QStringLiteral("open"), one});
    check(access(o, Access::Ready) && text(o, "here") == QLatin1String("own"), QStringLiteral("the device opens it from now on, as one of the owner's"), dump(o));
    check(access(pc.run({QStringLiteral("open"), one}), Access::Ready) && pc.run({QStringLiteral("open"), one}).value(QStringLiteral("devices")).toObject().contains(QStringLiteral("Tablet")),
          QStringLiteral("the PC sees it in the list"));
    QStringList unknown;
    check(pk::normalWords(QStringLiteral(" Abacus  zzzz\nabdomen "), &unknown) == QLatin1String("abacus zzzz abdomen") && unknown == QStringList{QStringLiteral("zzzz")},
          QStringLiteral("a word that is not in the list is named"));

    // one of the two copies is damaged
    const QString file = one + QStringLiteral("/keys/project.json");
    const QByteArray good = readAll(file);
    writeAll(file, good.left(good.size() / 2));
    check(access(pc.run({QStringLiteral("open"), one}), Access::Ready) && is(third.run({QStringLiteral("words"), one, text(a, "words")}), "ok"),
          QStringLiteral("a damaged key file: the second copy opens the project, and takes the words"));
    QDir(one + QStringLiteral("/keys")).removeRecursively();
    o = pc.run({QStringLiteral("open"), one});
    check(access(o, Access::Ready) && text(o, "text") == QLatin1String("The first book."), QStringLiteral("without the whole folder \"keys\" a device that had access still opens it"), dump(o));

    // new words
    QJsonObject c;
    const QString three = encrypted(pc, w + QStringLiteral("/shared"), QStringLiteral("Three"), QStringLiteral("The third book."), &c);
    pc.run({QStringLiteral("letin"), three, tablet.cardText(), QStringLiteral("own")});
    tablet.run({QStringLiteral("accept"), three, pc.key()});
    const QString old = w + QStringLiteral("/old copy");
    copyFolder(three, old);
    const QJsonObject n = pc.run({QStringLiteral("newwords"), three});
    check(is(n, "ok") && text(n, "words") != text(c, "words") && text(n, "sheet") != text(c, "sheet"), QStringLiteral("new recovery words, and a new sheet number"), dump(n));
    check(is(tablet.run({QStringLiteral("words"), old, text(c, "words")}), "test"), QStringLiteral("the old sheet still opens an old copy"));
    check(access(tablet.run({QStringLiteral("open"), three}), Access::Ready), QStringLiteral("the other device goes on without a question"), dump(tablet.run({QStringLiteral("open"), three})));
    const Device fourth = device(w, QStringLiteral("Fourth"));
    check(!is(fourth.run({QStringLiteral("words"), three, text(c, "words")}), "ok") && is(fourth.run({QStringLiteral("words"), three, text(n, "words")}), "ok"),
          QStringLiteral("a new device needs the new words, the old ones open nothing now"));
    const QJsonArray kept = pc.run({QStringLiteral("kept")}).value(QStringLiteral("kept")).toArray();
    check(kept.size() == 3, QStringLiteral("the PC's list has its three projects"), QString::number(kept.size()));
}

static void tamper(const QString &w)
{
    std::printf("-- somebody writes into the project's folder\n");
    const Device pc = device(w, QStringLiteral("Workstation")), tablet = device(w, QStringLiteral("Tablet")), thief = device(w, QStringLiteral("Thief"));
    QJsonObject a, t;
    const QString one = encrypted(pc, w + QStringLiteral("/shared"), QStringLiteral("One"), QStringLiteral("The first book."), &a);
    pc.run({QStringLiteral("letin"), one, tablet.cardText(), QStringLiteral("own")});
    tablet.run({QStringLiteral("accept"), one, pc.key()});
    // the thief's own project: its keys in place of the real ones
    const QString theirs = encrypted(thief, w + QStringLiteral("/theirs"), QStringLiteral("Trap"), QStringLiteral("Bait."), &t);
    const QString copy = w + QStringLiteral("/swapped");
    copyFolder(one, copy);
    QDir(copy + QStringLiteral("/keys")).removeRecursively();
    copyFolder(theirs + QStringLiteral("/keys"), copy + QStringLiteral("/keys"));
    QFile::remove(copy + QStringLiteral("/encryption.json"));
    QFile::copy(theirs + QStringLiteral("/encryption.json"), copy + QStringLiteral("/encryption.json"));
    QJsonObject o = tablet.run({QStringLiteral("open"), copy});
    check(!access(o, Access::Ready), QStringLiteral("the keys of a stranger in place of the project's are not used"), dump(o));
    // ... and when the PC has access to the other project (it was invited there): the project's own file does not belong to that one
    thief.run({QStringLiteral("letin"), theirs, pc.cardText(), QStringLiteral("reader")});
    pc.run({QStringLiteral("accept"), theirs, thief.key()});
    check(access(pc.run({QStringLiteral("open"), theirs}), Access::Ready), QStringLiteral("(the PC has access to the stranger's project)"));
    o = pc.run({QStringLiteral("open"), copy});
    check(access(o, Access::MarkerDamaged), QStringLiteral("... and nothing is opened with the keys of another project that this device has"), dump(o));
    // a device file that the thief signed
    const QString forged = w + QStringLiteral("/forged");
    copyFolder(one, forged);
    const QString rel = pk::deviceFileName(tablet.key());
    QJsonObject f = QJsonDocument::fromJson(readAll(theirs + QLatin1Char('/') + pk::deviceFileName(pc.key()))).object();
    f.insert(QStringLiteral("set"), settingsOf(one).keySet);
    writeAll(forged + QLatin1Char('/') + pk::deviceFileName(pc.key()), QJsonDocument(f).toJson());
    writeAll(forged + QStringLiteral("/keys/copy/") + pk::deviceFileName(pc.key()).mid(5), QJsonDocument(f).toJson());
    o = pc.run({QStringLiteral("open"), forged});
    check(access(o, Access::Ready) && text(o, "text") == QLatin1String("The first book."), QStringLiteral("a forged access file is passed over for what the device kept"), dump(o));
    // the right of the tablet's file is raised by hand
    QByteArray raised = readAll(one + QLatin1Char('/') + rel);
    raised.replace("\"right\": \"own\"", "\"right\": \"reader\"");
    writeAll(forged + QLatin1Char('/') + rel, raised);
    writeAll(forged + QStringLiteral("/keys/copy/") + rel.mid(5), raised);
    o = pc.run({QStringLiteral("open"), forged});
    check(!o.value(QStringLiteral("devices")).toObject().contains(QStringLiteral("Tablet")), QStringLiteral("a file whose right was changed by hand counts for nothing"), dump(o));
    // the words on a new device, with the recovery part of the stranger
    const Device fresh = device(w, QStringLiteral("Fresh"));
    o = fresh.run({QStringLiteral("words"), copy, text(a, "words")});
    check(!is(o, "ok"), QStringLiteral("the words of the real project open nothing where a stranger's keys lie"), dump(o));
    // the project key is exchanged, the recovery key is the real one
    const QString mixed = w + QStringLiteral("/mixed");
    copyFolder(one, mixed);
    for (const char *n : {"/keys/project.json", "/keys/copy/project.json"}) {
        QJsonObject p = QJsonDocument::fromJson(readAll(one + QStringLiteral("/keys/project.json"))).object();
        const QJsonObject q = QJsonDocument::fromJson(readAll(theirs + QStringLiteral("/keys/project.json"))).object();
        for (const char *k : {"current", "message", "sealedBy", "sealer", "signature"})
            p.insert(QLatin1String(k), q.value(QLatin1String(k)));
        writeAll(mixed + QLatin1String(n), QJsonDocument(p).toJson());
    }
    o = fresh.run({QStringLiteral("words"), mixed, text(a, "words")});
    check(!is(o, "ok") && text(o, "error").contains(QLatin1String("changed")), QStringLiteral("right words, but an exchanged project key: refused, and it says why"), dump(o));
    check(access(tablet.run({QStringLiteral("open"), one}), Access::Ready), QStringLiteral("(the real project opens as before)"));
}

static void backups(const QString &w)
{
    std::printf("-- backups\n");
    const Device pc = device(w, QStringLiteral("Workstation")), fresh = device(w, QStringLiteral("Fresh"));
    QJsonObject a;
    const QString one = encrypted(pc, w + QStringLiteral("/shared"), QStringLiteral("One"), QStringLiteral("The first book."), &a);
    const QString into = w + QStringLiteral("/backups"), out = w + QStringLiteral("/restored");
    QDir().mkpath(into);
    QDir().mkpath(out);
    const QJsonObject b = pc.run({QStringLiteral("backup"), one, into});
    const QString zip = text(b, "path");
    check(is(b, "ok") && zip.endsWith(QLatin1String(".zip")), QStringLiteral("a backup is an ordinary ZIP file"), dump(b));
    const ZipReader zr(zip);
    QStringList names = zr.fileNames();
    names.sort();
    check(names == QStringList({QStringLiteral("README.txt"), QStringLiteral("backup.zip.gpg"), QStringLiteral("recovery-key-locked.asc")}),
          QStringLiteral("... with the locked backup, the locked recovery key and a README"), names.join(QLatin1Char(' ')));
    const QString readme = QString::fromUtf8(zr.fileData(QStringLiteral("README.txt")));
    check(readme.contains(text(a, "sheet")) && readme.contains(QLatin1String("#K7T2M")) && !readme.contains(QLatin1String("One")), QStringLiteral("the README names the sheet, not the title"), readme);
    check(readme.contains(QLatin1String("THE PASSWORD IS THE SIX WORDS")) && readme.contains(QLatin1String("\n   word word word word word word\n")) && readme.contains(QLatin1String("In Kleopatra, File > Import...")),
          QStringLiteral("... and says that the six words are the password that Kleopatra or GnuPG asks for"), readme);
    std::printf("%s\n", qPrintable(readme));
    QJsonObject r = pc.run({QStringLiteral("restore"), zip, out});
    check(is(r, "locked") && is(r, "has") && !text(r, "file").isEmpty() && text(r, "error").isEmpty(), QStringLiteral("a device with access restores it without a question"), dump(r));
    check(text(pc.run({QStringLiteral("open"), QFileInfo(text(r, "file")).path()}), "text") == QLatin1String("The first book."), QStringLiteral("... and opens it"));
    r = fresh.run({QStringLiteral("restore"), zip, out});
    check(!is(r, "has") && text(r, "dest").isEmpty() && r.value(QStringLiteral("kind")).toInt() == int(Error::NoSecretKey), QStringLiteral("a new device cannot open it by itself"), dump(r));
    check(text(r, "sheet") == text(a, "sheet") && text(r, "id") == QLatin1String("K7T2M"), QStringLiteral("... but knows which sheet it needs"), dump(r));
    r = fresh.run({QStringLiteral("restore"), zip, out, QStringLiteral("abacus abdomen ability zebra zone zoom")});
    check(text(r, "dest").isEmpty() && r.value(QStringLiteral("kind")).toInt() == int(Error::WrongPassphrase), QStringLiteral("wrong words: nothing is restored"), dump(r));
    r = fresh.run({QStringLiteral("restore"), zip, out, text(a, "words")});
    check(!text(r, "file").isEmpty() && text(r, "error").isEmpty(), QStringLiteral("one backup and its sheet are enough"), dump(r));
    const QJsonObject o = fresh.run({QStringLiteral("open"), QFileInfo(text(r, "file")).path()});
    check(access(o, Access::Ready) && text(o, "text") == QLatin1String("The first book."), QStringLiteral("... the restored project opens there from now on, without the words"), dump(o));
    // an old backup after a change of the key
    const Device tablet = device(w, QStringLiteral("Tablet"));
    pc.run({QStringLiteral("letin"), one, tablet.cardText(), QStringLiteral("reader")});
    pc.run({QStringLiteral("takeaway"), one, tablet.key()});
    r = pc.run({QStringLiteral("restore"), zip, out});
    check(is(r, "has") && !text(r, "file").isEmpty() && access(pc.run({QStringLiteral("open"), QFileInfo(text(r, "file")).path()}), Access::Ready),
          QStringLiteral("a backup from before the project's key was changed still opens"), dump(r));
    // the same with GnuPG and nothing of Quillbinder
    const QString gpg = QStandardPaths::findExecutable(QStringLiteral("gpg"));
    if (gpg.isEmpty()) {
        std::printf("      (no gpg here: the way without Quillbinder was not tried)\n");
        return;
    }
    const QString box = w + QStringLiteral("/gpg");
    QDir().mkpath(box + QStringLiteral("/home"));
    QFile::setPermissions(box + QStringLiteral("/home"), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    zr.extractAll(box);
    const auto run = [&](const QStringList &args) {
        QProcess p;
        p.setWorkingDirectory(box);
        p.setProcessChannelMode(QProcess::MergedChannels);
        p.start(gpg, QStringList{QStringLiteral("--homedir"), box + QStringLiteral("/home"), QStringLiteral("--batch"), QStringLiteral("--yes"), QStringLiteral("--pinentry-mode"),
                                 QStringLiteral("loopback"), QStringLiteral("--passphrase"), text(a, "words")} + args);
        p.waitForFinished(60000);
        const QString said = QString::fromUtf8(p.readAll());
        return p.exitCode() == 0 ? QString() : said + QLatin1Char('.');
    };
    QString said = run({QStringLiteral("--import"), QStringLiteral("recovery-key-locked.asc")});
    check(said.isEmpty(), QStringLiteral("GnuPG takes the locked recovery key"), said);
    said = run({QStringLiteral("--output"), QStringLiteral("backup.zip"), QStringLiteral("--decrypt"), QStringLiteral("backup.zip.gpg")});
    check(said.isEmpty() && ZipReader(box + QStringLiteral("/backup.zip")).isValid(), QStringLiteral("... and opens the backup with the six words, as the README says"), said);
    QString content;
    const ZipReader inner(box + QStringLiteral("/backup.zip"));
    inner.extractAll(box + QStringLiteral("/project"));
    QDirIterator it(box + QStringLiteral("/project"), {QStringLiteral("text.*")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next();
        run({QStringLiteral("--output"), f + QStringLiteral(".plain"), QStringLiteral("--decrypt"), f});
        content += QString::fromUtf8(readAll(f + QStringLiteral(".plain")));
    }
    check(content.contains(QLatin1String("The first book.")), QStringLiteral("... and the text of a chapter in it"), content.left(300));
    QProcess::execute(QStringLiteral("gpgconf"), {QStringLiteral("--homedir"), box + QStringLiteral("/home"), QStringLiteral("--kill"), QStringLiteral("gpg-agent")});
}

static void renew(const QString &w)
{
    std::printf("-- new keys, cut off in the middle\n");
    const Device pc = device(w, QStringLiteral("Workstation")), tablet = device(w, QStringLiteral("Tablet"));
    QJsonObject a;
    const QString one = encrypted(pc, w + QStringLiteral("/shared"), QStringLiteral("One"), QStringLiteral("The first book."), &a);
    pc.run({QStringLiteral("letin"), one, tablet.cardText(), QStringLiteral("own")});
    const QJsonObject cut = pc.run({QStringLiteral("takeaway"), one, tablet.key(), QStringLiteral("2")});
    check(is(cut, "changed") && !is(cut, "ok") && settingsOf(one).converting == QLatin1String("renew"), QStringLiteral("(stopped after two files)"), dump(cut));
    const QJsonObject o = pc.run({QStringLiteral("open"), one});
    check(access(o, Access::Ready) && is(o, "finished") && text(o, "text") == QLatin1String("The first book.") && settingsOf(one).converting.isEmpty(),
          QStringLiteral("the next opening finishes it"), dump(o));
    QSet<QString> kinds;
    for (const QString &rel : hashes(one).keys())
        if (!vault::isPlainName(rel)) {
            QStringList ids = messageKeyIds(one + QLatin1Char('/') + rel);
            ids.sort();
            kinds.insert(ids.join(QLatin1Char(',')));
        }
    check(kinds.size() == 1, QStringLiteral("... and every file has the same keys"), QStringList(kinds.begin(), kinds.end()).join(QLatin1Char(' ')));
}

// A large file goes another way through the program than a small one, and a large backup is not read as a whole: Windows gives no other name to a
// file that is open still (found there, 0.113.0: no backup of more than 64 MB could be made of a project with keys of its own).
static void large(const QString &w)
{
    std::printf("-- a project with a large file\n");
    const Device pc = device(w, QStringLiteral("Workstation")), tablet = device(w, QStringLiteral("Tablet"));
    const QString one = text(pc.run({QStringLiteral("new"), w, QStringLiteral("One"), QStringLiteral("The first book.")}), "folder"), film = QStringLiteral("content/film.bin");
    QByteArray bytes(70 * 1024 * 1024, Qt::Uninitialized); // (nothing that packing makes smaller)
    QRandomGenerator(113).fillRange(reinterpret_cast<quint32 *>(bytes.data()), bytes.size() / qsizetype(sizeof(quint32)));
    check(writeAll(one + QLatin1Char('/') + film, bytes), QStringLiteral("(a file of 70 MB)"));
    const QString sum = QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
    bytes.clear();
    const QJsonObject made = pc.run({QStringLiteral("encrypt"), one, pc.name});
    check(is(made, "ok") && text(pc.run({QStringLiteral("sum"), one, film}), "sum") == sum, QStringLiteral("it is encrypted with the project, and read as it was"), dump(made));
    const QString into = w + QStringLiteral("/backups"), out = w + QStringLiteral("/restored");
    QDir().mkpath(into);
    QDir().mkpath(out);
    const QJsonObject b = pc.run({QStringLiteral("backup"), one, into});
    check(is(b, "ok") && QFileInfo(text(b, "path")).size() > 70 * 1024 * 1024 && text(b, "error").isEmpty(), QStringLiteral("a backup is made of it"), dump(b));
    const QJsonObject r = tablet.run({QStringLiteral("restore"), text(b, "path"), out, text(made, "words")});
    const QString restored = QFileInfo(text(r, "file")).path();
    check(!text(r, "file").isEmpty() && text(tablet.run({QStringLiteral("sum"), restored, film}), "sum") == sum, QStringLiteral("... and restored on another device with the six words, to the last byte"), dump(r));
    pc.run({QStringLiteral("letin"), one, tablet.cardText(), QStringLiteral("own")});
    const QStringList before = messageKeyIds(one + QLatin1Char('/') + film);
    const QJsonObject away = pc.run({QStringLiteral("takeaway"), one, tablet.key()});
    check(is(away, "ok") && !before.isEmpty() && messageKeyIds(one + QLatin1Char('/') + film) != before && text(pc.run({QStringLiteral("sum"), one, film}), "sum") == sum,
          QStringLiteral("new keys: it is encrypted anew, and what it holds is the same"), dump(away));
    QStringList left;
    for (const QString &rel : hashes(one).keys())
        if (rel.contains(QLatin1String("film")) && rel != film)
            left << rel;
    check(left.isEmpty(), QStringLiteral("... and nothing else of it is left in the folder"), left.join(QLatin1Char(' ')));
}

static void unfinished(const QString &w)
{
    std::printf("-- a change of the keys, cut off before the project's marker\n");
    const Device pc = device(w, QStringLiteral("Workstation")), tablet = device(w, QStringLiteral("Tablet")), reader = device(w, QStringLiteral("Reader"));
    int n = 0;
    for (const QString &stop : {QStringLiteral("nothing"), QStringLiteral("files")}) {
        QJsonObject a;
        const QString one = encrypted(pc, w + QStringLiteral("/shared"), QStringLiteral("Take %1").arg(++n), QStringLiteral("The first book."), &a);
        pc.run({QStringLiteral("letin"), one, tablet.cardText(), QStringLiteral("own")});
        pc.run({QStringLiteral("letin"), one, reader.cardText(), QStringLiteral("reader")});
        reader.run({QStringLiteral("accept"), one, pc.key()});
        const Recipients before = settingsOf(one).recipients;
        const QJsonObject cut = pc.run({QStringLiteral("takeaway"), one, tablet.key(), stop});
        check(is(cut, "changed") && settingsOf(one).recipients == before, QStringLiteral("(%1: the program was gone before the marker)").arg(stop), dump(cut));
        QJsonObject o = pc.run({QStringLiteral("open"), one});
        check(access(o, Access::Ready) && !is(o, "settled") && is(o, "finished") && text(o, "text") == QLatin1String("The first book."),
              stop + QStringLiteral(": the next opening finishes the taking away"), dump(o));
        check(settingsOf(one).recipients.writer != before.writer && settingsOf(one).recipients.writer == text(o, "current") && !o.value(QStringLiteral("devices")).toObject().contains(QStringLiteral("Tablet")),
              stop + QStringLiteral(": ... the project has the new key, and the tablet is not in its list"), dump(o));
        o = tablet.run({QStringLiteral("open"), one});
        check(access(o, Access::NoSecretKey), stop + QStringLiteral(": ... the tablet cannot open it"), dump(o));
        o = reader.run({QStringLiteral("open"), one});
        check(access(o, Access::Ready) && is(o, "settled"), stop + QStringLiteral(": ... the third device can"), dump(o));
        o = pc.run({QStringLiteral("open"), one});
        check(access(o, Access::Ready) && is(o, "settled"), stop + QStringLiteral(": ... and nothing is left to be finished"), dump(o));
    }
    for (const QString &stop : {QStringLiteral("nothing"), QStringLiteral("files")}) {
        QJsonObject a;
        const QString one = encrypted(pc, w + QStringLiteral("/shared"), QStringLiteral("Words %1").arg(++n), QStringLiteral("The first book."), &a);
        const QJsonObject cut = pc.run({QStringLiteral("newwords"), one, QString(), stop});
        QJsonObject o = pc.run({QStringLiteral("open"), one});
        const bool files = stop == QLatin1String("files");
        check(is(cut, "changed") && access(o, Access::Ready) && is(o, "settled") != files && text(o, "text") == QLatin1String("The first book."),
              files ? QStringLiteral("new words, cut off before the marker: the next opening finishes them") : QStringLiteral("new words that were not put into the project: the old sheet stays"), dump(o));
        check(text(o, "sheet") == text(files ? cut : a, "sheet") && settingsOf(one).recipients.recovery == pk::read(one).recovery, QStringLiteral("... with the right sheet"), dump(o));
        const Device third = device(w, QStringLiteral("Third %1").arg(n));
        check(is(third.run({QStringLiteral("words"), one, text(files ? cut : a, "words")}), "ok"), QStringLiteral("... whose words open it on a new device"));
        check(is(third.run({QStringLiteral("words"), one, text(files ? a : cut, "words")}), "wrong"), QStringLiteral("... and the others do not"));
    }
}

// a device that was taken off counts again once it is let in again, for everybody; and nothing that it had before makes that happen
static void again(const QString &w)
{
    std::printf("-- taken off, and in again\n");
    const auto run = [](const Device &d, const QStringList &a) { return d.run(a); };
    const Device pc = device(w, QStringLiteral("Workstation")), tablet = device(w, QStringLiteral("Tablet")), laptop = device(w, QStringLiteral("Laptop"));
    QJsonObject made;
    const QString folder = encrypted(pc, w + QStringLiteral("/p"), QStringLiteral("Novel"), QStringLiteral("The first text."), &made);
    const QString own = pk::rightWord(pk::Right::Own);
    for (const Device *d : {&tablet, &laptop}) {
        run(pc, {QStringLiteral("letin"), folder, d->cardText(), own});
        check(is(run(*d, {QStringLiteral("accept"), folder, pc.key()}), "ok"), d->name + QStringLiteral(" is in, as the writer's own"));
    }
    const QString before = w + QStringLiteral("/before");
    copyFolder(folder, before);
    QJsonObject o = run(tablet, {QStringLiteral("takeaway"), folder, pc.key()});
    check(is(o, "ok") && !o.value(QStringLiteral("devices")).toObject().contains(pc.name), QStringLiteral("the tablet takes the first device off, the one that made the keys"), dump(o));
    check(access(run(laptop, {QStringLiteral("open"), folder}), Access::Ready), QStringLiteral("(the laptop has seen it)"));
    const QString now = text(o, "current");

    // The first device goes on in a copy of the folder from before: there it still may, and what it makes there is signed by it.
    o = run(pc, {QStringLiteral("letin"), before, device(w, QStringLiteral("Phone")).cardText(), own});
    const QString forged = w + QStringLiteral("/forged");
    copyFolder(folder, forged);
    run(pc, {QStringLiteral("takeaway"), before, laptop.key()});
    for (const char *d : {"/keys", "/keys/copy"}) {
        QDir(forged + QLatin1String(d)).removeRecursively();
        QDir().mkpath(forged + QLatin1String(d));
    }
    QMap<QString, QByteArray> files = hashes(before);
    for (const QString &rel : files.keys())
        if (rel.startsWith(QLatin1String("keys/")))
            QFile::copy(before + QLatin1Char('/') + rel, forged + QLatin1Char('/') + rel);
    for (const Device *d : {&tablet, &laptop}) {
        o = run(*d, {QStringLiteral("open"), forged});
        check(!o.value(QStringLiteral("devices")).toObject().contains(QStringLiteral("Phone")) && text(o, "current") != QString() ? text(o, "current") == now : !is(o, "infoOk"),
              QStringLiteral("files that it signs afterwards, put into the project's folder, do not count for the %1").arg(d->name), dump(o));
    }

    // the words let it in again
    o = run(pc, {QStringLiteral("words"), folder, text(made, "words")});
    check(is(o, "ok") && access(run(pc, {QStringLiteral("open"), folder}), Access::Ready), QStringLiteral("the six words let it in again"), dump(o));
    for (const Device *d : {&tablet, &laptop}) {
        o = run(*d, {QStringLiteral("open"), folder});
        check(access(o, Access::Ready) && is(o, "infoOk") && o.value(QStringLiteral("devices")).toObject().value(pc.name).toString() == own, QStringLiteral("the %1 sees it in the list again").arg(d->name), dump(o));
    }
    // and it may do again what the writer's own devices may
    o = run(pc, {QStringLiteral("takeaway"), folder, laptop.key()});
    check(is(o, "ok") && text(o, "current") != now, QStringLiteral("it takes the laptop off"), dump(o));
    o = run(tablet, {QStringLiteral("open"), folder, QStringLiteral(" And more.")});
    check(access(o, Access::Ready) && is(o, "infoOk") && !o.value(QStringLiteral("devices")).toObject().contains(laptop.name) && text(o, "text").contains(QStringLiteral("And more.")), QStringLiteral("the tablet goes on with the new key"), dump(o));
    check(!access(run(laptop, {QStringLiteral("open"), folder}), Access::Ready), QStringLiteral("the laptop is out"));
    // the laptop, in again by another device; a tablet that saw nothing of it meanwhile takes what the laptop does then
    run(pc, {QStringLiteral("letin"), folder, laptop.cardText(), own});
    check(is(run(laptop, {QStringLiteral("accept"), folder, pc.key()}), "ok"), QStringLiteral("the laptop is let in again"));
    o = run(laptop, {QStringLiteral("newwords"), folder});
    check(is(o, "ok"), QStringLiteral("... and makes new words"), dump(o));
    o = run(tablet, {QStringLiteral("open"), folder});
    check(access(o, Access::Ready) && is(o, "infoOk") && text(o, "text").contains(QStringLiteral("And more.")), QStringLiteral("the tablet, which last saw the laptop taken off, opens the project"), dump(o));
}

// The key store of a system can wait for the writer's password while the program goes on: the device's key may be needed again meanwhile, by the same
// program (a device that was updated from 0.112.0 crashed there) or by another one
static void waiting(const QString &w)
{
    std::printf("-- the key store takes its time\n");
    const auto stored = [](const Device &d) { return QJsonDocument::fromJson(readAll(d.home + QStringLiteral("/store"))).object().size(); };
    const Device pc = blank(w, QStringLiteral("Workstation"));
    QJsonObject o = pc.run({QStringLiteral("twice")});
    check(is(o, "ok") && is(o, "after"), QStringLiteral("the key is made while the key store is slow"), dump(o));
    check(is(o, "busy") && !is(o, "second") && text(o, "why").startsWith(QLatin1String("This device's key is being made ready just now.")) && o.value(QStringLiteral("took")).toInt(-1) >= 0 && o.value(QStringLiteral("took")).toInt() < 2000,
          QStringLiteral("... whoever asks for it meanwhile is told so at once and does not wait"), dump(o));
    check(stored(pc) == 1 && text(o, "key") == text(pc.run({QStringLiteral("card")}).value(QStringLiteral("card")).toObject(), "fingerprint"), QStringLiteral("... and one key is made, not two"), QString::number(stored(pc)));

    const Device tablet = blank(w, QStringLiteral("Tablet"));
    QProcess other;
    // (the time that the program waits, without the start of its process: that alone took 4 s on a busy emulated tablet)
    tablet.begin(other, {QStringLiteral("hold"), QStringLiteral("30000")});
    other.waitForReadyRead(10000);
    o = tablet.run({QStringLiteral("card")});
    check(!is(o, "ok") && text(o, "error").startsWith(QLatin1String("This device's key is being made ready just now.")) && o.value(QStringLiteral("took")).toInt(99999) < 12500 && stored(tablet) == 0,
          QStringLiteral("another program is making the key: no second one is made, and the wait is short"), dump(o));
    other.waitForFinished(60000);
    o = tablet.run({QStringLiteral("card")});
    check(is(o, "ok") && stored(tablet) == 1, QStringLiteral("... after that it can be made"), dump(o));
}

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("QuillbinderTest"));
    const QStringList args = app.arguments();
    if (args.value(1) == QLatin1String("--device")) {
        const QJsonObject o = command(args.mid(2));
        std::printf("\n@@%s\n", QJsonDocument(o).toJson(QJsonDocument::Compact).constData());
        return 0;
    }
    if (!available()) {
        check(false, QStringLiteral("this build has the encryption (tools/get-crypto.sh before configure)"));
        return failures;
    }
    const QString only = qEnvironmentVariable("QB_V0113K_PART");
    const struct { const char *name; void (*run)(const QString &); } parts[] = {{"keys", keys}, {"access", access}, {"words", words}, {"tamper", tamper}, {"backup", backups}, {"renew", renew}, {"large", large}, {"unfinished", unfinished}, {"again", again}, {"waiting", waiting}};
    QElapsedTimer t;
    t.start();
    for (const auto &p : parts) {
        if (!only.isEmpty() && !only.split(QLatin1Char(',')).contains(QLatin1String(p.name)))
            continue;
        QTemporaryDir w;
        p.run(w.path());
    }
    std::printf("(%lld s)\n%d failure(s)\n", static_cast<long long>(t.elapsed() / 1000), failures);
    return failures;
}
