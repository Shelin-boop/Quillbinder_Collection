// 0.113.0, Help > Encryption of Projects: the guide (docs/encryption-guide.md, ui/EncryptionGuide.h) and Decrypt a Project... (core/DecryptCopy.h,
// ui/DecryptCopyDialog.h): a readable copy of an encrypted project or backup, with nothing chosen but its folder.
//
//   here       the device that has access: the project, its backups, a folder with several, Scrivener format, stopped, damaged files, a place inside a project
//   elsewhere  a PC without access (a process of its own, with a home and a key store of its own): the six words, the key file of a project from before 0.113
//   gnupg      without the program: the commands that the guide shows, run as they are with gpg and bash, or Windows' own PowerShell (when they are there)
//   guide      its text in both languages, its buttons, and its window
//   xvfb-run -a ./qb_v0113d_tests /tmp/shots       (QB_V0113D_PART=here|elsewhere|gnupg|guide: one part)
// Exit code = number of failed checks.
static const char *kSuite = "v0113d";
#include "keys_window_fixture.h"
#include "qbtest_child.h"

#include "AppInfo.h"
#include "core/DecryptCopy.h"
#include "core/crypto/KeyFolder.h"
#include "ui/DecryptCopyDialog.h"
#include "ui/EncryptionGuide.h"
#include "ui/Language.h"
#include "ui/ManualWindow.h"

#include <QAction>
#include <QClipboard>
#include <QComboBox>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMenu>
#include <QMenuBar>
#include <QTextBlock>
#include <QTextBrowser>
#include <QXmlStreamReader>

namespace dc = qb::decryptcopy;

static const QString kSource = QStringLiteral(QB_TEST_SOURCE_DIR);
static const QByteArray kPicture = QByteArray("\x89PNG\r\n\x1a\n") + QByteArray(300000, 'p'); // (big enough for more than one block)

static QByteArray bytes(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

static bool put(const QString &path, const QByteArray &b)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly) && f.write(b) == b.size();
}

// every file below a folder
static QMap<QString, QByteArray> tree(const QString &folder)
{
    QMap<QString, QByteArray> m;
    QDirIterator it(folder, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString f = it.next();
        m.insert(f.mid(folder.size() + 1), bytes(f));
    }
    return m;
}

// a project with five texts, notes, and a picture; what is in its files before they are encrypted goes to *plain
static QString makeBook(const QString &under, const QString &title, QMap<QString, QByteArray> *plain = nullptr)
{
    QDir().mkpath(under);
    QString err;
    auto p = Project::create(under, title, &err);
    if (!p)
        return QString();
    for (int i = 1; i <= 5; ++i) {
        BinderItem *t = p->model()->createItem(p->draft(), -1, ItemType::Text, QS("Chapter %1").arg(i));
        QTextCursor(p->docs()->text(t->id)).insertText(QS("%1, chapter %2. The heron waited at the weir.").arg(title).arg(i));
        QTextCursor(p->docs()->notes(t->id)).insertText(QS("A note on chapter %1").arg(i));
    }
    p->save(&err);
    const QString index = p->indexPath(), folder = p->folderPath();
    p.reset();
    put(folder + QS("/content/picture/weir.png"), kPicture);
    if (plain)
        *plain = tree(folder);
    return index;
}

static int texts(const QString &index, const QString &title)
{
    QString err;
    const auto p = Project::open(index, &err);
    int n = 0;
    if (p)
        for (BinderItem *t : p->draft()->children)
            n += p->docs()->text(t->id)->toPlainText().startsWith(title + QS(", chapter ")) && p->docs()->notes(t->id)->toPlainText().startsWith(QS("A note on"));
    return n;
}

static QString titleOf(const QString &index)
{
    QString err;
    const auto p = Project::open(index, &err);
    return p ? p->title() : err;
}

// a key of its own, as the program makes it, but without the windows. Its words
static QString encrypt(const QString &index, const QString &id)
{
    const QString folder = QFileInfo(index).absolutePath();
    const pk::Created made = pk::create(id, QFileInfo(index).completeBaseName());
    QString err;
    const bool ok = made.ok && pk::writeFiles(folder, made.files, &err) && encryptFolder(folder, made.recipients, {}, &err, made.set);
    check(ok && !plainFiles(folder).contains(QFileInfo(index).fileName()), QS("(%1 is encrypted with a key of its own)").arg(QFileInfo(folder).fileName()), made.error + err);
    return ok ? made.words : QString();
}

static QString backUp(const QString &index, const QString &dir)
{
    QString err, zip;
    QDir().mkpath(dir);
    const auto p = Project::open(index, &err);
    const bool ok = p && backup::backupProject(p.get(), dir, 0, &zip, &err);
    check(ok, QS("(a backup of %1)").arg(QFileInfo(index).fileName()), err);
    return zip;
}

// the same files with the same bytes, all readable. `but`: names that may differ or be missing (the title is another one, the program's own small files)
static QStringList differences(const QMap<QString, QByteArray> &want, const QString &copy)
{
    const QMap<QString, QByteArray> have = tree(copy);
    QStringList l;
    for (auto it = want.begin(); it != want.end(); ++it)
        if (!it.key().endsWith(QLatin1String(".qbx")) && !it.key().startsWith(QLatin1String("settings/")) && it.key() != QLatin1String("contents-by-title.txt") && have.value(it.key()) != it.value())
            l << it.key();
    for (auto it = have.begin(); it != have.end(); ++it)
        if (looksEncrypted(it.value().left(64)) || it.key() == markerName() || it.key().startsWith(QLatin1String("keys/")))
            l << QS("not readable or not wanted: ") + it.key();
    return l;
}

static QStringList ringKeys()
{
    QStringList l;
    for (const KeyInfo &k : KeyRing::device().keys())
        l << k.fingerprint;
    l.sort();
    return l;
}

static QStringList folders(const QString &dir) { return QDir(dir).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot, QDir::Name); }
// the notes about copies that are being made
static QStringList notes() { return QDir(backup::workDirectory()).entryList({QS("decrypting-*")}, QDir::Files | QDir::Hidden, QDir::Name); }

struct Old {
    Recipients keys;
    QString folder; // "Quillbinder Keys ..."
};
// the writer's keys of before 0.113, on this device and in a key folder
static Old oldKeys(const QString &under)
{
    KeyRing &ring = KeyRing::device();
    Old o{{ring.createKey(QS("Quillbinder key"), "the writer's passphrase"), ring.createKey(QS("Quillbinder recovery key"), "the recovery words"), {}}, under + QS("/Quillbinder Keys 2026-11-02")};
    QString err;
    const bool ok = put(o.folder + QLatin1Char('/') + keyfolder::myKeySecretName(), ring.exportSecretKey(o.keys.writer)) && put(o.folder + QS("/recovery-key-secret.asc"), ring.exportSecretKey(o.keys.recovery));
    ring.removeKey(o.keys.recovery, true);
    check(ok && ring.unlock(o.keys.writer, "the writer's passphrase") == Error::None, QS("(the writer's keys of before 0.113, and the folder with them)"), err);
    return o;
}

// ================================================================== the device that has access

static void here(const QString &W)
{
    std::printf("== the project's folder\n");
    QMap<QString, QByteArray> plain;
    const QString index = makeBook(W + QS("/Books"), QS("The Weir"), &plain), folder = QFileInfo(index).absolutePath();
    encrypt(index, QS("K7T2M"));
    const QMap<QString, QByteArray> before = tree(folder);
    QString why;
    QList<dc::Source> l = dc::find(folder, &why);
    check(l.size() == 1 && l.first().kind == dc::Source::Kind::Project && l.first().words && !l.first().sheet.isEmpty() && l.first().id == QLatin1String("K7T2M") && l.first().title == QLatin1String("The Weir"),
          QS("the folder is enough: it finds the project and the number of its sheet"), why);
    check(dc::find(folder + QS("/content")).size() == 1 && dc::find(index).size() == 1 && dc::find(folder + QS("/content")).first().path == folder && dc::find(index).first().path == folder,
          QS("... from a folder or a file inside the project, too"));
    check(dc::find(W + QS("/Books")).size() == 1 && dc::find(W).size() == 1, QS("... and from the folder around it"));
    if (l.isEmpty())
        return;
    const dc::Source book = l.first();
    check(dc::deviceOpens(book), QS("this device has the key"));
    const QString out = W + QS("/Out");
    QDir().mkpath(out);
    QList<QPair<int, int>> steps;
    dc::Result r = dc::make(book, nullptr, out, [&](int d, int n) {
        steps << qMakePair(d, n);
        return true;
    });
    check(r.ok && r.failed.isEmpty() && QFileInfo(r.folder).fileName() == QLatin1String("The Weir (decrypted).quillbinder") && folders(out) == QStringList(QFileInfo(r.folder).fileName()),
          QS("the copy is one new folder, and nothing else is left there"), r.error + folders(out).join(QLatin1Char(' ')));
    check(differences(plain, r.folder).isEmpty() && !plain.isEmpty(), QS("... every file of it has the bytes from before the encryption (%1 files)").arg(plain.size()), differences(plain, r.folder).join(QLatin1Char(' ')));
    check(steps.size() > 5 && steps.last().first == steps.last().second && steps.last().second >= plain.size(), QS("... it says how far it is"));
    check(dc::settle(r, &why) && titleOf(r.projectFile) == QLatin1String("The Weir (decrypted)") && texts(r.projectFile, QS("The Weir")) == 5, QS("... it opens as a project of its own, and its title says what it is"), why + titleOf(r.projectFile));
    check(tree(folder) == before, QS("the project itself: not one byte is another one"));
    const dc::Result second = dc::make(book, nullptr, out);
    check(second.ok && second.folder != r.folder && folders(out).size() == 2, QS("a second copy gets a name of its own"), second.folder);

    std::printf("== what does not go\n");
    check(!dc::make(book, nullptr, folder + QS("/content")).ok && tree(folder) == before, QS("a place inside the project is refused"), dc::make(book, nullptr, folder + QS("/content")).error);
    check(!dc::make(book, nullptr, r.folder).ok, QS("... inside another project as well"));
    check(!dc::make(book, nullptr, W + QS("/Nowhere")).ok && !QFileInfo::exists(W + QS("/Nowhere")), QS("... and a place that is not there"));
    const QStringList seen = folders(out);
    int calls = 0;
    const dc::Result stopped = dc::make(book, nullptr, out, [&](int, int) { return ++calls < 4; });
    check(!stopped.ok && stopped.stopped && stopped.folder.isEmpty() && folders(out) == seen, QS("stopped in the middle: there is no copy, and nothing is left behind"), folders(out).join(QLatin1Char(' ')));
    check(notes().isEmpty(), QS("... and no note about a copy that is being made"), notes().join(QLatin1Char(' ')));
    const QString readable = QFileInfo(makeBook(W + QS("/Plain"), QS("Open Book"))).absolutePath();
    why.clear();
    check(dc::find(readable, &why).isEmpty() && why.contains(QLatin1String("not encrypted")), QS("a project that is not encrypted: it says so"), why);
    why.clear();
    check(dc::find(W + QS("/Plain/none"), &why).isEmpty() && !why.isEmpty(), QS("a folder that is not there: it says so"), why);
    QDir().mkpath(W + QS("/Empty/a/b"));
    why.clear();
    check(dc::find(W + QS("/Empty"), &why).isEmpty() && why.contains(QLatin1String("no encrypted project")), QS("a folder without a project: it says so"), why);

    std::printf("== damaged files\n");
    const QString hurt = W + QS("/Hurt/The Weir.quillbinder");
    QDir().mkpath(hurt);
    for (auto it = before.begin(); it != before.end(); ++it)
        put(hurt + QLatin1Char('/') + it.key(), it.value());
    const QString one = before.keys().filter(QS("/text.")).value(1);
    QByteArray broken = before.value(one);
    broken[broken.size() - 30] = char(broken.at(broken.size() - 30) ^ 0x40); // (at its end: the text; before it are the parts for each key)
    put(hurt + QLatin1Char('/') + one, broken);
    const QList<dc::Source> hl = dc::find(hurt);
    const dc::Result h = hl.isEmpty() ? dc::Result() : dc::make(hl.first(), nullptr, W + QS("/Hurt"));
    check(h.ok && h.failed.size() == 1 && h.failed.first().startsWith(one) && !QFileInfo::exists(h.folder + QLatin1Char('/') + one), QS("one damaged text is named, and it is not in the copy"), h.error + h.failed.join(QLatin1Char(' ')));
    QStringList miss = differences(plain, h.folder);
    miss.removeAll(one);
    check(h.ok && miss.isEmpty(), QS("... all the others are"), miss.join(QLatin1Char(' ')));
    // the keys' folder is gone: this device has kept the key
    const QString bare = W + QS("/Bare/The Weir.quillbinder");
    for (auto it = before.begin(); it != before.end(); ++it)
        if (!it.key().startsWith(QLatin1String("keys/")) && it.key() != markerName())
            put(bare + QLatin1Char('/') + it.key(), it.value());
    const QList<dc::Source> bl = dc::find(bare);
    const dc::Result b = bl.isEmpty() ? dc::Result() : dc::make(bl.first(), nullptr, W + QS("/Bare"));
    check(b.ok && b.failed.isEmpty() && differences(plain, b.folder).isEmpty(), QS("a project that lost its folder \"keys\" and encryption.json: this device opens it all the same"), b.error);

    std::printf("== backups\n");
    const QString backups = W + QS("/Backups");
    const QString zip = backUp(index, backups);
    l = dc::find(zip);
    check(l.size() == 1 && l.first().kind == dc::Source::Kind::Backup && l.first().words && l.first().sheet == book.sheet && dc::deviceOpens(l.first()), QS("a backup is found by its file, with the number of the sheet"));
    r = l.isEmpty() ? dc::Result() : dc::make(l.first(), nullptr, W + QS("/FromBackup"));
    check(!r.ok, QS("(the place has to be there)"));
    QDir().mkpath(W + QS("/FromBackup"));
    r = l.isEmpty() ? dc::Result() : dc::make(l.first(), nullptr, W + QS("/FromBackup"));
    check(r.ok && r.failed.isEmpty() && differences(plain, r.folder).isEmpty() && texts(r.projectFile, QS("The Weir")) == 5 && folders(W + QS("/FromBackup")).size() == 1, QS("... and becomes a readable project"),
          r.error + r.failed.join(QLatin1Char(' ')) + differences(plain, r.folder).join(QLatin1Char(' ')));
    check(QFileInfo(r.folder).fileName() == QLatin1String("The Weir (decrypted).quillbinder"), QS("... under the project's name, which the backup's file does not tell"), r.folder);
    const QString other = makeBook(W + QS("/Books"), QS("The Mill"));
    encrypt(other, QS("P4XWQ"));
    backUp(other, backups);
    l = dc::find(W);
    int projects = 0, zips = 0;
    bool sorted = true;
    for (const dc::Source &s : std::as_const(l)) {
        projects += s.kind == dc::Source::Kind::Project;
        zips += s.kind == dc::Source::Kind::Backup;
        sorted = sorted && !(s.kind == dc::Source::Kind::Project && zips);
    }
    check(projects == 4 && zips == 2 && sorted, QS("a folder with all of them: a list, the projects first, then the backups"), QS("%1 and %2").arg(projects).arg(zips));

    std::printf("== a project in Scrivener format with encrypted backups\n");
    {
        QString err;
        auto plainBook = Project::open(makeBook(W + QS("/S"), QS("Scriv Book")), &err);
        auto wc = plainBook ? scrivener::convertToScrivener(plainBook.get(), W + QS("/S/Scriv Book.scriv"), &err) : nullptr;
        Project *p = wc.get();
        const pk::Created made = pk::create(QS("S8CRV"), QS("Scriv Book"));
        QString szip;
        const bool ok = p && made.ok && pk::writeFiles(p->folderPath(), made.files, &err) && setBackupsEncrypted(p, true, made.recipients, &err, made.set) && backup::backupProject(p, W + QS("/S/b"), 0, &szip, &err);
        check(ok, QS("(a backup of it, encrypted)"), err);
        l = ok ? dc::find(szip) : QList<dc::Source>();
        r = l.isEmpty() ? dc::Result() : dc::make(l.first(), nullptr, W + QS("/S/b"));
        check(r.ok && r.failed.isEmpty() && r.projectFile.endsWith(QLatin1String(".scriv")) && dc::settle(r), QS("it becomes a .scriv"), r.error + r.projectFile);
        Window sw;
        int n = 0;
        next(QS("openScrivenerQuestion"), [](QWidget *d) { d->findChild<QPushButton *>(QS("workInScrivener"))->click(); });
        if (r.ok && sw.openProject(r.projectFile) && sw.project())
            for (BinderItem *t : sw.project()->draft()->children)
                n += sw.project()->docs()->text(t->id)->toPlainText().startsWith(QS("Scriv Book, chapter "));
        check(n == 5, QS("... that opens, with all its texts"), QString::number(n));
        const QStringList left = plainFiles(r.folder);
        check(!r.folder.isEmpty() && left.size() == tree(r.folder).size(), QS("... with every file readable"));
    }

    std::printf("== in the window, with the project open\n");
    Window w;
    check(w.openProject(index) && w.project()->isEncrypted(), QS("(it is open)"));
    QTextCursor c(w.project()->docs()->text(w.project()->draft()->children.first()->id));
    c.insertText(QS("Typed a moment ago. "));
    auto *open = w.findChild<QAction *>(QS("encryptionGuide"));
    if (!open)
        for (QAction *a : w.menuBar()->actions())
            if (QMenu *m = a->menu())
                for (QAction *e : m->actions())
                    if (e->text().remove(QLatin1Char('&')) == QLatin1String("Encryption of Projects"))
                        open = e;
    check(open && open->isEnabled(), QS("Help > Encryption of Projects is there"));
    check(backup::folderToLookIn(W) == W && QFileInfo(backup::folderToLookIn(W + QS("/no such folder"))).isDir(), QS("Choose a Backup... begins in the backup folder, or in one that is there"),
          backup::folderToLookIn(W + QS("/no such folder")));
    if (open)
        open->trigger();
    const auto guideOpen = [] {
        const QWidgetList all = QApplication::topLevelWidgets();
        return std::any_of(all.begin(), all.end(), [](QWidget *t) { return qobject_cast<ManualWindow *>(t) && t->isVisible(); });
    };
    const bool lay = guideOpen();
    QString copied;
    next(QS("decryptCopyDialog"), [&](QWidget *d) {
        auto *dlg = static_cast<DecryptCopyDialog *>(d);
        auto *go = d->findChild<QPushButton *>(QS("decryptGo"));
        check(d->findChild<QLineEdit *>(QS("decryptPath"))->text() == QDir::toNativeSeparators(folder) && go->isEnabled() && !d->findChild<QLineEdit *>(QS("decryptWords"))->isVisible() && !d->findChild<QComboBox *>(QS("decryptWhich"))->isVisible(),
              QS("Decrypt a Project...: the open project is chosen already, and there is nothing to type"), d->findChild<QLabel *>(QS("decryptWhat"))->text());
        shot(d, QS("device"));
        dlg->setPlace(folder);
        go->click();
        check(d->isVisible() && !dlg->result().ok && !d->findChild<QLabel *>(QS("decryptSaid"))->text().isEmpty(), QS("a place inside the project: the window says why not"), d->findChild<QLabel *>(QS("decryptSaid"))->text());
        dlg->setPlace(W + QS("/Out"));
        go->click();
        copied = dlg->result().folder;
        check(dlg->result().ok && d->findChild<QLabel *>(QS("decryptDone"))->text().contains(QDir::toNativeSeparators(copied)) && !go->isVisible() && d->findChild<QPushButton *>(QS("decryptOpenProject"))->isVisible(),
              QS("Decrypt: the window says where the copy is"));
        shot(d, QS("done"));
        d->findChild<QPushButton *>(QS("decryptOpenProject"))->click();
    });
    w.decryptProject();
    check(w.project() && !w.project()->isEncrypted() && w.project()->folderPath() == copied && w.project()->title() == QLatin1String("The Weir (decrypted)"), QS("Open the Copy: it is open instead of the encrypted one"),
          w.project() ? w.project()->folderPath() : QString());
    check(lay && !guideOpen(), QS("... and the guide does not lie over it any more"));
    check(w.project() && w.project()->docs()->text(w.project()->draft()->children.first()->id)->toPlainText().contains(QLatin1String("Typed a moment ago.")), QS("... with the words that were typed a moment before"));
    check(!messageKeyIds(index).isEmpty() && plainFiles(folder).isEmpty(), QS("... and the project is encrypted as before"));
}

// ================================================================== a PC without access

static int elsewhereMain(const QString &W, const QJsonObject &told)
{
    const auto arg = [&](const char *n) { return told.value(QLatin1String(n)).toString(); };
    const QString out = W + QS("/OutElsewhere");
    QDir().mkpath(out);
    std::printf("== a PC without access: the six words\n");
    const QString folder = arg("folder");
    const QList<dc::Source> l = dc::find(folder);
    check(l.size() == 1 && l.first().words && l.first().sheet == arg("sheet") && !dc::deviceOpens(l.first()), QS("it finds the project, and has no key for it"));
    const QStringList ringBefore = ringKeys();
    {
        DecryptCopyDialog d;
        d.show();
        QTest::qWait(150);
        auto *go = d.findChild<QPushButton *>(QS("decryptGo"));
        auto *words = d.findChild<QLineEdit *>(QS("decryptWords"));
        auto *said = d.findChild<QLabel *>(QS("decryptSaid"));
        check(!go->isEnabled() && !words->isVisible(), QS("the empty window asks for the project first"));
        shot(&d, QS("empty"));
        d.choose(W + QS("/Books"));
        auto *which = d.findChild<QComboBox *>(QS("decryptWhich"));
        check(which->isVisible() && which->count() == 2 && which->itemText(0).contains(QLatin1String("The Mill")) && which->itemText(1).contains(QLatin1String("The Weir")), QS("a folder with two projects: a list to choose from"), which->itemText(0));
        shot(&d, QS("two"));
        which->setCurrentIndex(1);
        check(words->isVisible() && !go->isEnabled() && d.findChild<QLabel *>(QS("decryptWordsText"))->text().contains(arg("sheet")), QS("it asks for the six words, and says of which sheet"),
              d.findChild<QLabel *>(QS("decryptWordsText"))->text());
        d.setPlace(out);
        words->setText(QS("lantern harbour "));
        check(said->text().contains(QLatin1String("harbour")) && !go->isEnabled(), QS("a word that is on no sheet is named while it is typed"), said->text());
        words->setText(arg("otherWords"));
        check(go->isEnabled(), QS("six words: Decrypt can be pressed"));
        go->click();
        check(!d.result().ok && said->text().contains(QLatin1String("not the words")) && folders(out).isEmpty(), QS("the words of the other project do not open this one"), said->text());
        shot(&d, QS("words-wrong"));
        words->setText(QS("  ") + arg("words").toUpper().replace(QLatin1Char(' '), QS("   ")) + QLatin1Char(' '));
        go->click();
        check(d.result().ok && d.result().failed.isEmpty() && texts(d.result().projectFile, QS("The Weir")) == 5 && folders(out).size() == 1, QS("the right ones do, in capitals and with more spaces, too"), said->text() + d.result().error);
        check(words->text().isEmpty(), QS("... and they do not stay in the window"));
    }
    check(ringKeys() == ringBefore && pk::kept().isEmpty() && !dc::deviceOpens(l.first()), QS("this device has no more access than before"));
    {
        QString err;
        crypto::KeyRing ring;
        const QList<dc::Source> z = dc::find(arg("zip"));
        check(z.size() == 1 && dc::openWithWords(ring, z.first(), arg("words"), &err), QS("the words open a backup as well"), err);
        const dc::Result r = z.isEmpty() ? dc::Result() : dc::make(z.first(), &ring, out);
        check(r.ok && r.failed.isEmpty() && texts(r.projectFile, QS("The Weir")) == 5, QS("... and every file in it"), r.error + r.failed.join(QLatin1Char(' ')));
        check(!dc::make(z.first(), nullptr, out).ok, QS("... without them nothing comes out"));
        const dc::Result none = l.isEmpty() ? dc::Result() : dc::make(l.first(), nullptr, out);
        check(!none.ok && none.folder.isEmpty() && folders(out).size() == 2, QS("... of the project neither"), none.folder + none.error);
    }

    std::printf("== a project from before 0.113, without its key here\n");
    {
        DecryptCopyDialog d;
        d.show();
        d.choose(arg("old"));
        QTest::qWait(100);
        auto *go = d.findChild<QPushButton *>(QS("decryptGo"));
        auto *pass = d.findChild<QLineEdit *>(QS("decryptPassphrase"));
        auto *said = d.findChild<QLabel *>(QS("decryptSaid"));
        check(pass->isVisible() && !d.findChild<QLineEdit *>(QS("decryptWords"))->isVisible() && !go->isEnabled(), QS("it asks for the key file and its passphrase"));
        check(d.findChild<QLineEdit *>(QS("decryptKeyFile"))->text() == QDir::toNativeSeparators(arg("keys") + QLatin1Char('/') + keyfolder::myKeySecretName()), QS("... and has found the key folder beside the project by itself"),
              d.findChild<QLineEdit *>(QS("decryptKeyFile"))->text());
        d.setPlace(out);
        pass->setText(QS("a wrong passphrase"));
        go->click();
        check(!d.result().ok && !said->text().isEmpty(), QS("a wrong passphrase: the window says so"), said->text());
        shot(&d, QS("old"));
        d.setKeyFile(arg("strange"));
        pass->setText(QS("another passphrase"));
        go->click();
        check(!d.result().ok && said->text().contains(QLatin1String("another key")), QS("a key that is not the project's: the window says so"), said->text());
        d.setKeyFile(arg("keys"));
        pass->setText(QS("the writer's passphrase"));
        go->click();
        check(d.result().ok && d.result().failed.isEmpty() && texts(d.result().projectFile, QS("Old Harbor")) == 5, QS("the right key and passphrase: a readable copy (the folder with the key will do)"), said->text() + d.result().error);
    }
    {
        QString err;
        crypto::KeyRing ring;
        const QList<dc::Source> z = dc::find(arg("oldZip"));
        check(z.size() == 1 && !z.first().words && dc::openWithKeyFile(ring, z.first(), arg("keys") + QS("/recovery-key-secret.asc"), QS("the recovery words"), &err), QS("a backup from before 0.113 opens with the recovery key, too"), err);
        const dc::Result r = z.isEmpty() ? dc::Result() : dc::make(z.first(), &ring, out);
        check(r.ok && r.failed.isEmpty() && texts(r.projectFile, QS("Old Harbor")) == 5, QS("... and becomes a readable project"), r.error + r.failed.join(QLatin1Char(' ')));
    }
    check(ringKeys() == ringBefore, QS("this device has no more keys than before"));
    return failures;
}

struct Told {
    QJsonObject o;
    QMap<QString, QByteArray> plain, oldPlain;
};
static Told prepare(const QString &W)
{
    Told t;
    const QString index = makeBook(W + QS("/Books"), QS("The Weir"), &t.plain), other = makeBook(W + QS("/Books"), QS("The Mill"));
    const QString folder = QFileInfo(index).absolutePath();
    t.o.insert(QS("folder"), folder);
    t.o.insert(QS("words"), encrypt(index, QS("K7T2M")));
    t.o.insert(QS("otherWords"), encrypt(other, QS("P4XWQ")));
    t.o.insert(QS("sheet"), pk::read(folder).sheet);
    t.o.insert(QS("zip"), backUp(index, W + QS("/Backups")));
    const Old old = oldKeys(W + QS("/Old"));
    const QString oldIndex = makeBook(W + QS("/Old"), QS("Old Harbor"), &t.oldPlain);
    QString err;
    check(encryptFolder(QFileInfo(oldIndex).absolutePath(), old.keys, {}, &err), QS("(a project encrypted as before 0.113)"), err);
    t.o.insert(QS("old"), QFileInfo(oldIndex).absolutePath());
    t.o.insert(QS("oldZip"), backUp(oldIndex, W + QS("/OldBackups")));
    t.o.insert(QS("keys"), old.folder);
    KeyRing ring;
    const QString strange = ring.createKey(QS("Somebody's key"), "another passphrase");
    put(W + QS("/strange.asc"), ring.exportSecretKey(strange));
    t.o.insert(QS("strange"), W + QS("/strange.asc"));
    return t;
}

static int child(const QStringList &args, const QMap<QString, QString> &with, bool cut = false)
{
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (auto it = with.begin(); it != with.end(); ++it)
        env.insert(it.key(), it.value());
    QTemporaryDir home; // (Android: the second process takes its folders from these three, tests/android/childrun.h; its main() makes one more of its own)
    env.insert(QS("HOME"), home.path());
    qbtest::setDataHome(env, home.path() + QS("/data"));
    env.insert(QS("XDG_CONFIG_HOME"), home.path() + QS("/config"));
    p.setProcessEnvironment(env);
    p.setProcessChannelMode(QProcess::ForwardedChannels);
    p.start(qbtest::selfProgram(), qbtest::selfArgs(args));
    // (cut: it ends itself in the middle. On a tablet such a process leaves no exit code, and its launcher ends as one that was killed)
    const bool came = p.waitForFinished(240000), ended = came && (cut || p.exitStatus() == QProcess::NormalExit);
    check(ended, QS("(the other program came to its end)"), p.errorString());
    return !ended ? 1 : p.exitStatus() == QProcess::NormalExit ? p.exitCode() : 0;
}

// the program is ended in the middle of it, with nothing said to it before (the power; Android, when it needs the memory)
static int cutMain(const QString &W, const QJsonObject &told)
{
    const auto arg = [&](const char *n) { return told.value(QLatin1String(n)).toString(); };
    const QString out = W + QS("/Cut");
    QDir().mkpath(out);
    QString err;
    crypto::KeyRing ring;
    const QList<dc::Source> l = dc::find(arg("zip"));
    if (l.size() != 1 || !dc::openWithWords(ring, l.first(), arg("words"), &err))
        return 3;
    dc::make(l.first(), &ring, out, [](int done, int total) {
        if (total > 0 && done == total - 1)
            std::_Exit(0);
        return true;
    });
    return 4; // (it came to its end)
}

static bool readableIn(const QString &folder)
{
    const QMap<QString, QByteArray> files = tree(folder);
    return std::any_of(files.begin(), files.end(), [](const QByteArray &f) { return f.contains("The heron waited"); });
}

static void ended(const QString &W, const Told &t)
{
    std::printf("== the program is ended in the middle of it\n");
    const QString out = W + QS("/Cut");
    failures += child({QS("--cut"), outDir, W, QString::fromUtf8(QJsonDocument(t.o).toJson(QJsonDocument::Compact))}, {{QS("QB_V0113D_HOME"), qEnvironmentVariable("HOME")}, {QS("QB_V0113D_DATA"), dataDir()}}, true);
    const QStringList left = folders(out);
    check(left.size() == 1 && left.first().endsWith(QLatin1String(".part")) && readableIn(out + QLatin1Char('/') + left.value(0)) && notes().filter(QS(".txt")).size() >= 1, QS("(readable texts are left in the chosen place, and the note about them)"),
          left.join(QLatin1Char(' ')) + QLatin1Char('/') + notes().join(QLatin1Char(' ')));
    // the stick is somewhere else at the next start
    QDir().rename(out, W + QS("/Away"));
    dc::sweepLeftovers();
    check(notes().filter(QRegularExpression(QS("txt$"))).size() == 1, QS("its drive is not there at the next start: the note stays"), notes().join(QLatin1Char(' ')));
    QDir().rename(W + QS("/Away"), out);
    // folders of the writer's: one that only has such a name, and one in the place of a copy that somebody removed
    put(out + QS("/Mine (decrypted).part/letter.txt"), "mine");
    put(backup::workDirectory() + QS("/decrypting-0123.txt"), (out + QS("/Mine (decrypted).part")).toUtf8());
    put(out + QS("/Other.part/letter.txt"), "mine");
    dc::sweepLeftovers();
    check(folders(out) == QStringList({QS("Mine (decrypted).part"), QS("Other.part")}) && tree(out).size() == 2, QS("the next start takes it away, and nothing else"), folders(out).join(QLatin1Char(' ')));
    check(notes().isEmpty(), QS("... and the note goes"), notes().join(QLatin1Char(' ')));
    // another window starts while a copy is made
    QString err;
    crypto::KeyRing ring;
    const QList<dc::Source> l = dc::find(t.o.value(QS("zip")).toString());
    const bool open = l.size() == 1 && dc::openWithWords(ring, l.first(), t.o.value(QS("words")).toString(), &err);
    int noted = 0;
    const dc::Result r = open ? dc::make(l.first(), &ring, out, [&](int, int) {
        dc::sweepLeftovers();
        noted = qMax(noted, int(notes().size()));
        return true;
    }) : dc::Result();
    check(r.ok && r.failed.isEmpty() && noted == 2 && texts(r.projectFile, QS("The Weir")) == 5, QS("a program that starts meanwhile leaves a copy alone that is being made"), r.error + err + QString::number(noted));
    check(notes().isEmpty(), QS("... after it, no note is left"), notes().join(QLatin1Char(' ')));
}

static void elsewhere(const QString &W)
{
    const Told t = prepare(W);
    const QMap<QString, QByteArray> before = tree(t.o.value(QS("folder")).toString()), oldBefore = tree(t.o.value(QS("old")).toString());
    failures += child({QS("--elsewhere"), outDir, W, QString::fromUtf8(QJsonDocument(t.o).toJson(QJsonDocument::Compact))}, {});
    check(tree(t.o.value(QS("folder")).toString()) == before && tree(t.o.value(QS("old")).toString()) == oldBefore, QS("the two projects: not one byte is another one"));
    check(differences(t.plain, W + QS("/OutElsewhere/The Weir (decrypted).quillbinder")).isEmpty() && differences(t.oldPlain, W + QS("/OutElsewhere/Old Harbor (decrypted).quillbinder")).isEmpty(),
          QS("the copies have the bytes from before the encryption"), differences(t.plain, W + QS("/OutElsewhere/The Weir (decrypted).quillbinder")).join(QLatin1Char(' ')));
    ended(W, t);
}

// ================================================================== without the program

static void gnupg(const QString &W)
{
    std::printf("== the commands of the guide, with GnuPG alone\n");
    // the shells: bash with the commands for Linux; on Windows its own PowerShell (5.1), with a GnuPG of Windows (Gpg4win; Git's is one of its own world and
    // reads the folders in another way). A newer PowerShell is tried, too, where there is one (QB_TEST_PWSH: another place of it)
    struct Shell {
        QString program, name, system;
    };
    QList<Shell> shells;
    QString bin; // where gpg is
#ifdef Q_OS_WIN
    bin = qEnvironmentVariable("QB_NATIVE_GPG", QFileInfo(QStandardPaths::findExecutable(QS("gpg"))).absolutePath());
    if (!QFileInfo::exists(bin + QS("/gpg.exe")) || QDir::fromNativeSeparators(bin).endsWith(QLatin1String("/usr/bin"))) {
        std::printf("      (no GnuPG for Windows here: the way without Quillbinder was not tried)\n");
        return;
    }
    shells << Shell{qEnvironmentVariable("SystemRoot", QS("C:/Windows")) + QS("/System32/WindowsPowerShell/v1.0/powershell.exe"), QS("Windows' own PowerShell"), QS("windows")};
#else
    const QString gpg = QStandardPaths::findExecutable(QS("gpg")), bash = QStandardPaths::findExecutable(QS("bash"));
    if (gpg.isEmpty() || bash.isEmpty()) {
        std::printf("      (no gpg or no bash here: the way without Quillbinder was not tried)\n");
        return;
    }
    bin = QFileInfo(gpg).absolutePath();
    shells << Shell{bash, QS("bash"), QS("linux")};
#endif
    const QString pwsh = qEnvironmentVariableIsSet("QB_TEST_PWSH") ? qEnvironmentVariable("QB_TEST_PWSH") : QStandardPaths::findExecutable(QS("pwsh"));
    if (pwsh.isEmpty())
        std::printf("      (no newer PowerShell here%s)\n", shells.first().system == QLatin1String("windows") ? "" : ": the commands for Windows were not tried");
    else
        shells << Shell{pwsh, QS("PowerShell"), QS("windows")};

    const Told t = prepare(W);
    const auto run = [&](const Shell &shell, const QString &pass, const QString &script) {
        QTemporaryDir home(shell.system == QLatin1String("linux") ? QS("/tmp/qbg-XXXXXX") : QDir::tempPath() + QS("/qbg-XXXXXX")); // (short: the path of the agent's socket has a limit)
        QFile::setPermissions(home.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        // gpg takes the passphrase from a file, where a person types it into its window
        put(W + QS("/pass"), pass.toUtf8());
        put(home.filePath(QS("gpg.conf")), "batch\npinentry-mode loopback\npassphrase-file " + (W + QS("/pass")).toUtf8() + '\n');
        QProcess p;
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QS("GNUPGHOME"), QDir::toNativeSeparators(home.path()));
        env.insert(QS("PATH"), QDir::toNativeSeparators(bin) + QDir::listSeparator() + env.value(QS("PATH")));
        p.setProcessEnvironment(env);
        p.setProcessChannelMode(QProcess::MergedChannels);
        // (one line after the other, as they come when somebody pastes them; PowerShell takes a file, and Windows' own one needs the mark of UTF-8 in it)
        const bool ps = shell.system == QLatin1String("windows");
        put(W + QS("/commands.ps1"), "\xEF\xBB\xBF" + script.toUtf8());
        p.start(shell.program, ps ? QStringList{QS("-NoProfile"), QS("-ExecutionPolicy"), QS("Bypass"), QS("-File"), W + QS("/commands.ps1")} : QStringList{QS("-s")});
        if (!ps)
            p.write(script.toUtf8());
        p.closeWriteChannel();
        const bool ended = p.waitForFinished(120000);
        const QString said = (ended ? QString() : p.errorString() + QLatin1Char(' ')) + QString::fromUtf8(p.readAll());
        QProcess::execute(bin + QS("/gpgconf"), {QS("--homedir"), QDir::toNativeSeparators(home.path()), QS("--kill"), QS("all")});
        return said;
    };
    const auto commands = [&](const Shell &shell, const QString &from, const QString &to) {
        const QString d = shell.system == QLatin1String("linux") ? QString() : QS("$"), is = d.isEmpty() ? QS("=") : QS(" = ");
        QStringList l = pk::gpgCommands(shell.system).split(QLatin1Char('\n'));
        check(l.size() > 5 && l.at(0).startsWith(d + QS("from") + is) && l.at(1).startsWith(d + QS("to") + is), QS("(the two folders are in the first two lines)"));
        l[0] = d + QS("from") + is + QS("\"%1\"").arg(QDir::toNativeSeparators(from));
        l[1] = d + QS("to") + is + QS("\"%1\"").arg(QDir::toNativeSeparators(to));
        return l.join(QLatin1Char('\n'));
    };
    const QString folder = t.o.value(QS("folder")).toString(), old = t.o.value(QS("old")).toString(), words = t.o.value(QS("words")).toString();
    const QString german = W + QString::fromUtf8("/B\xC3\xBC" "cher f\xC3\xBCr Mara/The Weir.quillbinder");
    const QMap<QString, QByteArray> files = tree(folder);
    for (auto it = files.begin(); it != files.end(); ++it)
        put(german + QLatin1Char('/') + it.key(), it.value());
    for (const Shell &shell : shells) {
        const QString out = W + QS("/by ") + shell.system + QString::number(shells.size()) + QFileInfo(shell.program).baseName();
        QString said = run(shell, words, commands(shell, folder, out));
        check(differences(t.plain, out).isEmpty() && said.count(QLatin1String("rror")) == 0, QS("%1, with the six words: every file is there, readable").arg(shell.name),
              said.left(900) + differences(t.plain, out).join(QLatin1Char(' ')));
        const QStringList index = QDir(out).entryList({QS("*.qbx")}, QDir::Files);
        check(index.size() == 1 && texts(out + QLatin1Char('/') + index.first(), QS("The Weir")) == 5, QS("... and the program opens the folder as a project"));
        said = run(shell, words, commands(shell, german + QLatin1Char('/'), out + QString::fromUtf8(" f\xC3\xBCr Mara")));
        check(differences(t.plain, out + QString::fromUtf8(" f\xC3\xBCr Mara")).isEmpty(), QS("... also from a folder with other letters in its name, and with a slash at its end"),
              said.left(900) + differences(t.plain, out + QString::fromUtf8(" f\xC3\xBCr Mara")).join(QLatin1Char(' ')));
        said = run(shell, QS("the writer's passphrase"), QS("gpg --import \"%1\"\n").arg(QDir::toNativeSeparators(t.o.value(QS("keys")).toString() + QS("/my-key-secret.asc"))) + commands(shell, old, out + QS(" old")));
        check(differences(t.oldPlain, out + QS(" old")).isEmpty(), QS("... and a project from before 0.113, with the key file imported first"), said.left(600) + differences(t.oldPlain, out + QS(" old")).join(QLatin1Char(' ')));
    }
#ifndef Q_OS_WIN
    // 0.114.0: GnuPG's own window asks for a "passphrase" and cannot be changed; it shows the key's name, and that says what is meant. (A stand-in for that
    // window writes down what it is told to show, and types the words)
    {
        const QTemporaryDir home(QS("/tmp/qbg-XXXXXX"));
        QFile::setPermissions(home.path(), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        const QString window = home.filePath(QS("window.sh")), shown = home.filePath(QS("shown")), key = home.filePath(pk::recoveryKeyName());
        put(window, "#!/bin/sh\necho 'OK ready'\nwhile read -r line; do\n  printf '%s\\n' \"$line\" >> '" + shown.toUtf8() + "'\n  case \"$line\" in\n    GETPIN*) echo 'D " + words.toUtf8()
                        + "'; echo OK;;\n    BYE*) echo OK; exit 0;;\n    *) echo OK;;\n  esac\ndone\n");
        QFile::setPermissions(window, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        put(home.filePath(QS("gpg-agent.conf")), "pinentry-program " + window.toUtf8() + '\n');
        put(key, pk::lockedRecoveryKey(folder));
        QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
        env.insert(QS("GNUPGHOME"), home.path());
        const auto gpgSays = [&](const QStringList &with) {
            QProcess p;
            p.setProcessEnvironment(env);
            p.setProcessChannelMode(QProcess::MergedChannels);
            p.start(gpg, with);
            p.waitForFinished(60000);
            return QString::fromUtf8(p.readAll());
        };
        const QString said = gpgSays({QS("--import"), key});
        const QString there = QString::fromUtf8(QByteArray::fromPercentEncoding(bytes(shown)));
        check(there.contains(QLatin1String("Quillbinder recovery key #")) && there.contains(QLatin1String("(password: the six words, with one space between them)")), QS("GnuPG's window for the passphrase says that the six words are meant"), said + there);
        QProcess::execute(bin + QS("/gpgconf"), {QS("--homedir"), home.path(), QS("--kill"), QS("all")}); // (it forgets what was typed)
        QFile::remove(shown);
        const QStringList index = QDir(folder).entryList({QS("*.qbx")}, QDir::Files);
        const QString opened = gpgSays({QS("--decrypt"), folder + QLatin1Char('/') + index.value(0)});
        check(opened.contains(QLatin1String("The Weir")) && QString::fromUtf8(QByteArray::fromPercentEncoding(bytes(shown))).contains(QLatin1String("the six words")), QS("... also when it decrypts a file later"), opened.left(600));
        QProcess::execute(bin + QS("/gpgconf"), {QS("--homedir"), home.path(), QS("--kill"), QS("all")});
    }
#endif
}

// ================================================================== the guide

static QString guideFile(bool german) { return QString::fromUtf8(bytes(kSource + (german ? QS("/docs/i18n/de/encryption-guide.md") : QS("/docs/encryption-guide.md")))); }

static QString menuText(QString t)
{
    t = t.section(QLatin1Char('\t'), 0, 0);
    t.remove(QLatin1Char('&'));
    t.remove(QChar(0x2026));
    t.remove(QLatin1String("..."));
    return t.trimmed();
}

static QStringList found(const QString &md, const char *re)
{
    QStringList l;
    for (auto it = QRegularExpression(QLatin1String(re), QRegularExpression::MultilineOption).globalMatch(md); it.hasNext();)
        l << it.next().captured(1);
    return l;
}

static void guideTexts()
{
    std::printf("== the guide as a text\n");
    const QString en = guideFile(false), de = guideFile(true);
    check(found(en, "^(#+ [0-9.]*)").size() == 9 && found(en, "^(#+ [0-9.]*)") == found(de, "^(#+ [0-9.]*)"), QS("English and German have the same headings"), found(en, "^(#+ [0-9.]*)").join(QLatin1Char('|')));
    check(found(en, "\\]\\(([^)]+)\\)") == QStringList({QS("qb-do:decrypt"), QS("qb-copy:windows"), QS("qb-copy:linux")}) && found(de, "\\]\\(([^)]+)\\)") == found(en, "\\]\\(([^)]+)\\)"),
          QS("... and the same three buttons"));
    check(found(en, "^(\\|)").size() == found(de, "^(\\|)").size() && found(en, "^([0-9]+\\. )") == found(de, "^([0-9]+\\. )") && found(en, "^(- )").size() == found(de, "^(- )").size(), QS("... the same steps, points, and rows of tables"));
    for (const QString &t : {en, de})
        check(!t.contains(QChar(0x2026)) && !t.contains(QChar(0x2014)) && !t.contains(QLatin1String("Scrivenings")), QS("... no sign that this project's texts do not use"));
    QHash<QString, QStringList> ts;
    QXmlStreamReader x(bytes(kSource + QS("/translations/quillbinder_de.ts")));
    QString source;
    while (!x.atEnd())
        if (x.readNext() == QXmlStreamReader::StartElement) {
            if (x.name() == QLatin1String("source"))
                source = menuText(x.readElementText());
            else if (x.name() == QLatin1String("translation"))
                ts[source] << menuText(x.readElementText(QXmlStreamReader::IncludeChildElements));
        }
    QStringList wrong;
    const auto named = [](const QString &md, const QString &word) { return !word.isEmpty() && QRegularExpression(QS("(\\*\\*|> )%1(\\.\\.\\.)?\\*\\*").arg(QRegularExpression::escape(word))).match(md).hasMatch(); };
    for (const QString &w : {QS("Encrypted project"), QS("I Have the Words on Paper"), QS("Join a Project"), QS("Live Sync"), QS("Devices"), QS("Change Over"), QS("Remove"), QS("Restore From Backup"), QS("Another Backup File"),
                             QS("New Recovery Words"), QS("Test the Words"), QS("Encryption")}) {
        const QStringList g = ts.value(w);
        if (!named(en, w) || std::none_of(g.begin(), g.end(), [&](const QString &one) { return named(de, one); }))
            wrong << w + QS(" (") + g.join(QS(", ")) + QLatin1Char(')');
    }
    check(wrong.isEmpty(), QS("the names of buttons and pages are the real ones, in both languages"), wrong.join(QS("; ")));
    for (const QString &system : {QS("windows"), QS("linux")})
        check(pk::gpgCommands(system).contains(QLatin1String("gpg --quiet --output")) && !pk::gpgCommands(system).contains(QChar(0x2026)), QS("there are commands for %1").arg(system));
}

static int guideMain(bool german)
{
    std::printf("== the window, %s\n", german ? "German" : "English");
    language::install();
    Window w;
    w.resize(1200, 800);
    w.show();
    QTest::qWait(300);
    const QString title = german ? QS("Verschlüsselung von Projekten") : QS("Encryption of Projects"), nas = german ? QS("Anleitung für NAS-Server und Verschlüsselung") : QS("NAS Server and Encryption Guide");
    QStringList help;
    QAction *open = nullptr;
    for (QAction *a : w.menuBar()->actions())
        if (menuText(a->text()) == (german ? QS("Hilfe") : QS("Help")))
            for (QAction *e : a->menu()->actions()) {
                help << menuText(e->text());
                if (menuText(e->text()) == title)
                    open = e;
            }
    check(open && open->isEnabled() && help.indexOf(title) == help.indexOf(nas) + 1 && help.contains(nas), QS("Help has \"%1\" below the guide to the server, also without a project").arg(title), help.join(QS(" | ")));
    if (!open)
        return failures;
    open->trigger();
    QTest::qWait(400);
    auto *tb = w.findChild<QTextBrowser *>(QS("encryptionGuide"));
    auto *win = tb ? qobject_cast<ManualWindow *>(tb->window()) : nullptr;
    check(win && win->isVisible() && win->windowTitle() == title, QS("it opens in a window of its own"));
    if (!win)
        return failures;
    const QString text = tb->toPlainText();
    check(!text.contains(QLatin1String("{{")) && !text.contains(QLatin1String("**")) && text.contains(QLatin1String("ConvertFrom-Json")) && text.contains(QLatin1String("recoveryLocked\": *")), QS("its text is whole, with the commands for both systems"));
    QString own = guideFile(german);
    own.replace(QLatin1String("{{APP}}"), QLatin1String(QB_APP_NAME));
    check(win->headings() == ManualWindow::headingsOf(own) && win->headings().size() == 9, QS("the contents list has its headings"), win->headings().join(QS(" | ")));
    shot(win, QS("guide-start-") + (german ? QS("de") : QS("en")));
    // the menu places it names
    QStringList missing, places = found(guideFile(german), "\\*\\*([^*\\n]*? > [^*\\n]+)\\*\\*");
    places.removeDuplicates();
    for (const QString &raw : std::as_const(places)) {
        QList<QAction *> level = w.menuBar()->actions();
        for (const QString &part : raw.split(QS(" > "))) {
            QAction *f = nullptr;
            for (QAction *a : level)
                if (menuText(a->text()) == menuText(part))
                    f = a;
            if (!f)
                missing << raw;
            if (!f || !f->menu())
                break;
            emit f->menu()->aboutToShow();
            level = f->menu()->actions();
        }
    }
    check(places.size() >= 3 && missing.isEmpty(), QS("every menu place it names is in the menus (%1)").arg(places.size()), missing.join(QS("; ")));
    const auto click = [&](const QString &href) {
        for (QTextBlock b = tb->document()->begin(); b.isValid(); b = b.next())
            for (auto it = b.begin(); !it.atEnd(); ++it)
                if (const QTextFragment f = it.fragment(); f.charFormat().anchorHref() == href && f.length() >= 4) {
                    QTextCursor c(tb->document());
                    c.setPosition(f.position() + f.length() / 2);
                    tb->setTextCursor(c);
                    tb->ensureCursorVisible();
                    QTest::qWait(50);
                    QTest::mouseClick(tb->viewport(), Qt::LeftButton, Qt::NoModifier, tb->cursorRect(c).center());
                    QTest::qWait(50);
                    return true;
                }
        return false;
    };
    auto *note = win->findChild<QLabel *>(QS("manualNote"));
    for (const QString &system : {QS("windows"), QS("linux")}) {
        QGuiApplication::clipboard()->setText(QS("before"));
        check(click(QS("qb-copy:") + system) && QGuiApplication::clipboard()->text() == pk::gpgCommands(system) && note && note->isVisible(), QS("a click copies the commands for %1, and a line says so").arg(system),
              QGuiApplication::clipboard()->text().left(80));
        shot(win, QS("guide-%1-").arg(system) + (german ? QS("de") : QS("en")));
    }
    bool came = false;
    next(QS("decryptCopyDialog"), [&](QWidget *d) {
        came = d->windowTitle() == (german ? QS("Ein Projekt entschlüsseln") : QS("Decrypt a Project"));
        shot(d, QS("dialog-") + (german ? QS("de") : QS("en")));
        d->findChild<QPushButton *>(QS("decryptClose"))->click();
    });
    check(click(QS("qb-do:decrypt")) && came, QS("the button in the guide opens the window that decrypts"));
    return failures;
}

static void guide(const QString &)
{
    guideTexts();
    for (const QString &code : {QS("en"), QS("de")})
        failures += child({QS("--guide"), outDir, code}, {{QS("QB_LANGUAGE"), code}});
}

int main(int argc, char **argv)
{
    QTemporaryDir own;
    const QString home = qEnvironmentVariableIsSet("QB_V0113D_HOME") ? qEnvironmentVariable("QB_V0113D_HOME") : own.path(); // (the one that is ended in the middle: its note is read afterward)
    const QString mode = argc > 1 ? QString::fromLocal8Bit(argv[1]) : QString();
    qputenv("HOME", home.toUtf8());
    qputenv("XDG_CONFIG_HOME", (home + QS("/config")).toUtf8());
    qputenv("XDG_DATA_HOME", (home + QS("/data")).toUtf8());
#ifdef Q_OS_WIN
    qputenv("QB_DATA_DIR", (home + QS("/data/Quillbinder")).toUtf8()); // (a folder of its own for each process there, too)
#endif
    if (qEnvironmentVariableIsSet("QB_V0113D_DATA")) // (Android: a second process has a data folder of its own, tests/android/childrun.h; this one works in the first one's)
        qputenv("QB_DATA_DIR", qgetenv("QB_V0113D_DATA"));
    qputenv("XDG_RUNTIME_DIR", (home + QS("/run")).toUtf8());
    QDir().mkpath(home + QS("/run"));
    QFile::setPermissions(home + QS("/run"), QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    qputenv("QB_TEST_KEYSTORE", (QS("file:") + home + QS("/store")).toUtf8());
    qputenv("QB_NO_UPDATE_CHECK", "1");
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QCoreApplication::setOrganizationName(QS("QuillbinderV0113dTest"));
    QCoreApplication::setApplicationName(QS("QuillbinderV0113dTest"));
    QApplication app(argc, argv);
    const bool part = mode.startsWith(QLatin1String("--"));
    outDir = part ? QString::fromLocal8Bit(argv[2]) : argc > 1 ? mode : QDir::currentPath() + QS("/shots");
    QDir().mkpath(outDir);
    QApplication::setStyle(QStyleFactory::create(QS("Fusion")));
    AppSettings &as = AppSettings::instance();
    as.load();
    as.backupOnClose = as.backupOnOpen = as.backupOnManualSave = as.spellCheck = false;
    as.theme = QS("light");
    as.save();
    if (!available()) {
        check(false, QS("this build has the encryption (tools/get-crypto.sh before configure)"));
        return failures;
    }
    if (mode == QLatin1String("--elsewhere")) {
        pk::setOwnCard(QS("dev-elsewhere"), QS("Another PC"), {});
        return elsewhereMain(QString::fromLocal8Bit(argv[3]), QJsonDocument::fromJson(QByteArray(argv[4])).object());
    }
    if (mode == QLatin1String("--cut"))
        return cutMain(QString::fromLocal8Bit(argv[3]), QJsonDocument::fromJson(QByteArray(argv[4])).object());
    if (mode == QLatin1String("--guide"))
        return guideMain(QByteArray(argv[3]) == "de");
    pk::setOwnCard(QS("dev-pc"), QS("Workstation"), {});
    const QString only = qEnvironmentVariable("QB_V0113D_PART");
    const struct { const char *name; void (*run)(const QString &); } parts[] = {{"here", here}, {"elsewhere", elsewhere}, {"gnupg", gnupg}, {"guide", guide}};
    for (const auto &p : parts)
        if (only.isEmpty() || only == QLatin1String(p.name)) {
            QTemporaryDir w;
            p.run(w.path());
            for (const pk::Kept &k : pk::kept())
                pk::forget(k.set);
        }
    std::printf("%d failure(s)\n", failures);
    return failures > 250 ? 250 : failures;
}
